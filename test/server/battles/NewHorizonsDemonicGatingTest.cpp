/*
 * NewHorizonsDemonicGatingTest.cpp, part of VCMI engine
 * License: GNU General Public License v2.0 or later; see license.txt
 */
#include "StdInc.h"
#include "../../PerkTestSetup.h"
#include "../../HistoricalFactionPerkRules.h"
#include "../../hero/PinnedStartingPerks.h"
#include "../../SpellPointTestUtils.h"

#include "BattleTestFixture.h"
#include "../../../server/CGameHandler.h"
#include "../../../server/battles/BattleProcessor.h"
#include "../../../lib/mapObjects/CGHeroInstance.h"
#include "../../../lib/mapping/CMap.h"
#include "../../../lib/modding/IdentifierStorage.h"
#include "../../../lib/modding/CModHandler.h"
#include "../../../lib/modding/ModScope.h"
#include "../../../lib/bonuses/Bonus.h"
#include "../../../lib/networkPacks/PacksForClientBattle.h"
#include "../../../lib/networkPacks/PacksForClient.h"
#include "../../../lib/callback/GameRandomizer.h"
#include "../../../lib/gameState/CGameState.h"
#include "../../../lib/entities/creature/NewHorizonsCreatureCategoryRules.h"
#include "../../../server/queries/BattleQueries.h"
#include "../../../server/queries/QueriesProcessor.h"
#include "../../../lib/networkPacks/SetStackEffect.h"
#include "../../../lib/networkPacks/StackLocation.h"
#include "../../../lib/serializer/CMemorySerializer.h"
#include "../../../lib/battle/CObstacleInstance.h"
#include "../../../lib/spells/CSpell.h"
#include "../../../lib/spells/ISpellMechanics.h"
#include "../../../lib/spells/NewHorizonsMagic.h"
#include "../../../AI/BattleAI/StackWithBonuses.h"
#include "../../../lib/battle/CPlayerBattleCallback.h"

#include <tuple>
#include "../../../AI/BattleAI/HypotheticBattle.h"

namespace
{
class DemonicGatingProjectionEnvironment final : public Environment
{
	std::shared_ptr<CGameState> state;
public:
	explicit DemonicGatingProjectionEnvironment(std::shared_ptr<CGameState> state_) : state(std::move(state_)) {}
	const Services * services() const override { return LIBRARY; }
	const BattleCb * battle(const BattleID & id) const override { return state->getBattle(id); }
	const GameCb * game() const override { return state.get(); }
};

class NewHorizonsDemonicGatingTest : public BattleTestFixture
{
protected:
	void mapLoaded(CMap * loaded) override
	{
		BattleTestFixture::mapLoaded(loaded);
		const auto perks = historicalFactionPerkRules();
		loaded->overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS, heroesForPinnedPerks(perks));
		loaded->overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS_PERKS, perks);
		for(const auto & object : loaded->objects)
			if(auto * hero = dynamic_cast<CGHeroInstance *>(object.get()); hero && hero->getOwner() == PlayerColor(0))
				hero->setHeroType(HeroTypeID(HeroTypeID::decode("core:calh")));
	}
	void SetUp() override
	{
		BattleTestFixture::SetUp();
		if(!vstd::contains(LIBRARY->modh->getActiveMods(), GameConstants::NEW_HORIZONS_MOD_SCOPE))
			GTEST_SKIP() << "Requires the New Horizons content module";
		startGame();
		const auto imp = creatureByName("core:imp");
		ASSERT_TRUE(gameHandler->changeStackType(StackLocation(attackerSideHero->id, SlotID(0)), imp.toCreature()));
		attackerSideHero->setSecSkillLevel(
			SecondarySkill(SecondarySkill::decode("new-horizons:demonicGating")),
			MasteryLevel::BASIC, ChangeValueMode::ABSOLUTE);
		attackerSideHero->setDemonicReserve({{imp, 12}});
		startBattle();
		beginCombat();
	}

	BattleHex legalGateHex(const battle::Unit * source) const
	{
		const auto accessibility = battle()->getAccessibility();
		const auto & pendingGates = battle()->getSide(source->unitSide()).pendingDemonicGates;
		for(int index = 0; index < GameConstants::BFIELD_SIZE; ++index)
		{
			BattleHex candidate(index);
			if(candidate.isAvailable() && candidate != source->getPosition()
				&& BattleHex::getDistance(source->getPosition(), candidate) <= 3
				&& std::ranges::none_of(pendingGates, [&](const auto & gate) { return gate.position == candidate; })
				&& accessibility.accessible(candidate, false, source->unitSide()))
				return candidate;
		}
		return BattleHex();
	}

	BattleHex legalWideStackHex(BattleSide side) const
	{
		const auto accessibility = battle()->getAccessibility();
		for(int index = 0; index < GameConstants::BFIELD_SIZE; ++index)
		{
			const BattleHex candidate(index);
			if(candidate.isAvailable() && accessibility.accessible(candidate, true, side))
				return candidate;
		}
		return BattleHex();
	}

	std::pair<BattleHex, BattleHex> legalGateWithRearOnlyTeleportHex(
		const battle::Unit * source, const battle::Unit * target) const
	{
		const auto gateAccessibility = battle()->getAccessibility();
		const auto teleportAccessibility = battle()->getAccessibility(target);
		for(int gateIndex = 0; gateIndex < GameConstants::BFIELD_SIZE; ++gateIndex)
		{
			const BattleHex gate(gateIndex);
			if(!gate.isAvailable() || gate == source->getPosition()
				|| BattleHex::getDistance(source->getPosition(), gate) > 3
				|| !gateAccessibility.accessible(gate, false, source->unitSide())
				|| !battle()->battleGetAllObstaclesOnPos(gate, false).empty()
				|| !teleportAccessibility.accessible(gate, target))
				continue;

			for(int headIndex = 0; headIndex < GameConstants::BFIELD_SIZE; ++headIndex)
			{
				const BattleHex head(headIndex);
				if(!head.isAvailable() || head == gate || target->getHexes().contains(head)
					|| !battle::Unit::getHexes(head, true, target->unitSide()).contains(gate)
					|| !teleportAccessibility.accessible(head, false, target->unitSide())
					|| !teleportAccessibility.accessible(head, target)
					|| !battle()->battleGetAllObstaclesOnPos(head, false).empty())
					continue;

				return {gate, head};
			}
		}
		return {BattleHex(), BattleHex()};
	}

	BattleHex legalFreeTeleportHex(const battle::Unit * target,
		const BattleHex & reservedHex, const BattleHex & rearOnlyHead) const
	{
		const auto accessibility = battle()->getAccessibility(target);
		for(int index = 0; index < GameConstants::BFIELD_SIZE; ++index)
		{
			const BattleHex candidate(index);
			if(!candidate.isAvailable() || candidate == reservedHex || candidate == rearOnlyHead
				|| target->getHexes().contains(candidate)
				|| battle::Unit::getHexes(candidate, target->doubleWide(), target->unitSide()).contains(reservedHex)
				|| !accessibility.accessible(candidate, target)
				|| !battle()->battleGetAllObstaclesOnPos(candidate, false).empty())
				continue;

			return candidate;
		}
		return BattleHex();
	}

	bool castTeleport(const battle::Unit * target, const BattleHex & destination)
	{
		BattleAction action;
		action.actionType = EActionType::HERO_SPELL;
		action.side = BattleSide::ATTACKER;
		action.spell = SpellID::TELEPORT;
		action.aimToUnit(target);
		action.aimToHex(destination);
		return gameHandler->battles->makePlayerBattleAction(BattleID(0), PlayerColor(0), action);
	}

	void grantGatingPerk(const std::string & perkId, int rank = MasteryLevel::BASIC)
	{
		attackerSideHero->setSecSkillLevel(
			SecondarySkill(SecondarySkill::decode("new-horizons:demonicGating")),
			rank, ChangeValueMode::ABSOLUTE);
		auto & state = const_cast<newHorizonsHeroes::PerkState &>(attackerSideHero->getPerkState());
		state.replaceSelected({});
		if(rank >= MasteryLevel::ADVANCED)
			state.select("new-horizons:demonicGating", "new-horizons:demonicGating.reinforcedGate", rank);
		state.select("new-horizons:demonicGating", perkId, rank);
		ASSERT_TRUE(attackerSideHero->hasActivePerk("new-horizons:demonicGating", perkId));
	}

	void grantMasterGate(bool mobile = false)
	{
		const auto skill = SecondarySkill(SecondarySkill::decode("new-horizons:demonicGating"));
		attackerSideHero->setSecSkillLevel(skill, MasteryLevel::EXPERT, ChangeValueMode::ABSOLUTE);
		auto & state = const_cast<newHorizonsHeroes::PerkState &>(attackerSideHero->getPerkState());
		state.replaceSelected({});
		state.select("new-horizons:demonicGating", "new-horizons:demonicGating.reinforcedGate", MasteryLevel::EXPERT);
		if(mobile)
			state.select("new-horizons:demonicGating", "new-horizons:demonicGating.mobileGate", MasteryLevel::ADVANCED);
		else
			state.select("new-horizons:demonicGating", "new-horizons:demonicGating.reserveDiscipline", MasteryLevel::EXPERT);
		state.select("new-horizons:demonicGating", "new-horizons:demonicGating.masterGate", MasteryLevel::EXPERT);
		ASSERT_TRUE(attackerSideHero->hasActivePerk(
			"new-horizons:demonicGating", "new-horizons:demonicGating.masterGate"));
		ASSERT_EQ(attackerSideHero->hasActivePerk(
			"new-horizons:demonicGating", "new-horizons:demonicGating.mobileGate"), mobile);
	}

	void grantAdvancedGatingArrivalPerk(const std::string & perkId)
	{
		const std::string skillId = "new-horizons:demonicGating";
		const SecondarySkill skill(SecondarySkill::decode(skillId));
		attackerSideHero->setSecSkillLevel(skill, MasteryLevel::BASIC, ChangeValueMode::ABSOLUTE);
		auto & state = const_cast<newHorizonsHeroes::PerkState &>(attackerSideHero->getPerkState());
		state.replaceSelected({});
		attackerSideHero->applyPerkSelection({skillId, "new-horizons:demonicGating.wideGate"});
		ASSERT_TRUE(attackerSideHero->hasActivePerk(skillId, "new-horizons:demonicGating.wideGate"));
		attackerSideHero->setSecSkillLevel(skill, MasteryLevel::ADVANCED, ChangeValueMode::ABSOLUTE);
		attackerSideHero->applyPerkSelection({skillId, perkId});
		ASSERT_TRUE(attackerSideHero->hasActivePerk(skillId, "new-horizons:demonicGating.wideGate"));
		ASSERT_TRUE(attackerSideHero->hasActivePerk(skillId, perkId));
	}

	void expectOneRoundArrivalProjectionExpiry(const CStack * gated, BonusType type, int value)
	{
		ASSERT_NE(gated, nullptr);
		const BonusSourceID heroSource(attackerSideHero->id);
		const CSelector arrivalMarker([type, value, heroSource](const Bonus * bonus)
		{
			return bonus && bonus->type == type && bonus->val == value
				&& bonus->source == BonusSource::HERO_SPECIAL && bonus->sid == heroSource
				&& bonus->duration == BonusDuration::N_TURNS;
		});
		const auto liveMarker = gated->getBonus(arrivalMarker);
		ASSERT_NE(liveMarker, nullptr);
		ASSERT_EQ(liveMarker->turnsRemain, 1);
		const auto liveState = gated->acquireState()->save();
		const auto arrivalInitiative = gated->getInitiative();
		const auto arrivalMorale = gated->moraleVal();
		const auto liveRound = battle()->getRound();

		// All branches exist before another authoritative boundary. Advancing
		// live first would let a live-backed marker disappear and mask this bug.
		DemonicGatingProjectionEnvironment environment(gameState());
		auto callback = std::make_shared<CPlayerBattleCallback>(battle(), PlayerColor(0));
		auto parent = std::make_shared<HypotheticBattle>(&environment, callback);
		const auto parentUnit = parent->getForUpdate(gated->unitId());
		auto child = std::make_shared<HypotheticBattle>(&environment, parent);
		const auto childUnit = child->getForUpdate(gated->unitId());
		auto sibling = std::make_shared<HypotheticBattle>(&environment, parent);
		const auto siblingUnit = sibling->getForUpdate(gated->unitId());
		for(const auto & unit : {parentUnit, childUnit, siblingUnit})
		{
			const auto marker = unit->getBonus(arrivalMarker);
			ASSERT_NE(marker, nullptr);
			ASSERT_EQ(marker->turnsRemain, 1);
			EXPECT_EQ(unit->getInitiative(), arrivalInitiative);
			EXPECT_EQ(unit->moraleVal(), arrivalMorale);
		}

		child->nextRound();
		const auto childMarker = childUnit->getBonus(arrivalMarker);
		RecordProperty("projectedArrivalMarkerTurns", childMarker ? childMarker->turnsRemain : -1);
		EXPECT_EQ(child->battleGetRound(), liveRound + 1);
		EXPECT_EQ(childMarker, nullptr) << "The real HERO_SPECIAL arrival marker must expire in the child";
		if(type == BonusType::STACKS_INITIATIVE_FLAT)
		{
			EXPECT_EQ(childUnit->getInitiative(), arrivalInitiative - value);
		}
		// Reserve Discipline's exact floor must disappear even when this
		// ordinary Inferno army has no negative Morale to expose a stat delta.
		for(const auto & unit : {parentUnit, siblingUnit})
		{
			const auto marker = unit->getBonus(arrivalMarker);
			ASSERT_NE(marker, nullptr);
			EXPECT_EQ(marker->turnsRemain, 1);
			EXPECT_EQ(unit->getInitiative(), arrivalInitiative);
			EXPECT_EQ(unit->moraleVal(), arrivalMorale);
			EXPECT_EQ(unit->save(), liveState);
		}
		EXPECT_EQ(parent->battleGetRound(), liveRound);
		EXPECT_EQ(sibling->battleGetRound(), liveRound);
		EXPECT_EQ(battle()->getRound(), liveRound);
		EXPECT_EQ(gated->acquireState()->save(), liveState);
		ASSERT_NE(gated->getBonus(arrivalMarker), nullptr);
		EXPECT_EQ(gated->getBonus(arrivalMarker)->turnsRemain, 1);
		EXPECT_EQ(gated->getInitiative(), arrivalInitiative);
		EXPECT_EQ(gated->moraleVal(), arrivalMorale);

		// The same producer expires normally on the authoritative boundary.
		// Keep this after the projection assertions, including on their failure.
		endRound();
		EXPECT_FALSE(gated->hasBonus(arrivalMarker));
		if(type == BonusType::STACKS_INITIATIVE_FLAT)
		{
			EXPECT_EQ(gated->getInitiative(), arrivalInitiative - value);
		}
	}

	void expectInactiveLazyArrivalSnapshot(const CStack * gated, BonusType type, int value)
	{
		ASSERT_NE(gated, nullptr);
		const auto initialRound = battle()->getRound();
		// An active unit is already captured eagerly for other reasons. Use
		// only ordinary accepted actions to move this arrival off that path.
		for(int attempts = 0; attempts < 4 && battle()->battleActiveUnit() == gated; ++attempts)
		{
			ASSERT_TRUE(gameHandler->battles->makePlayerBattleAction(BattleID(0), PlayerColor(0),
				BattleAction::makeDefend(gated)));
			ASSERT_EQ(battle()->getRound(), initialRound);
		}
		ASSERT_NE(battle()->battleActiveUnit(), nullptr);
		ASSERT_NE(battle()->battleActiveUnit(), gated);
		ASSERT_EQ(battle()->getRound(), initialRound);
		ASSERT_FALSE(gated->moraleExtraActivation);
		ASSERT_FALSE(gated->hasBonus(CSelector([](const Bonus * bonus)
		{
			return bonus && bonus->source == BonusSource::SPELL_EFFECT && Bonus::NTurns(bonus);
		}))) << "A preexisting magical timer must not trigger another eager-capture path";
		const BonusSourceID heroSource(attackerSideHero->id);
		const CSelector arrivalMarker([type, value, heroSource](const Bonus * bonus)
		{
			return bonus && bonus->type == type && bonus->val == value
				&& bonus->source == BonusSource::HERO_SPECIAL && bonus->sid == heroSource
				&& bonus->duration == BonusDuration::N_TURNS;
		});
		const auto liveMarker = gated->getBonus(arrivalMarker);
		ASSERT_NE(liveMarker, nullptr);
		ASSERT_EQ(liveMarker->turnsRemain, 1);
		const auto arrivalInitiative = gated->getInitiative();
		const auto liveState = gated->acquireState()->save();
		DemonicGatingProjectionEnvironment environment(gameState());
		auto callback = std::make_shared<CPlayerBattleCallback>(battle(), PlayerColor(0));
		auto parent = std::make_shared<HypotheticBattle>(&environment, callback);
		auto child = std::make_shared<HypotheticBattle>(&environment, parent);
		auto sibling = std::make_shared<HypotheticBattle>(&environment, parent);
		// No getForUpdate/getUnit query for this inactive target before the
		// parent advances: the constructor boundary must own its snapshot.
		parent->nextRound();
		EXPECT_FALSE(parent->getForUpdate(gated->unitId())->hasBonus(arrivalMarker));
		const auto firstRead = [&](const std::shared_ptr<HypotheticBattle> & branch, const char * property)
		{
			const auto unit = branch->getForUpdate(gated->unitId());
			const auto marker = unit->getBonus(arrivalMarker);
			RecordProperty(property, marker ? marker->turnsRemain : -1);
			EXPECT_NE(marker, nullptr) << "An inactive lazy descendant must not import a later parent/live expiry";
			if(marker)
			{
				EXPECT_EQ(marker->turnsRemain, 1);
			}
			EXPECT_EQ(unit->getInitiative(), arrivalInitiative);
			EXPECT_EQ(branch->battleGetRound(), initialRound);
			return unit;
		};
		const auto childUnit = firstRead(child, "lazyChildAfterParentTurns");
		const auto siblingUnit = firstRead(sibling, "lazySiblingAfterParentTurns");
		ASSERT_NE(gated->getBonus(arrivalMarker), nullptr);
		EXPECT_EQ(gated->getBonus(arrivalMarker)->turnsRemain, 1);
		EXPECT_EQ(battle()->getRound(), initialRound);
		EXPECT_EQ(gated->acquireState()->save(), liveState);
		child->nextRound();
		EXPECT_FALSE(childUnit->hasBonus(arrivalMarker));
		EXPECT_TRUE(siblingUnit->hasBonus(arrivalMarker));

		// A separate still-lazy family must survive an authoritative expiry
		// too. None of these target projections is read before endRound().
		auto liveParent = std::make_shared<HypotheticBattle>(&environment, callback);
		auto liveChild = std::make_shared<HypotheticBattle>(&environment, liveParent);
		auto liveSibling = std::make_shared<HypotheticBattle>(&environment, liveParent);
		endRound();
		EXPECT_FALSE(gated->hasBonus(arrivalMarker));
		const auto liveParentUnit = firstRead(liveParent, "lazyParentAfterLiveTurns");
		const auto liveChildUnit = firstRead(liveChild, "lazyChildAfterLiveTurns");
		const auto liveSiblingUnit = firstRead(liveSibling, "lazySiblingAfterLiveTurns");
		liveChild->nextRound();
		EXPECT_FALSE(liveChildUnit->hasBonus(arrivalMarker));
		EXPECT_TRUE(liveParentUnit->hasBonus(arrivalMarker));
		EXPECT_TRUE(liveSiblingUnit->hasBonus(arrivalMarker));
		EXPECT_FALSE(gated->hasBonus(arrivalMarker));
	}

	void addUntilActivationBonus(const battle::Unit * unit)
	{
		Bonus bonus(BonusDuration::STACK_ACTIVATION, BonusType::STACKS_SPEED,
			BonusSource::OTHER, 1, BonusSourceID());
		SetStackEffect effect;
		effect.battleID = BattleID(0);
		effect.toAdd.emplace_back(unit->unitId(), std::vector<Bonus>{bonus});
		gameHandler->sendAndApply(effect);
	}

	void addUntilGetsTurnBonus(const battle::Unit * unit)
	{
		Bonus bonus(BonusDuration::STACK_GETS_TURN, BonusType::PRIMARY_SKILL,
			BonusSource::OTHER, 1, BonusSourceID(), BonusSubtypeID(PrimarySkill::DEFENSE));
		SetStackEffect effect;
		effect.battleID = BattleID(0);
		effect.toAdd.emplace_back(unit->unitId(), std::vector<Bonus>{bonus});
		gameHandler->sendAndApply(effect);
	}

	void acceptGatingPerk(const std::string & perk, MasteryLevel::Type rank)
	{
		const auto ranks = [this](const std::string & skill) { return attackerSideHero->getPerkSkillRank(skill); };
		for(uint64_t seed = 0; seed < perkTestSetup::seedLimit(attackerSideHero->getPerkState(), 4096); ++seed)
		{
			const auto offers = perkTestSetup::forSkill(attackerSideHero->getPerkState(), "new-horizons:demonicGating",
				ranks, seed, attackerSideHero->getPerkOfferWeightContext());
			const auto found = std::ranges::find_if(offers, [&](const auto & offer)
			{
				return offer.selection.skillId == "new-horizons:demonicGating"
					&& offer.selection.perkId == perk && offer.requiredRank == rank;
			});
			if(found == offers.end())
				continue;
			gameHandler->levelUpHero(attackerSideHero, offers,
				static_cast<size_t>(std::distance(offers.begin(), found)), seed, false);
			ASSERT_TRUE(attackerSideHero->hasActivePerk("new-horizons:demonicGating", perk));
			return;
		}
		FAIL() << "No legal Demonic Gating offer contained " << perk;
	}

	void grantChainGate(bool swift = false, bool hellfire = false)
	{
		const SecondarySkill gating(SecondarySkill::decode("new-horizons:demonicGating"));
		attackerSideHero->setSecSkillLevel(gating, MasteryLevel::BASIC, ChangeValueMode::ABSOLUTE);
		ASSERT_NO_FATAL_FAILURE(acceptGatingPerk(swift ? "new-horizons:demonicGating.swiftGate"
			: hellfire ? "new-horizons:demonicGating.hellfireArrival"
			: "new-horizons:demonicGating.reinforcedGate", MasteryLevel::BASIC));
		attackerSideHero->setSecSkillLevel(gating, MasteryLevel::ADVANCED, ChangeValueMode::ABSOLUTE);
		ASSERT_NO_FATAL_FAILURE(acceptGatingPerk("new-horizons:demonicGating.chainGate", MasteryLevel::ADVANCED));
	}


	void attachCombatScript(CStack * unit, const std::string & scriptName, int value)
	{
		const auto script = LIBRARY->identifiers()->getIdentifier(ModScope::scopeGame(), "script", scriptName);
		ASSERT_TRUE(script.has_value());
		unit->addNewBonus(std::make_shared<Bonus>(BonusDuration::PERMANENT,
			BonusType::COMBAT_EVENT_TRIGGER, BonusSource::OTHER, value, BonusSourceID(), BonusSubtypeID(ScriptID(*script))));
	}

	BattleHex gateHexAtDistance(const battle::Unit * source, int minimum, int maximum) const
	{
		const auto accessibility = battle()->getAccessibility();
		for(int index = 0; index < GameConstants::BFIELD_SIZE; ++index)
		{
			BattleHex candidate(index);
			const auto distance = BattleHex::getDistance(source->getPosition(), candidate);
			if(candidate.isAvailable() && distance >= minimum && distance <= maximum
				&& accessibility.accessible(candidate, false, source->unitSide()))
				return candidate;
		}
		return BattleHex();
	}

	std::pair<BattleHex, BattleHex> mobileMoveAndGate(const battle::Unit * source,
		int minimumPath, int maximumPath, bool requireBeyondOriginalRange = false) const
	{
		const auto movementAccessibility = battle()->getAccessibility(source);
		const auto gateAccessibility = battle()->getAccessibility();
		for(int moveIndex = 0; moveIndex < GameConstants::BFIELD_SIZE; ++moveIndex)
		{
			const BattleHex movement(moveIndex);
			if(!movement.isAvailable() || !movementAccessibility.accessible(movement, source))
				continue;
			const auto [path, distance] = battle()->getPath(source->getPosition(), movement, source);
			if(path.empty() || distance < minimumPath || distance > maximumPath)
				continue;
			for(int gateIndex = 0; gateIndex < GameConstants::BFIELD_SIZE; ++gateIndex)
			{
				const BattleHex gate(gateIndex);
				if(!gate.isAvailable() || gate == movement || gate == source->getPosition()
					|| BattleHex::getDistance(movement, gate) > 3
					|| (requireBeyondOriginalRange && BattleHex::getDistance(source->getPosition(), gate) <= 3)
					|| !gateAccessibility.accessible(gate, false, source->unitSide())
					|| battle()->battleGetUnitByPos(gate, true)
					|| !battle()->battleGetAllObstaclesOnPos(gate, false).empty())
					continue;
				return {movement, gate};
			}
		}
		return {};
	}

	std::tuple<BattleHex, BattleHex, BattleHex> mobileMoveGateAndEarlyStop(const battle::Unit * source,
		int movementLimit) const
	{
		const auto movementAccessibility = battle()->getAccessibility(source);
		const auto gateAccessibility = battle()->getAccessibility();
		for(int moveIndex = 0; moveIndex < GameConstants::BFIELD_SIZE; ++moveIndex)
		{
			const BattleHex movement(moveIndex);
			if(!movement.isAvailable() || !movementAccessibility.accessible(movement, source))
				continue;
			const auto [path, distance] = battle()->getPath(source->getPosition(), movement, source);
			if(path.size() < 2 || distance < 2 || distance > movementLimit)
				continue;
			const BattleHex stoppingHex = path.back(); // getPath stores destination first, then predecessor tiles
			for(int gateIndex = 0; gateIndex < GameConstants::BFIELD_SIZE; ++gateIndex)
			{
				const BattleHex gate(gateIndex);
				if(!gate.isAvailable() || gate == movement || gate == source->getPosition()
					|| BattleHex::getDistance(movement, gate) > 3
					|| BattleHex::getDistance(stoppingHex, gate) <= 3
					|| !gateAccessibility.accessible(gate, false, source->unitSide())
					|| battle()->battleGetUnitByPos(gate, true)
					|| !battle()->battleGetAllObstaclesOnPos(gate, false).empty())
					continue;
				return {movement, gate, stoppingHex};
			}
		}
		return {};
	}

	std::pair<BattleHex, BattleHex> adjacentGateAndEnemyHexes(const battle::Unit * source) const
	{
		const auto accessibility = battle()->getAccessibility();
		for(int gateIndex = 0; gateIndex < GameConstants::BFIELD_SIZE; ++gateIndex)
		{
			BattleHex gate(gateIndex);
			if(!gate.isAvailable() || BattleHex::getDistance(source->getPosition(), gate) > 3
				|| !accessibility.accessible(gate, false, source->unitSide()))
				continue;
			for(int enemyIndex = 0; enemyIndex < GameConstants::BFIELD_SIZE; ++enemyIndex)
			{
				BattleHex enemy(enemyIndex);
				if(enemy.isAvailable() && BattleHex::getDistance(gate, enemy) == 1
					&& accessibility.accessible(enemy, false, BattleSide::DEFENDER))
					return {gate, enemy};
			}
		}
		return {BattleHex(), BattleHex()};
	}

	BattleHex adjacentEnemyHex(const battle::Unit * source) const
	{
		const auto accessibility = battle()->getAccessibility();
		for(int index = 0; index < GameConstants::BFIELD_SIZE; ++index)
		{
			const BattleHex candidate(index);
			if(candidate.isAvailable()
				&& BattleHex::getDistance(source->getPosition(), candidate) == 1
				&& accessibility.accessible(candidate, false, BattleSide::DEFENDER)
				&& !battle()->battleGetUnitByPos(candidate, true)
				&& battle()->battleGetAllObstaclesOnPos(candidate, false).empty())
				return candidate;
		}
		return BattleHex();
	}

	bool hasBattleLogFragment(const std::string & fragment) const
	{
		return std::ranges::any_of(server.battleLogLines, [&fragment](const auto & line)
		{
			return line.find(fragment) != std::string::npos;
		});
	}
};
}

TEST_F(NewHorizonsDemonicGatingTest, CommitsOwnedReserveAndArrivesAtNextRound)
{
	const auto * active = battle()->battleActiveUnit();
	ASSERT_NE(active, nullptr);
	ASSERT_EQ(active->unitSide(), BattleSide::ATTACKER);
	const BattleHex destination = legalGateHex(active);
	ASSERT_TRUE(destination.isAvailable());

	BattleAction action;
	action.actionType = EActionType::DEMONIC_GATING;
	action.side = BattleSide::ATTACKER;
	action.stackNumber = active->unitId();
	action.gatingCreature = creatureByName("core:imp");
	action.aimToHex(destination);
	ASSERT_TRUE(gameHandler->battles->makePlayerBattleAction(BattleID(0), PlayerColor(0), action));
	ASSERT_TRUE(battle()->getSide(BattleSide::ATTACKER).demonicReserve.empty());
	ASSERT_EQ(battle()->getSide(BattleSide::ATTACKER).pendingDemonicGates.size(), 1u);
	const auto & pending = battle()->getSide(BattleSide::ATTACKER).pendingDemonicGates.front();
	ASSERT_EQ(pending.position, destination);
	const auto reservedAccessibility = battle()->getAccessibility();
	EXPECT_TRUE(reservedAccessibility.isDemonicGateReserved(destination));
	EXPECT_EQ(reservedAccessibility[destination.toInt()], EAccessibility::DEMONIC_GATE_RESERVED);
	EXPECT_FALSE(reservedAccessibility.accessible(destination, false, BattleSide::ATTACKER));
	EXPECT_TRUE(reservedAccessibility.accessibleForDemonicGateArrival(destination, false,
		BattleSide::ATTACKER, destination, false));
	EXPECT_FALSE(battle()->battleGetAvailableHexes(active, false).contains(destination));
	EXPECT_TRUE(battle()->getPath(active->getPosition(), destination, active).first.empty());
	ReachabilityInfo::Parameters flyingParameters(active, active->getPosition());
	flyingParameters.flying = true;
	EXPECT_FALSE(battle()->getReachability(flyingParameters).isReachable(destination));

	const auto devilId = CreatureID(CreatureID::decode("core:devil"));
	ASSERT_TRUE(devilId.hasValue());
	const auto * devil = devilId.toCreature();
	ASSERT_NE(devil, nullptr);
	ASSERT_FALSE(devil->sounds.startMoving.empty());
	const auto arrivalSoundCount = [&]()
	{
		return std::ranges::count_if(server.battleAnimations, [&devil](const auto & pack)
		{
			return pack.sound == devil->sounds.startMoving;
		});
	};
	EXPECT_EQ(arrivalSoundCount(), 0);

	endRound();
	const auto gated = battle()->battleGetStacksIf([](const CStack * stack)
	{
		return stack->unitSlot() == SlotID::SUMMONED_SLOT_PLACEHOLDER
			&& stack->creatureId() == creatureByName("core:imp") && stack->getCount() == 12;
	});
	ASSERT_EQ(gated.size(), 1u);
	EXPECT_EQ(gated.front()->getPosition(), destination);
	EXPECT_EQ(arrivalSoundCount(), 1);
	const auto soundPack = std::ranges::find_if(server.battleAnimations, [&devil](const auto & pack)
	{
		return pack.sound == devil->sounds.startMoving;
	});
	ASSERT_NE(soundPack, server.battleAnimations.end());
	EXPECT_TRUE(soundPack->animation.empty());
	ASSERT_EQ(soundPack->targets.size(), 1u);
	EXPECT_EQ(soundPack->targets.front().unitID, static_cast<int32_t>(gated.front()->unitId()));
	EXPECT_EQ(soundPack->targets.front().tile, destination);
	EXPECT_TRUE(battle()->getSide(BattleSide::ATTACKER).pendingDemonicGates.empty());
	ASSERT_EQ(battle()->getSide(BattleSide::ATTACKER).gatedDemonicStacks.size(), 1u);
	EXPECT_EQ(battle()->getSide(BattleSide::ATTACKER).gatedDemonicStacks.front().unitId, gated.front()->unitId());
	EXPECT_TRUE(hasBattleLogFragment("Ordinary Gate brings forth 12"));
	EXPECT_FALSE(hasBattleLogFragment("Reinforced Gate grants"));
	EXPECT_FALSE(hasBattleLogFragment("Infernal Beacon grants"));
	EXPECT_FALSE(hasBattleLogFragment("Reserve Discipline prevents"));
}

TEST_F(NewHorizonsDemonicGatingTest, MasterGatePreservesTheFirstRegularGateActivationOnly)
{
	grantMasterGate();
	const auto * active = battle()->battleActiveUnit();
	ASSERT_NE(active, nullptr);
	const auto unitId = active->unitId();
	const auto serialBefore = battle()->getActivationSerial();
	const auto moraleActivationsBefore = std::ranges::count_if(server.stackActivations, [](const auto & activation)
	{
		return activation.reason == BattleUnitTurnReason::MORALE;
	});
	addUntilActivationBonus(active);
	addUntilGetsTurnBonus(active);
	auto & side = battle()->getSide(BattleSide::ATTACKER);
	auto & fortune = side.sylvanLuck;
	fortune.forestsFavor = true;
	fortune.positiveLuckUnits.insert(unitId);
	fortune.speedUnits.insert(unitId);

	BattleAction gate;
	gate.actionType = EActionType::DEMONIC_GATING;
	gate.side = BattleSide::ATTACKER;
	gate.stackNumber = unitId;
	gate.gatingCreature = creatureByName("core:imp");
	const auto gateHex = legalGateHex(active);
	ASSERT_TRUE(gateHex.isAvailable());
	gate.aimToHex(gateHex);
	const auto activationCountBefore = server.stackActivations.size();
	ASSERT_TRUE(gameHandler->battles->makePlayerBattleAction(BattleID(0), PlayerColor(0), gate));

	EXPECT_TRUE(side.masterGateUsed);
	EXPECT_EQ(battle()->getActiveStackID(), static_cast<int32_t>(unitId));
	EXPECT_FALSE(active->moved());
	EXPECT_FALSE(active->getAllBonuses(Bonus::UntilActivationEnds)->empty());
	EXPECT_FALSE(active->getAllBonuses(Bonus::UntilGetsTurn)->empty());
	EXPECT_TRUE(fortune.speedUnits.contains(unitId));
	EXPECT_EQ(battle()->getActivationSerial(), serialBefore);
	ASSERT_EQ(server.stackActivations.size(), activationCountBefore + 1);
	EXPECT_EQ(server.stackActivations.back().reason, BattleUnitTurnReason::MASTER_GATE_CONTINUATION);
	EXPECT_EQ(std::ranges::count_if(server.stackActivations, [](const auto & activation)
	{
		return activation.reason == BattleUnitTurnReason::MORALE;
	}), moraleActivationsBefore);

	ASSERT_TRUE(gameHandler->battles->makePlayerBattleAction(BattleID(0), PlayerColor(0),
		BattleAction::makeDefend(active)));
	EXPECT_TRUE(active->getAllBonuses(Bonus::UntilActivationEnds)->empty());
	EXPECT_TRUE(fortune.speedUnits.empty());
}

TEST_F(NewHorizonsDemonicGatingTest, MasterGateContinuationMayOpenAnotherGateButDoesNotMakeItFree)
{
	grantMasterGate();
	const auto * active = battle()->battleActiveUnit();
	ASSERT_NE(active, nullptr);
	const auto unitId = active->unitId();
	BattleAction firstGate;
	firstGate.actionType = EActionType::DEMONIC_GATING;
	firstGate.side = BattleSide::ATTACKER;
	firstGate.stackNumber = unitId;
	firstGate.gatingCreature = creatureByName("core:imp");
	const auto firstGateHex = legalGateHex(active);
	ASSERT_TRUE(firstGateHex.isAvailable());
	firstGate.aimToHex(firstGateHex);
	ASSERT_TRUE(gameHandler->battles->makePlayerBattleAction(BattleID(0), PlayerColor(0), firstGate));
	ASSERT_TRUE(battle()->getSide(BattleSide::ATTACKER).masterGateUsed);
	ASSERT_FALSE(active->moved());

	auto & side = battle()->getSide(BattleSide::ATTACKER);
	side.demonicReserve[creatureByName("core:imp")] = 3;
	addUntilActivationBonus(active);
	const auto masterContinuationsBefore = std::ranges::count_if(server.stackActivations, [](const auto & activation)
	{
		return activation.reason == BattleUnitTurnReason::MASTER_GATE_CONTINUATION;
	});

	BattleAction secondGate = firstGate;
	secondGate.target.clear();
	const auto secondGateHex = legalGateHex(active);
	ASSERT_TRUE(secondGateHex.isAvailable());
	secondGate.aimToHex(secondGateHex);
	ASSERT_TRUE(gameHandler->battles->makePlayerBattleAction(BattleID(0), PlayerColor(0), secondGate));
	EXPECT_TRUE(side.masterGateUsed);
	EXPECT_EQ(side.pendingDemonicGates.size(), 2u);
	EXPECT_TRUE(side.demonicReserve.empty());
	EXPECT_TRUE(active->moved());
	EXPECT_TRUE(active->getAllBonuses(Bonus::UntilActivationEnds)->empty());
	EXPECT_EQ(std::ranges::count_if(server.stackActivations, [](const auto & activation)
	{
		return activation.reason == BattleUnitTurnReason::MASTER_GATE_CONTINUATION;
	}), masterContinuationsBefore);
}

TEST_F(NewHorizonsDemonicGatingTest, SuccessfulMobileMasterGateRestoresItsStartActionMovementState)
{
	grantMasterGate(true);
	const auto * active = battle()->battleActiveUnit();
	ASSERT_NE(active, nullptr);
	const auto unitId = active->unitId();
	const int movementLimit = static_cast<int>(active->getMovementRange(0) / 2);
	const auto [movement, gateHex] = mobileMoveAndGate(active, 1, movementLimit, true);
	ASSERT_TRUE(movement.isAvailable());
	ASSERT_TRUE(gateHex.isAvailable());
	const auto serialBefore = battle()->getActivationSerial();
	const auto moraleActivationsBefore = std::ranges::count_if(server.stackActivations, [](const auto & activation)
	{
		return activation.reason == BattleUnitTurnReason::MORALE;
	});
	addUntilActivationBonus(active);
	addUntilGetsTurnBonus(active);
	auto & fortune = battle()->getSide(BattleSide::ATTACKER).sylvanLuck;
	fortune.forestsFavor = true;
	fortune.positiveLuckUnits.insert(unitId);
	fortune.speedUnits.insert(unitId);

	BattleAction action;
	action.actionType = EActionType::DEMONIC_GATING;
	action.side = BattleSide::ATTACKER;
	action.stackNumber = unitId;
	action.gatingCreature = creatureByName("core:imp");
	action.aimToHex(movement);
	action.aimToHex(gateHex);
	const auto activationCountBefore = server.stackActivations.size();
	ASSERT_TRUE(gameHandler->battles->makePlayerBattleAction(BattleID(0), PlayerColor(0), action));

	const auto & side = battle()->getSide(BattleSide::ATTACKER);
	EXPECT_TRUE(side.masterGateUsed);
	ASSERT_EQ(side.pendingDemonicGates.size(), 1u);
	EXPECT_EQ(side.pendingDemonicGates.front().position, gateHex);
	EXPECT_EQ(battle()->getActiveStackID(), static_cast<int32_t>(unitId));
	EXPECT_EQ(battle()->battleGetStackByID(unitId, false)->getPosition(), movement);
	EXPECT_FALSE(active->moved());
	EXPECT_FALSE(active->getAllBonuses(Bonus::UntilActivationEnds)->empty());
	EXPECT_FALSE(active->getAllBonuses(Bonus::UntilGetsTurn)->empty());
	EXPECT_TRUE(fortune.speedUnits.contains(unitId));
	EXPECT_EQ(battle()->getActivationSerial(), serialBefore);
	ASSERT_EQ(server.stackActivations.size(), activationCountBefore + 1);
	EXPECT_EQ(server.stackActivations.back().reason, BattleUnitTurnReason::MASTER_GATE_CONTINUATION);
	EXPECT_EQ(std::ranges::count_if(server.stackActivations, [](const auto & activation)
	{
		return activation.reason == BattleUnitTurnReason::MORALE;
	}), moraleActivationsBefore);
}

TEST_F(NewHorizonsDemonicGatingTest, FailedPostMoveGateConsumesActivationWithoutSpendingMasterGate)
{
	grantMasterGate(true);
	const auto * active = battle()->battleActiveUnit();
	ASSERT_NE(active, nullptr);
	const auto unitId = active->unitId();
	const int movementLimit = static_cast<int>(active->getMovementRange(0) / 2);
	const auto [movement, gateHex, stoppingHex] = mobileMoveGateAndEarlyStop(active, movementLimit);
	ASSERT_TRUE(movement.isAvailable());
	ASSERT_TRUE(gateHex.isAvailable());
	ASSERT_TRUE(stoppingHex.isAvailable());
	ASSERT_GT(BattleHex::getDistance(stoppingHex, gateHex), 3);

	auto trap = std::make_shared<SpellCreatedObstacle>();
	trap->uniqueID = 7901;
	trap->ID = SpellID::LAND_MINE;
	trap->pos = stoppingHex;
	trap->customSize.insert(stoppingHex);
	trap->casterSide = BattleSide::DEFENDER;
	trap->passable = true;
	trap->trap = true;
	trap->hidden = true;
	trap->nativeVisible = false; // The route is legal until the unseen trap interrupts it.
	battle()->obstacles.push_back(trap);
	Bonus moralePenalty(BonusDuration::ONE_BATTLE, BonusType::MORALE,
		BonusSource::OTHER, -3, BonusSourceID());
	SetStackEffect moraleEffect;
	moraleEffect.battleID = BattleID(0);
	moraleEffect.toAdd.emplace_back(unitId, std::vector<Bonus>{moralePenalty});
	gameHandler->sendAndApply(moraleEffect);
	addUntilActivationBonus(active);

	BattleAction action;
	action.actionType = EActionType::DEMONIC_GATING;
	action.side = BattleSide::ATTACKER;
	action.stackNumber = unitId;
	action.gatingCreature = creatureByName("core:imp");
	action.aimToHex(movement);
	action.aimToHex(gateHex);
	ASSERT_TRUE(gameHandler->battles->makePlayerBattleAction(BattleID(0), PlayerColor(0), action));

	const auto * stopped = battle()->battleGetStackByID(unitId, false);
	ASSERT_NE(stopped, nullptr);
	EXPECT_EQ(stopped->getPosition(), stoppingHex);
	EXPECT_TRUE(stopped->moved());
	EXPECT_TRUE(stopped->getAllBonuses(Bonus::UntilActivationEnds)->empty());
	EXPECT_FALSE(battle()->getSide(BattleSide::ATTACKER).masterGateUsed);
	EXPECT_EQ(battle()->getSide(BattleSide::ATTACKER).demonicReserve.at(creatureByName("core:imp")), 12);
	EXPECT_TRUE(battle()->getSide(BattleSide::ATTACKER).pendingDemonicGates.empty());
	EXPECT_NE(battle()->getActiveStackID(), static_cast<int32_t>(unitId));
	ASSERT_FALSE(server.stackActivations.empty());
	EXPECT_NE(server.stackActivations.back().reason, BattleUnitTurnReason::MASTER_GATE_CONTINUATION);
}

TEST_F(NewHorizonsDemonicGatingTest, TeleportRejectsPendingGateHeadAndDoubleWideRearWithoutSpendingHeroAction)
{
	const auto * gateSource = battle()->battleActiveUnit();
	ASSERT_NE(gateSource, nullptr);
	ASSERT_EQ(gateSource->unitSide(), BattleSide::ATTACKER);
	const uint32_t gateSourceId = gateSource->unitId();

	const auto hellHound = creatureByName("core:hellHound");
	ASSERT_TRUE(hellHound.hasValue());
	ASSERT_TRUE(hellHound.toCreature()->isDoubleWide());
	const BattleHex targetStart = legalWideStackHex(BattleSide::ATTACKER);
	ASSERT_TRUE(targetStart.isAvailable());
	auto * target = addStack(BattleSide::ATTACKER, hellHound, targetStart, 1);
	ASSERT_NE(target, nullptr);
	const auto * gateSourceAfterAdd = battle()->battleGetStackByID(gateSourceId, false);
	ASSERT_NE(gateSourceAfterAdd, nullptr);
	ASSERT_EQ(battle()->battleActiveUnit()->unitId(), gateSourceId);
	// Keep this stack immediately after the already-active Gate source. Initiative
	// is distinct from movement speed in the New Horizons ruleset.
	target->addNewBonus(std::make_shared<Bonus>(BonusDuration::PERMANENT,
		BonusType::STACKS_INITIATIVE_FLAT, BonusSource::OTHER, 100, BonusSourceID()));
	ASSERT_GT(target->getInitiative(0), gateSourceAfterAdd->getInitiative(0));

	const auto sorceryMagic = SecondarySkill::decode("new-horizons:sorceryMagic");
	ASSERT_GE(sorceryMagic, 0);
	attackerSideHero->setSecSkillLevel(SecondarySkill(sorceryMagic), 2, ChangeValueMode::ABSOLUTE);
	giveArtifact(attackerSideHero, ArtifactID::SPELLBOOK, ArtifactPosition::SPELLBOOK);
	attackerSideHero->addSpellToSpellbook(SpellID::TELEPORT);
	setTestSpellPointTotal(attackerSideHero, 100);
	ASSERT_EQ(battle()->battleCanCastSpell(attackerSideHero, spells::Mode::HERO), ESpellCastProblem::OK);

	const auto [gateHex, rearOnlyHead] = legalGateWithRearOnlyTeleportHex(gateSourceAfterAdd, target);
	ASSERT_TRUE(gateHex.isAvailable());
	ASSERT_TRUE(rearOnlyHead.isAvailable());
	ASSERT_NE(gateHex, rearOnlyHead);
	const auto accessibilityBeforeGate = battle()->getAccessibility(target);
	ASSERT_TRUE(accessibilityBeforeGate.accessible(gateHex, target));
	ASSERT_TRUE(accessibilityBeforeGate.accessible(rearOnlyHead, target));
	const BattleHex freeTeleportHead = legalFreeTeleportHex(target, gateHex, rearOnlyHead);
	ASSERT_TRUE(freeTeleportHead.isAvailable());
	ASSERT_TRUE(accessibilityBeforeGate.accessible(freeTeleportHead, target));

	const auto startingRound = battle()->getRound();
	BattleAction gate;
	gate.actionType = EActionType::DEMONIC_GATING;
	gate.side = BattleSide::ATTACKER;
	gate.stackNumber = gateSourceId;
	gate.gatingCreature = creatureByName("core:imp");
	gate.aimToHex(gateHex);
	ASSERT_TRUE(gameHandler->battles->makePlayerBattleAction(BattleID(0), PlayerColor(0), gate));
	EXPECT_EQ(battle()->getRound(), startingRound);
	ASSERT_EQ(battle()->battleActiveUnit()->unitId(), target->unitId());
	EXPECT_EQ(battle()->battleActiveUnit()->unitSide(), BattleSide::ATTACKER);

	const auto & pendingAfterGate = battle()->getSide(BattleSide::ATTACKER).pendingDemonicGates;
	ASSERT_EQ(pendingAfterGate.size(), 1u);
	EXPECT_EQ(pendingAfterGate.front().position, gateHex);
	EXPECT_EQ(pendingAfterGate.front().arrivalRound, startingRound + 1);
	EXPECT_EQ(pendingAfterGate.front().sourceUnitId, gateSourceId);
	EXPECT_TRUE(battle()->getAccessibility().isDemonicGateReserved(gateHex));
	const auto accessibilityAfterGate = battle()->getAccessibility(target);
	EXPECT_FALSE(accessibilityAfterGate.accessible(gateHex, target));
	EXPECT_TRUE(accessibilityAfterGate.accessible(rearOnlyHead, false, BattleSide::ATTACKER));
	EXPECT_FALSE(accessibilityAfterGate.accessible(rearOnlyHead, target));
	EXPECT_TRUE(accessibilityAfterGate.accessible(freeTeleportHead, target));

	const auto assertRejectedTeleportPreservesState = [&](const BattleHex & destination)
	{
		const auto positionBefore = target->getPosition();
		const auto manaBefore = attackerSideHero->getManaAvailable();
		const auto spellCountBefore = battle()->getSide(BattleSide::ATTACKER).castSpellsCount;
		const auto activeStackBefore = battle()->getActiveStackID();
		const auto pending = battle()->getSide(BattleSide::ATTACKER).pendingDemonicGates.front();
		EXPECT_FALSE(castTeleport(target, destination));
		EXPECT_EQ(target->getPosition(), positionBefore);
		EXPECT_EQ(attackerSideHero->getManaAvailable(), manaBefore);
		EXPECT_EQ(battle()->getSide(BattleSide::ATTACKER).castSpellsCount, spellCountBefore);
		EXPECT_FALSE(battle()->getSide(BattleSide::ATTACKER).heroCommandUsed);
		EXPECT_EQ(battle()->getActiveStackID(), activeStackBefore);
		EXPECT_EQ(battle()->getRound(), startingRound);
		const auto & pendingAfterReject = battle()->getSide(BattleSide::ATTACKER).pendingDemonicGates;
		ASSERT_EQ(pendingAfterReject.size(), 1u);
		EXPECT_EQ(pendingAfterReject.front().position, pending.position);
		EXPECT_EQ(pendingAfterReject.front().count, pending.count);
		EXPECT_EQ(pendingAfterReject.front().arrivalRound, pending.arrivalRound);
		EXPECT_EQ(pendingAfterReject.front().sourceUnitId, pending.sourceUnitId);
		EXPECT_TRUE(battle()->getAccessibility().isDemonicGateReserved(gateHex));
	};

	// The requested head hex and the rear-only-overlap destination were both
	// Teleport-accessible before Gate reserved its landing footprint.
	assertRejectedTeleportPreservesState(gateHex);
	assertRejectedTeleportPreservesState(rearOnlyHead);
	EXPECT_EQ(battle()->battleCanCastSpell(attackerSideHero, spells::Mode::HERO), ESpellCastProblem::OK);

	// A clear Teleport through the same authoritative request path is still legal,
	// proving the two preceding rejections were caused by Gate's footprint.
	const auto manaBeforeLegalTeleport = attackerSideHero->getManaAvailable();
	const auto spellCountBeforeLegalTeleport = battle()->getSide(BattleSide::ATTACKER).castSpellsCount;
	ASSERT_TRUE(castTeleport(target, freeTeleportHead));
	EXPECT_EQ(target->getPosition(), freeTeleportHead);
	EXPECT_LT(attackerSideHero->getManaAvailable(), manaBeforeLegalTeleport);
	EXPECT_EQ(battle()->getSide(BattleSide::ATTACKER).castSpellsCount, spellCountBeforeLegalTeleport + 1);
	EXPECT_EQ(battle()->getRound(), startingRound);
	ASSERT_EQ(battle()->getSide(BattleSide::ATTACKER).pendingDemonicGates.size(), 1u);
	EXPECT_EQ(battle()->getSide(BattleSide::ATTACKER).pendingDemonicGates.front().position, gateHex);
}

TEST_F(NewHorizonsDemonicGatingTest, BlockedLandingKeepsItsReservationInsteadOfRelocating)
{
	const auto * active = battle()->battleActiveUnit();
	ASSERT_NE(active, nullptr);
	const BattleHex destination = legalGateHex(active);
	ASSERT_TRUE(destination.isAvailable());

	BattleAction action;
	action.actionType = EActionType::DEMONIC_GATING;
	action.side = BattleSide::ATTACKER;
	action.stackNumber = active->unitId();
	action.gatingCreature = creatureByName("core:imp");
	action.aimToHex(destination);
	ASSERT_TRUE(gameHandler->battles->makePlayerBattleAction(BattleID(0), PlayerColor(0), action));

	// A passable obstacle is not a movement-path blocker, but it still makes a landing illegal.
	auto obstacle = std::make_shared<SpellCreatedObstacle>();
	obstacle->pos = destination;
	obstacle->passable = true;
	obstacle->customSize.insert(destination);
	battle()->obstacles.push_back(obstacle);

	endRound();

	const auto & side = battle()->getSide(BattleSide::ATTACKER);
	ASSERT_EQ(side.pendingDemonicGates.size(), 1u);
	EXPECT_EQ(side.pendingDemonicGates.front().position, destination);
	EXPECT_EQ(side.pendingDemonicGates.front().count, 12);
	EXPECT_TRUE(battle()->getAccessibility().isDemonicGateReserved(destination));
	EXPECT_TRUE(std::ranges::none_of(side.gatedDemonicStacks, [](const auto & gated)
	{
		return gated.creature == creatureByName("core:imp");
	}));
	const auto devilId = CreatureID(CreatureID::decode("core:devil"));
	ASSERT_TRUE(devilId.hasValue());
	const auto * devil = devilId.toCreature();
	ASSERT_NE(devil, nullptr);
	EXPECT_TRUE(std::ranges::none_of(server.battleAnimations, [devil](const auto & pack)
	{
		return pack.sound == devil->sounds.startMoving;
	}));
}

TEST_F(NewHorizonsDemonicGatingTest, DoubleWidePendingGateReservesBothHexesAndCanUseItsOwnFootprint)
{
	const auto hellHound = creatureByName("core:hellHound");
	ASSERT_TRUE(hellHound.hasValue());
	ASSERT_TRUE(hellHound.toCreature()->isDoubleWide());
	const BattleHex position(8, 5);
	auto & pending = battle()->getSide(BattleSide::ATTACKER).pendingDemonicGates;
	pending.push_back({hellHound, 4, position, battle()->getRound() + 1});

	const auto accessibility = battle()->getAccessibility();
	const auto footprint = battle::Unit::getHexes(position, true, BattleSide::ATTACKER);
	ASSERT_EQ(footprint.size(), 2u);
	for(const auto & hex : footprint)
	{
		EXPECT_TRUE(accessibility.isDemonicGateReserved(hex));
		EXPECT_FALSE(accessibility.accessible(hex, false, BattleSide::DEFENDER));
	}
	EXPECT_FALSE(accessibility.accessible(position, true, BattleSide::ATTACKER));
	EXPECT_TRUE(accessibility.accessibleForDemonicGateArrival(position, true, BattleSide::ATTACKER,
		position, true));
	const auto accessibleHexOverride = battle()->getAccessibility(footprint);
	for(const auto & hex : footprint)
	{
		EXPECT_TRUE(accessibleHexOverride.isDemonicGateReserved(hex));
		EXPECT_FALSE(accessibleHexOverride.accessible(hex, false, BattleSide::ATTACKER));
	}
}

TEST_F(NewHorizonsDemonicGatingTest, ArrivalExceptionIgnoresOnlyItsOwnReservationAndPreservesBlockers)
{
	const BattleHex position(8, 5);
	AccessibilityInfo oneReservation;
	oneReservation.fill(EAccessibility::ACCESSIBLE);
	oneReservation.reserveDemonicGateFootprint(position, false, BattleSide::ATTACKER);
	EXPECT_TRUE(oneReservation.accessibleForDemonicGateArrival(position, false, BattleSide::ATTACKER,
		position, false));
	oneReservation.reserveDemonicGateFootprint(position, false, BattleSide::ATTACKER);
	EXPECT_FALSE(oneReservation.accessibleForDemonicGateArrival(position, false, BattleSide::ATTACKER,
		position, false));

	AccessibilityInfo occupied;
	occupied.fill(EAccessibility::ACCESSIBLE);
	occupied[position.toInt()] = EAccessibility::ALIVE_STACK;
	occupied.reserveDemonicGateFootprint(position, false, BattleSide::ATTACKER);
	EXPECT_FALSE(occupied.accessibleForDemonicGateArrival(position, false, BattleSide::ATTACKER,
		position, false));

	AccessibilityInfo obstructed;
	obstructed.fill(EAccessibility::ACCESSIBLE);
	obstructed[position.toInt()] = EAccessibility::OBSTACLE;
	obstructed.reserveDemonicGateFootprint(position, false, BattleSide::ATTACKER);
	EXPECT_FALSE(obstructed.accessibleForDemonicGateArrival(position, false, BattleSide::ATTACKER,
		position, false));
}

TEST_F(NewHorizonsDemonicGatingTest, RejectsUnavailableAndOutOfRangeSelectionsWithoutSpendingTurn)
{
	const auto * active = battle()->battleActiveUnit();
	ASSERT_NE(active, nullptr);
	BattleAction action;
	action.actionType = EActionType::DEMONIC_GATING;
	action.side = BattleSide::ATTACKER;
	action.stackNumber = active->unitId();
	action.gatingCreature = creatureByName("core:devil");
	action.aimToHex(BattleHex(rightHex));
	EXPECT_FALSE(gameHandler->battles->makePlayerBattleAction(BattleID(0), PlayerColor(0), action));
	EXPECT_FALSE(active->moved());
	EXPECT_EQ(battle()->getSide(BattleSide::ATTACKER).demonicReserve.at(creatureByName("core:imp")), 12);
	EXPECT_FALSE(hasBattleLogFragment("Gate brings forth"));
}

TEST_F(NewHorizonsDemonicGatingTest, WideGateAuthoritativelyExtendsPlacementRangeToFive)
{
	grantGatingPerk("new-horizons:demonicGating.wideGate");
	const auto * active = battle()->battleActiveUnit();
	ASSERT_NE(active, nullptr);
	const BattleHex destination = gateHexAtDistance(active, 4, 5);
	ASSERT_TRUE(destination.isAvailable());

	BattleAction action;
	action.actionType = EActionType::DEMONIC_GATING;
	action.side = BattleSide::ATTACKER;
	action.stackNumber = active->unitId();
	action.gatingCreature = creatureByName("core:imp");
	action.aimToHex(destination);
	EXPECT_TRUE(gameHandler->battles->makePlayerBattleAction(BattleID(0), PlayerColor(0), action));
}

TEST_F(NewHorizonsDemonicGatingTest, GateBeyondThreeHexesIsRejectedWithoutWideGate)
{
	const auto * active = battle()->battleActiveUnit();
	ASSERT_NE(active, nullptr);
	const BattleHex destination = gateHexAtDistance(active, 4, 5);
	ASSERT_TRUE(destination.isAvailable());

	BattleAction action;
	action.actionType = EActionType::DEMONIC_GATING;
	action.side = BattleSide::ATTACKER;
	action.stackNumber = active->unitId();
	action.gatingCreature = creatureByName("core:imp");
	action.aimToHex(destination);
	EXPECT_FALSE(gameHandler->battles->makePlayerBattleAction(BattleID(0), PlayerColor(0), action));
	EXPECT_FALSE(active->moved());
	EXPECT_EQ(battle()->getSide(BattleSide::ATTACKER).demonicReserve.at(creatureByName("core:imp")), 12);
}

TEST_F(NewHorizonsDemonicGatingTest, SwiftGateArrivesBeforeTheRoundCounterAdvances)
{
	grantGatingPerk("new-horizons:demonicGating.swiftGate");
	const auto * active = battle()->battleActiveUnit();
	ASSERT_NE(active, nullptr);
	const BattleHex destination = legalGateHex(active);
	ASSERT_TRUE(destination.isAvailable());
	const int32_t openingRound = battle()->getRound();
	server.unitAdditionRounds.clear();

	BattleAction action;
	action.actionType = EActionType::DEMONIC_GATING;
	action.side = BattleSide::ATTACKER;
	action.stackNumber = active->unitId();
	action.gatingCreature = creatureByName("core:imp");
	action.aimToHex(destination);
	ASSERT_TRUE(gameHandler->battles->makePlayerBattleAction(BattleID(0), PlayerColor(0), action));
	endRound();

	ASSERT_EQ(server.unitAdditionRounds.size(), 1u);
	EXPECT_EQ(server.unitAdditionRounds.front(), openingRound);
	EXPECT_EQ(battle()->getRound(), openingRound + 1);
	EXPECT_TRUE(hasBattleLogFragment("Swift Gate brings forth 12"));
}

TEST_F(NewHorizonsDemonicGatingTest, HellfireArrivalDealsFifteenPercentAggregateHealthToAdjacentEnemies)
{
	grantGatingPerk("new-horizons:demonicGating.hellfireArrival");
	const auto * active = battle()->battleActiveUnit();
	ASSERT_NE(active, nullptr);
	const auto [destination, enemyHex] = adjacentGateAndEnemyHexes(active);
	ASSERT_TRUE(destination.isAvailable());
	ASSERT_TRUE(enemyHex.isAvailable());
	BattleHex secondEnemyHex;
	const auto accessibility = battle()->getAccessibility();
	for(const auto candidate : destination.getNeighbouringTiles())
	{
		if(candidate != enemyHex && accessibility.accessible(candidate, false, BattleSide::DEFENDER)
			&& !battle()->battleGetUnitByPos(candidate, true))
		{
			secondEnemyHex = candidate;
			break;
		}
	}
	ASSERT_TRUE(secondEnemyHex.isAvailable());
	auto * firstEnemy = addStack(BattleSide::DEFENDER, creatureByName("core:imp"), enemyHex, 100);
	auto * secondEnemy = addStack(BattleSide::DEFENDER, creatureByName("core:imp"), secondEnemyHex, 100);
	ASSERT_NE(firstEnemy, nullptr);
	ASSERT_NE(secondEnemy, nullptr);
	const uint32_t firstEnemyId = firstEnemy->unitId();
	const uint32_t secondEnemyId = secondEnemy->unitId();
	const int64_t firstHealthBefore = firstEnemy->getAvailableHealth();
	const int64_t secondHealthBefore = secondEnemy->getAvailableHealth();
	server.injuries.clear();
	active = battle()->battleActiveUnit();
	ASSERT_NE(active, nullptr);

	BattleAction action;
	action.actionType = EActionType::DEMONIC_GATING;
	action.side = BattleSide::ATTACKER;
	action.stackNumber = active->unitId();
	action.gatingCreature = creatureByName("core:imp");
	action.aimToHex(destination);
	ASSERT_TRUE(gameHandler->battles->makePlayerBattleAction(BattleID(0), PlayerColor(0), action));
	endRound();

	const auto gated = battle()->battleGetStacksIf([](const CStack * stack)
	{
		return stack->unitSlot() == SlotID::SUMMONED_SLOT_PLACEHOLDER
			&& stack->unitSide() == BattleSide::ATTACKER;
	});
	ASSERT_EQ(gated.size(), 1u);
	const auto * damagedFirst = battle()->battleGetStackByID(firstEnemyId, false);
	const auto * damagedSecond = battle()->battleGetStackByID(secondEnemyId, false);
	ASSERT_NE(damagedFirst, nullptr);
	ASSERT_NE(damagedSecond, nullptr);
	const int64_t expectedPerEnemy = (gated.front()->getAvailableHealth() * 15 / 100) / 2;
	EXPECT_EQ(firstHealthBefore - damagedFirst->getAvailableHealth(), expectedPerEnemy);
	EXPECT_EQ(secondHealthBefore - damagedSecond->getAvailableHealth(), expectedPerEnemy);
	ASSERT_EQ(server.injuries.size(), 1u);
	ASSERT_EQ(server.injuries.front().stacks.size(), 2u);
	EXPECT_EQ(server.injuries.front().stacks.front().damageAmount, expectedPerEnemy);
	EXPECT_EQ(server.injuries.front().stacks.back().damageAmount, expectedPerEnemy);
	const auto & hit = server.injuries.front().stacks.front();
	EXPECT_TRUE(hasBattleLogFragment("Hellfire from 12"));
	EXPECT_TRUE(hasBattleLogFragment("hits 100"));
	EXPECT_TRUE(hasBattleLogFragment("for " + std::to_string(hit.damageAmount) + " damage, killing "
		+ std::to_string(hit.killedAmount)));
	EXPECT_EQ(std::ranges::count_if(server.battleLogLines, [](const auto & line)
	{
		return line.starts_with("Hellfire from ");
	}), 2);
}

TEST_F(NewHorizonsDemonicGatingTest, HellfireLethalKillByGatedUnitArmsChainGate)
{
	grantChainGate(false, true);
	ASSERT_TRUE(attackerSideHero->hasActivePerk(
		"new-horizons:demonicGating", "new-horizons:demonicGating.hellfireArrival"));

	const auto * active = battle()->battleActiveUnit();
	ASSERT_NE(active, nullptr);
	const auto [destination, enemyHex] = adjacentGateAndEnemyHexes(active);
	ASSERT_TRUE(destination.isAvailable());
	ASSERT_TRUE(enemyHex.isAvailable());
	auto * enemy = addStack(BattleSide::DEFENDER, creatureByName("core:imp"), enemyHex, 1);
	ASSERT_NE(enemy, nullptr);
	server.injuries.clear();

	BattleAction action;
	action.actionType = EActionType::DEMONIC_GATING;
	action.side = BattleSide::ATTACKER;
	action.stackNumber = active->unitId();
	action.gatingCreature = creatureByName("core:imp");
	action.aimToHex(destination);
	ASSERT_TRUE(gameHandler->battles->makePlayerBattleAction(BattleID(0), PlayerColor(0), action));
	endRound();

	const auto & gated = battle()->getSide(BattleSide::ATTACKER).gatedDemonicStacks;
	ASSERT_EQ(gated.size(), 1u);
	EXPECT_TRUE(battle()->getSide(BattleSide::ATTACKER).chainGateArmed);
	EXPECT_TRUE(std::ranges::any_of(server.injuries, [&gated](const auto & injury)
	{
		return std::ranges::any_of(injury.stacks, [&gated](const auto & hit)
		{
			return hit.attackerID == gated.front().unitId && hit.killed()
				&& !hit.cloneKilled() && !hit.willRebirth();
		});
	}));
}

TEST_F(NewHorizonsDemonicGatingTest, ReinforcedGateAddsTwentyPercentTemporaryHealthConsumedFirst)
{
	grantGatingPerk("new-horizons:demonicGating.reinforcedGate");
	const auto * active = battle()->battleActiveUnit();
	ASSERT_NE(active, nullptr);
	const BattleHex destination = legalGateHex(active);
	ASSERT_TRUE(destination.isAvailable());

	BattleAction action;
	action.actionType = EActionType::DEMONIC_GATING;
	action.side = BattleSide::ATTACKER;
	action.stackNumber = active->unitId();
	action.gatingCreature = creatureByName("core:imp");
	action.aimToHex(destination);
	ASSERT_TRUE(gameHandler->battles->makePlayerBattleAction(BattleID(0), PlayerColor(0), action));
	endRound();

	const auto gated = battle()->battleGetStacksIf([](const CStack * stack)
	{
		return stack->unitSlot() == SlotID::SUMMONED_SLOT_PLACEHOLDER
			&& stack->unitSide() == BattleSide::ATTACKER;
	});
	ASSERT_EQ(gated.size(), 1u);
	const int64_t creatureHealth = gated.front()->getTotalHealth();
	const int64_t temporaryHealth = creatureHealth * 20 / 100;
	EXPECT_EQ(gated.front()->getHealth().getTemporaryHitPoints(), temporaryHealth);
	EXPECT_EQ(gated.front()->getAvailableHealth(), creatureHealth + temporaryHealth);
	EXPECT_TRUE(hasBattleLogFragment("Reinforced Gate grants " + std::to_string(temporaryHealth)
		+ " temporary Health"));
	EXPECT_FALSE(hasBattleLogFragment("Infernal Beacon grants"));
	EXPECT_FALSE(hasBattleLogFragment("Reserve Discipline prevents"));

	auto state = gated.front()->acquireState();
	int64_t damage = temporaryHealth;
	state->damage(damage);
	EXPECT_EQ(damage, temporaryHealth);
	EXPECT_EQ(state->getHealth().getTemporaryHitPoints(), 0);
	EXPECT_EQ(state->getAvailableHealth(), creatureHealth);
	EXPECT_EQ(state->getCount(), gated.front()->getCount());
}

TEST_F(NewHorizonsDemonicGatingTest, InfernalBeaconAddsTwoFlatInitiativeBesideInfernoAlly)
{
	grantGatingPerk("new-horizons:demonicGating.infernalBeacon", MasteryLevel::ADVANCED);
	const auto * active = battle()->battleActiveUnit();
	ASSERT_NE(active, nullptr);
	const int32_t ordinaryInitiative = active->getInitiative();
	const BattleHex destination = gateHexAtDistance(active, 1, 1);
	ASSERT_TRUE(destination.isAvailable());

	BattleAction action;
	action.actionType = EActionType::DEMONIC_GATING;
	action.side = BattleSide::ATTACKER;
	action.stackNumber = active->unitId();
	action.gatingCreature = creatureByName("core:imp");
	action.aimToHex(destination);
	ASSERT_TRUE(gameHandler->battles->makePlayerBattleAction(BattleID(0), PlayerColor(0), action));
	endRound();

	const auto gated = battle()->battleGetStacksIf([](const CStack * stack)
	{
		return stack->unitSlot() == SlotID::SUMMONED_SLOT_PLACEHOLDER
			&& stack->unitSide() == BattleSide::ATTACKER;
	});
	ASSERT_EQ(gated.size(), 1u);
	EXPECT_EQ(gated.front()->getInitiative(), ordinaryInitiative + 2);
	const auto bonus = gated.front()->getFirstBonus(Selector::type()(BonusType::STACKS_INITIATIVE_FLAT));
	ASSERT_NE(bonus, nullptr);
	EXPECT_EQ(bonus->turnsRemain, 1);
	EXPECT_TRUE(hasBattleLogFragment("Infernal Beacon grants +2 Initiative"));
}

TEST_F(NewHorizonsDemonicGatingTest, InfernalBeaconIsNotClaimedWithoutAdjacentInfernoAlly)
{
	grantGatingPerk("new-horizons:demonicGating.infernalBeacon", MasteryLevel::ADVANCED);
	const auto * active = battle()->battleActiveUnit();
	ASSERT_NE(active, nullptr);
	const BattleHex destination = gateHexAtDistance(active, 3, 3);
	ASSERT_TRUE(destination.isAvailable());

	BattleAction action;
	action.actionType = EActionType::DEMONIC_GATING;
	action.side = BattleSide::ATTACKER;
	action.stackNumber = active->unitId();
	action.gatingCreature = creatureByName("core:imp");
	action.aimToHex(destination);
	ASSERT_TRUE(gameHandler->battles->makePlayerBattleAction(BattleID(0), PlayerColor(0), action));
	endRound();

	EXPECT_TRUE(hasBattleLogFragment("Ordinary Gate brings forth 12"));
	EXPECT_FALSE(hasBattleLogFragment("Infernal Beacon grants"));
}

TEST_F(NewHorizonsDemonicGatingTest, InfernalBeaconRealArrivalExpiresInChildProjectionBeforeLiveAdvance)
{
	grantAdvancedGatingArrivalPerk("new-horizons:demonicGating.infernalBeacon");
	ASSERT_FALSE(HasFatalFailure());
	const auto * active = battle()->battleActiveUnit();
	ASSERT_NE(active, nullptr);
	const BattleHex destination = gateHexAtDistance(active, 1, 1);
	ASSERT_TRUE(destination.isAvailable());
	BattleAction action;
	action.actionType = EActionType::DEMONIC_GATING;
	action.side = BattleSide::ATTACKER;
	action.stackNumber = active->unitId();
	action.gatingCreature = creatureByName("core:imp");
	action.aimToHex(destination);
	ASSERT_TRUE(gameHandler->battles->makePlayerBattleAction(BattleID(0), PlayerColor(0), action));
	endRound();
	const auto gated = battle()->battleGetStacksIf([](const CStack * stack)
	{
		return stack->unitSlot() == SlotID::SUMMONED_SLOT_PLACEHOLDER
			&& stack->unitSide() == BattleSide::ATTACKER;
	});
	ASSERT_EQ(gated.size(), 1u);
	ASSERT_TRUE(hasBattleLogFragment("Infernal Beacon grants +2 Initiative"));
	expectOneRoundArrivalProjectionExpiry(gated.front(), BonusType::STACKS_INITIATIVE_FLAT, 2);
}

TEST_F(NewHorizonsDemonicGatingTest, ReserveDisciplineRealArrivalExpiresInChildProjectionBeforeLiveAdvance)
{
	grantAdvancedGatingArrivalPerk("new-horizons:demonicGating.reserveDiscipline");
	ASSERT_FALSE(HasFatalFailure());
	const auto * active = battle()->battleActiveUnit();
	ASSERT_NE(active, nullptr);
	const BattleHex destination = legalGateHex(active);
	ASSERT_TRUE(destination.isAvailable());
	BattleAction action;
	action.actionType = EActionType::DEMONIC_GATING;
	action.side = BattleSide::ATTACKER;
	action.stackNumber = active->unitId();
	action.gatingCreature = creatureByName("core:imp");
	action.aimToHex(destination);
	ASSERT_TRUE(gameHandler->battles->makePlayerBattleAction(BattleID(0), PlayerColor(0), action));
	endRound();
	const auto gated = battle()->battleGetStacksIf([](const CStack * stack)
	{
		return stack->unitSlot() == SlotID::SUMMONED_SLOT_PLACEHOLDER
			&& stack->unitSide() == BattleSide::ATTACKER;
	});
	ASSERT_EQ(gated.size(), 1u);
	ASSERT_TRUE(hasBattleLogFragment("Reserve Discipline prevents negative Morale"));
	expectOneRoundArrivalProjectionExpiry(gated.front(), BonusType::MINIMUM_MORALE, 0);
}

TEST_F(NewHorizonsDemonicGatingTest, ReserveDisciplineFloorsNegativeArrivalMoraleAtZero)
{
	grantGatingPerk("new-horizons:demonicGating.reserveDiscipline", MasteryLevel::ADVANCED);
	const auto * active = battle()->battleActiveUnit();
	ASSERT_NE(active, nullptr);
	const BattleHex destination = legalGateHex(active);
	ASSERT_TRUE(destination.isAvailable());

	BattleAction action;
	action.actionType = EActionType::DEMONIC_GATING;
	action.side = BattleSide::ATTACKER;
	action.stackNumber = active->unitId();
	action.gatingCreature = creatureByName("core:imp");
	action.aimToHex(destination);
	ASSERT_TRUE(gameHandler->battles->makePlayerBattleAction(BattleID(0), PlayerColor(0), action));
	endRound();

	const auto gated = battle()->battleGetStacksIf([](const CStack * stack)
	{
		return stack->unitSlot() == SlotID::SUMMONED_SLOT_PLACEHOLDER
			&& stack->unitSide() == BattleSide::ATTACKER;
	});
	ASSERT_EQ(gated.size(), 1u);
	auto * gatedStack = const_cast<CStack *>(gated.front());
	gatedStack->addNewBonus(std::make_shared<Bonus>(
		BonusDuration::ONE_BATTLE, BonusType::MORALE, BonusSource::OTHER, -3, BonusSourceID()));
	EXPECT_EQ(gatedStack->moraleVal(), 0);
	const auto floor = gatedStack->getFirstBonus(Selector::type()(BonusType::MINIMUM_MORALE));
	ASSERT_NE(floor, nullptr);
	EXPECT_EQ(floor->turnsRemain, 1);
	EXPECT_TRUE(hasBattleLogFragment("Reserve Discipline prevents negative Morale"));
}

TEST_F(NewHorizonsDemonicGatingTest, InfernalBeaconInactiveLazyBranchesSnapshotBeforeParentAndLiveAdvance)
{
	grantAdvancedGatingArrivalPerk("new-horizons:demonicGating.infernalBeacon");
	ASSERT_FALSE(HasFatalFailure());
	const auto * active = battle()->battleActiveUnit();
	ASSERT_NE(active, nullptr);
	const BattleHex destination = gateHexAtDistance(active, 1, 1);
	ASSERT_TRUE(destination.isAvailable());
	BattleAction action;
	action.actionType = EActionType::DEMONIC_GATING;
	action.side = BattleSide::ATTACKER;
	action.stackNumber = active->unitId();
	action.gatingCreature = creatureByName("core:imp");
	action.aimToHex(destination);
	ASSERT_TRUE(gameHandler->battles->makePlayerBattleAction(BattleID(0), PlayerColor(0), action));
	endRound();
	const auto gated = battle()->battleGetStacksIf([](const CStack * stack)
	{
		return stack->unitSlot() == SlotID::SUMMONED_SLOT_PLACEHOLDER
			&& stack->unitSide() == BattleSide::ATTACKER;
	});
	ASSERT_EQ(gated.size(), 1u);
	ASSERT_TRUE(hasBattleLogFragment("Infernal Beacon grants +2 Initiative"));
	expectInactiveLazyArrivalSnapshot(gated.front(), BonusType::STACKS_INITIATIVE_FLAT, 2);
}

TEST_F(NewHorizonsDemonicGatingTest, ReserveDisciplineInactiveLazyBranchesSnapshotBeforeParentAndLiveAdvance)
{
	grantAdvancedGatingArrivalPerk("new-horizons:demonicGating.reserveDiscipline");
	ASSERT_FALSE(HasFatalFailure());
	const auto * active = battle()->battleActiveUnit();
	ASSERT_NE(active, nullptr);
	const BattleHex destination = legalGateHex(active);
	ASSERT_TRUE(destination.isAvailable());
	BattleAction action;
	action.actionType = EActionType::DEMONIC_GATING;
	action.side = BattleSide::ATTACKER;
	action.stackNumber = active->unitId();
	action.gatingCreature = creatureByName("core:imp");
	action.aimToHex(destination);
	ASSERT_TRUE(gameHandler->battles->makePlayerBattleAction(BattleID(0), PlayerColor(0), action));
	endRound();
	const auto gated = battle()->battleGetStacksIf([](const CStack * stack)
	{
		return stack->unitSlot() == SlotID::SUMMONED_SLOT_PLACEHOLDER
			&& stack->unitSide() == BattleSide::ATTACKER;
	});
	ASSERT_EQ(gated.size(), 1u);
	ASSERT_TRUE(hasBattleLogFragment("Reserve Discipline prevents negative Morale"));
	expectInactiveLazyArrivalSnapshot(gated.front(), BonusType::MINIMUM_MORALE, 0);
}

TEST_F(NewHorizonsDemonicGatingTest, MobileGateMovesWithinHalfSpeedThenCommitsFromNewPosition)
{
	grantGatingPerk("new-horizons:demonicGating.mobileGate", MasteryLevel::ADVANCED);
	const auto * active = battle()->battleActiveUnit();
	ASSERT_NE(active, nullptr);
	ASSERT_EQ(active->getMovementRange(0) % 2, 1u);
	const int movementLimit = static_cast<int>(active->getMovementRange(0) / 2);
	ASSERT_GT(movementLimit, 0);
	const auto [movement, gate] = mobileMoveAndGate(active, 1, movementLimit, true);
	ASSERT_TRUE(movement.isAvailable());
	ASSERT_TRUE(gate.isAvailable());

	BattleAction action;
	action.actionType = EActionType::DEMONIC_GATING;
	action.side = BattleSide::ATTACKER;
	action.stackNumber = active->unitId();
	action.gatingCreature = creatureByName("core:imp");
	action.aimToHex(movement);
	action.aimToHex(gate);
	ASSERT_TRUE(gameHandler->battles->makePlayerBattleAction(BattleID(0), PlayerColor(0), action));

	const auto * moved = battle()->battleGetStackByID(active->unitId(), false);
	ASSERT_NE(moved, nullptr);
	EXPECT_EQ(moved->getPosition(), movement);
	const auto & side = battle()->getSide(BattleSide::ATTACKER);
	EXPECT_TRUE(side.demonicReserve.empty());
	ASSERT_EQ(side.pendingDemonicGates.size(), 1u);
	EXPECT_EQ(side.pendingDemonicGates.front().position, gate);
}

TEST_F(NewHorizonsDemonicGatingTest, MobileGateRejectsMovementBeyondFlooredHalfSpeedAtomically)
{
	grantGatingPerk("new-horizons:demonicGating.mobileGate", MasteryLevel::ADVANCED);
	const auto * active = battle()->battleActiveUnit();
	ASSERT_NE(active, nullptr);
	const auto originalPosition = active->getPosition();
	const int movementLimit = static_cast<int>(active->getMovementRange(0) / 2);
	const auto [movement, gate] = mobileMoveAndGate(active, movementLimit + 1,
		static_cast<int>(active->getMovementRange(0)));
	ASSERT_TRUE(movement.isAvailable());
	ASSERT_TRUE(gate.isAvailable());

	BattleAction action;
	action.actionType = EActionType::DEMONIC_GATING;
	action.side = BattleSide::ATTACKER;
	action.stackNumber = active->unitId();
	action.gatingCreature = creatureByName("core:imp");
	action.aimToHex(movement);
	action.aimToHex(gate);
	EXPECT_FALSE(gameHandler->battles->makePlayerBattleAction(BattleID(0), PlayerColor(0), action));

	const auto * unchanged = battle()->battleGetStackByID(active->unitId(), false);
	ASSERT_NE(unchanged, nullptr);
	EXPECT_EQ(unchanged->getPosition(), originalPosition);
	const auto & side = battle()->getSide(BattleSide::ATTACKER);
	EXPECT_EQ(side.demonicReserve.at(creatureByName("core:imp")), 12);
	EXPECT_TRUE(side.pendingDemonicGates.empty());
}

TEST_F(NewHorizonsDemonicGatingTest, MobileGateUsesExactlyHalfOfEvenMovementRange)
{
	grantGatingPerk("new-horizons:demonicGating.mobileGate", MasteryLevel::ADVANCED);
	const auto * active = battle()->battleActiveUnit();
	ASSERT_NE(active, nullptr);
	if(active->getMovementRange(0) % 2 != 0)
	{
		Bonus movement;
		movement.type = BonusType::STACKS_MOVEMENT_RANGE;
		movement.val = 1;
		movement.duration = BonusDuration::ONE_BATTLE;
		SetStackEffect effect;
		effect.battleID = BattleID(0);
		effect.toAdd.emplace_back(active->unitId(), std::vector<Bonus>{movement});
		gameHandler->sendAndApply(effect);
	}
	ASSERT_EQ(active->getMovementRange(0) % 2, 0u);
	const int movementLimit = static_cast<int>(active->getMovementRange(0) / 2);
	const auto [movement, gate] = mobileMoveAndGate(active, movementLimit, movementLimit);
	ASSERT_TRUE(movement.isAvailable());
	ASSERT_TRUE(gate.isAvailable());

	BattleAction action;
	action.actionType = EActionType::DEMONIC_GATING;
	action.side = BattleSide::ATTACKER;
	action.stackNumber = active->unitId();
	action.gatingCreature = creatureByName("core:imp");
	action.aimToHex(movement);
	action.aimToHex(gate);
	ASSERT_TRUE(gameHandler->battles->makePlayerBattleAction(BattleID(0), PlayerColor(0), action));
	EXPECT_EQ(battle()->battleGetStackByID(active->unitId(), false)->getPosition(), movement);
}

TEST_F(NewHorizonsDemonicGatingTest, MobileGateRejectsGateOnTheMovementHexAtomically)
{
	grantGatingPerk("new-horizons:demonicGating.mobileGate", MasteryLevel::ADVANCED);
	const auto * active = battle()->battleActiveUnit();
	ASSERT_NE(active, nullptr);
	const auto originalPosition = active->getPosition();
	const int movementLimit = static_cast<int>(active->getMovementRange(0) / 2);
	const auto selection = mobileMoveAndGate(active, 1, movementLimit);
	const auto movement = selection.first;
	ASSERT_TRUE(movement.isAvailable());

	BattleAction action;
	action.actionType = EActionType::DEMONIC_GATING;
	action.side = BattleSide::ATTACKER;
	action.stackNumber = active->unitId();
	action.gatingCreature = creatureByName("core:imp");
	action.aimToHex(movement);
	action.aimToHex(movement);
	EXPECT_FALSE(gameHandler->battles->makePlayerBattleAction(BattleID(0), PlayerColor(0), action));

	EXPECT_EQ(battle()->battleGetStackByID(active->unitId(), false)->getPosition(), originalPosition);
	const auto & side = battle()->getSide(BattleSide::ATTACKER);
	EXPECT_EQ(side.demonicReserve.at(creatureByName("core:imp")), 12);
	EXPECT_TRUE(side.pendingDemonicGates.empty());
}

TEST_F(NewHorizonsDemonicGatingTest, MobileGateRejectsDoubleWideTailOverlappingFutureSourceAtomically)
{
	grantGatingPerk("new-horizons:demonicGating.mobileGate", MasteryLevel::ADVANCED);
	const auto * active = battle()->battleActiveUnit();
	ASSERT_NE(active, nullptr);
	const auto originalPosition = active->getPosition();
	const auto hellHound = creatureByName("core:hellHound");
	auto & side = battle()->getSide(BattleSide::ATTACKER);
	side.demonicReserve = {{hellHound, 4}};

	const auto movementAccessibility = battle()->getAccessibility(active);
	const auto gateAccessibility = battle()->getAccessibility();
	const int movementLimit = static_cast<int>(active->getMovementRange(0) / 2);
	BattleHex movement;
	BattleHex gate;
	for(int index = 0; index < GameConstants::BFIELD_SIZE && !gate.isAvailable(); ++index)
	{
		const BattleHex candidate(index);
		const BattleHex candidateGate(candidate.toInt() + 1);
		if(!candidate.isAvailable() || !candidateGate.isAvailable()
			|| BattleHex::getDistance(candidate, candidateGate) != 1
			|| !movementAccessibility.accessible(candidate, active)
			|| !gateAccessibility.accessible(candidateGate, true, BattleSide::ATTACKER))
			continue;
		const auto [path, distance] = battle()->getPath(originalPosition, candidate, active);
		if(!path.empty() && distance > 0 && distance <= movementLimit)
		{
			movement = candidate;
			gate = candidateGate;
		}
	}
	ASSERT_TRUE(movement.isAvailable());
	ASSERT_TRUE(gate.isAvailable());
	ASSERT_EQ(battle::Unit::occupiedHex(gate, true, BattleSide::ATTACKER), movement);

	BattleAction action;
	action.actionType = EActionType::DEMONIC_GATING;
	action.side = BattleSide::ATTACKER;
	action.stackNumber = active->unitId();
	action.gatingCreature = hellHound;
	action.aimToHex(movement);
	action.aimToHex(gate);
	EXPECT_FALSE(gameHandler->battles->makePlayerBattleAction(BattleID(0), PlayerColor(0), action));

	EXPECT_EQ(battle()->battleGetStackByID(active->unitId(), false)->getPosition(), originalPosition);
	EXPECT_EQ(side.demonicReserve.at(hellHound), 4);
	EXPECT_TRUE(side.pendingDemonicGates.empty());
}

TEST_F(NewHorizonsDemonicGatingTest, ChainGateTokenIsCappedPerSide)
{
	grantChainGate();
	EXPECT_FALSE(battle()->getSide(BattleSide::ATTACKER).chainGateArmed);
	battle()->armChainGate(BattleSide::ATTACKER);
	battle()->armChainGate(BattleSide::ATTACKER);
	EXPECT_TRUE(battle()->getSide(BattleSide::ATTACKER).chainGateArmed);
	EXPECT_TRUE(battle()->consumeChainGate(BattleSide::ATTACKER));
	EXPECT_FALSE(battle()->consumeChainGate(BattleSide::ATTACKER));
}

TEST_F(NewHorizonsDemonicGatingTest, InvalidChainGateKeepsArmedToken)
{
	grantChainGate();
	battle()->armChainGate(BattleSide::ATTACKER);
	const auto * active = battle()->battleActiveUnit();
	ASSERT_NE(active, nullptr);
	const BattleHex destination = gateHexAtDistance(active, 4, 5);
	ASSERT_TRUE(destination.isAvailable());

	BattleAction action;
	action.actionType = EActionType::DEMONIC_GATING;
	action.side = BattleSide::ATTACKER;
	action.stackNumber = active->unitId();
	action.gatingCreature = creatureByName("core:imp");
	action.aimToHex(destination);
	EXPECT_FALSE(gameHandler->battles->makePlayerBattleAction(BattleID(0), PlayerColor(0), action));
	EXPECT_TRUE(battle()->getSide(BattleSide::ATTACKER).chainGateArmed);
}

TEST_F(NewHorizonsDemonicGatingTest, AcceptedChainGateConsumesTokenAndArrivesAtCurrentRoundBoundary)
{
	grantChainGate();
	const auto * active = battle()->battleActiveUnit();
	ASSERT_NE(active, nullptr);
	const auto destination = legalGateHex(active);
	ASSERT_TRUE(destination.isAvailable());
	const int32_t openingRound = battle()->getRound();
	battle()->armChainGate(BattleSide::ATTACKER);

	BattleAction action;
	action.actionType = EActionType::DEMONIC_GATING;
	action.side = BattleSide::ATTACKER;
	action.stackNumber = active->unitId();
	action.gatingCreature = creatureByName("core:imp");
	action.aimToHex(destination);
	ASSERT_TRUE(gameHandler->battles->makePlayerBattleAction(BattleID(0), PlayerColor(0), action));

	const auto & side = battle()->getSide(BattleSide::ATTACKER);
	ASSERT_FALSE(side.chainGateArmed);
	ASSERT_EQ(side.pendingDemonicGates.size(), 1u);
	EXPECT_EQ(side.pendingDemonicGates.front().arrivalRound, openingRound);
	EXPECT_TRUE(side.pendingDemonicGates.front().chainGateAccelerated);
	server.unitAdditionRounds.clear();
	endRound();
	ASSERT_EQ(server.unitAdditionRounds.size(), 1u);
	EXPECT_EQ(server.unitAdditionRounds.front(), openingRound);
	EXPECT_TRUE(battle()->getSide(BattleSide::ATTACKER).pendingDemonicGates.empty());
	EXPECT_TRUE(hasBattleLogFragment("Chain Gate brings forth 12"));
}

TEST_F(NewHorizonsDemonicGatingTest, SwiftChainGateConsumesTokenWithoutEarlierTiming)
{
	grantChainGate(true);
	const auto * active = battle()->battleActiveUnit();
	ASSERT_NE(active, nullptr);
	const auto destination = legalGateHex(active);
	ASSERT_TRUE(destination.isAvailable());
	const int32_t openingRound = battle()->getRound();
	battle()->armChainGate(BattleSide::ATTACKER);

	BattleAction action;
	action.actionType = EActionType::DEMONIC_GATING;
	action.side = BattleSide::ATTACKER;
	action.stackNumber = active->unitId();
	action.gatingCreature = creatureByName("core:imp");
	action.aimToHex(destination);
	ASSERT_TRUE(gameHandler->battles->makePlayerBattleAction(BattleID(0), PlayerColor(0), action));

	const auto & side = battle()->getSide(BattleSide::ATTACKER);
	ASSERT_FALSE(side.chainGateArmed);
	ASSERT_EQ(side.pendingDemonicGates.size(), 1u);
	EXPECT_EQ(side.pendingDemonicGates.front().arrivalRound, openingRound + 1);
	EXPECT_FALSE(side.pendingDemonicGates.front().chainGateAccelerated);
	server.unitAdditionRounds.clear();
	endRound();
	ASSERT_EQ(server.unitAdditionRounds.size(), 1u);
	EXPECT_EQ(server.unitAdditionRounds.front(), openingRound);
}

TEST_F(NewHorizonsDemonicGatingTest, GatedEnemyKillArmsChainGateThroughBattleAttack)
{
	grantChainGate();
	const auto * source = battle()->battleActiveUnit();
	ASSERT_NE(source, nullptr);
	const auto [destination, enemyHex] = adjacentGateAndEnemyHexes(source);
	ASSERT_TRUE(destination.isAvailable());
	ASSERT_TRUE(enemyHex.isAvailable());
	const auto * enemy = addStack(BattleSide::DEFENDER, creatureByName("core:peasant"), enemyHex, 1);
	ASSERT_NE(enemy, nullptr);
	blockRetaliation(const_cast<CStack *>(enemy));

	BattleAction gate;
	gate.actionType = EActionType::DEMONIC_GATING;
	gate.side = BattleSide::ATTACKER;
	gate.stackNumber = source->unitId();
	gate.gatingCreature = creatureByName("core:imp");
	gate.aimToHex(destination);
	ASSERT_TRUE(gameHandler->battles->makePlayerBattleAction(BattleID(0), PlayerColor(0), gate));
	endRound();

	const auto & gatedState = battle()->getSide(BattleSide::ATTACKER).gatedDemonicStacks;
	ASSERT_EQ(gatedState.size(), 1u);
	const auto * gated = battle()->battleGetStackByID(gatedState.front().unitId, false);
	ASSERT_NE(gated, nullptr);
	forceMaximumDamage(const_cast<CStack *>(gated));
	server.attacks.clear();
	ASSERT_TRUE(attack(gated, enemyHex));
	EXPECT_TRUE(battle()->getSide(BattleSide::ATTACKER).chainGateArmed);
	ASSERT_FALSE(server.attacks.empty());
	EXPECT_TRUE(std::ranges::any_of(server.attacks, [](const auto & attack)
	{
		return attack.chainGateTriggered;
	}));
}

TEST_F(NewHorizonsDemonicGatingTest, NonGatedEnemyKillDoesNotArmChainGate)
{
	grantChainGate();
	const auto * active = battle()->battleActiveUnit();
	ASSERT_NE(active, nullptr);
	const auto * attacker = battle()->battleGetStackByID(active->unitId(), false);
	ASSERT_NE(attacker, nullptr);
	const BattleHex enemyHex = adjacentEnemyHex(active);
	ASSERT_TRUE(enemyHex.isAvailable());
	const auto * enemy = addStack(BattleSide::DEFENDER, creatureByName("core:peasant"), enemyHex, 1);
	ASSERT_NE(enemy, nullptr);
	blockRetaliation(const_cast<CStack *>(enemy));
	forceMaximumDamage(const_cast<CStack *>(attacker));
	server.attacks.clear();

	ASSERT_TRUE(attack(attacker, enemyHex));
	EXPECT_FALSE(battle()->getSide(BattleSide::ATTACKER).chainGateArmed);
	EXPECT_FALSE(std::ranges::any_of(server.attacks, [](const auto & attack)
	{
		return attack.chainGateTriggered;
	}));
}

TEST_F(NewHorizonsDemonicGatingTest, FireShieldLethalKillByGatedUnitArmsChainGate)
{
	grantChainGate();
	const auto * source = battle()->battleActiveUnit();
	ASSERT_NE(source, nullptr);
	const auto [destination, enemyHex] = adjacentGateAndEnemyHexes(source);
	ASSERT_TRUE(destination.isAvailable());
	ASSERT_TRUE(enemyHex.isAvailable());

	BattleAction gate;
	gate.actionType = EActionType::DEMONIC_GATING;
	gate.side = BattleSide::ATTACKER;
	gate.stackNumber = source->unitId();
	gate.gatingCreature = creatureByName("core:imp");
	gate.aimToHex(destination);
	ASSERT_TRUE(gameHandler->battles->makePlayerBattleAction(BattleID(0), PlayerColor(0), gate));
	endRound();

	const auto & gatedState = battle()->getSide(BattleSide::ATTACKER).gatedDemonicStacks;
	ASSERT_EQ(gatedState.size(), 1u);
	auto * gated = const_cast<CStack *>(battle()->battleGetStackByID(gatedState.front().unitId, false));
	ASSERT_NE(gated, nullptr);
	const auto reflectedEnemyHex = adjacentEnemyHex(gated);
	ASSERT_TRUE(reflectedEnemyHex.isAvailable());
	auto * enemy = addStack(BattleSide::DEFENDER, creatureByName("core:imp"), reflectedEnemyHex, 1);
	ASSERT_NE(enemy, nullptr);
	blockRetaliation(enemy);
	forceMaximumDamage(enemy);
	// The very high test-only value makes a one-imp reflected hit lethal while exercising the
	// actual combat event script and its source Unit argument.
	attachCombatScript(gated, "fireShield", 1000);
	server.injuries.clear();

	ASSERT_TRUE(attack(enemy, gated->getPosition()));
	EXPECT_TRUE(battle()->getSide(BattleSide::ATTACKER).chainGateArmed);
	EXPECT_TRUE(std::ranges::any_of(server.injuries, [gatedState](const auto & injury)
	{
		return std::ranges::any_of(injury.stacks, [gatedState](const auto & hit)
		{
			return hit.attackerID == gatedState.front().unitId && hit.killed()
				&& !hit.cloneKilled() && !hit.willRebirth();
		});
	}));
}

TEST_F(NewHorizonsDemonicGatingTest, HeroSpellDamageRemainsUnattributed)
{
	grantChainGate();
	const auto * source = battle()->battleActiveUnit();
	ASSERT_NE(source, nullptr);
	const auto destination = legalGateHex(source);
	ASSERT_TRUE(destination.isAvailable());

	BattleAction gate;
	gate.actionType = EActionType::DEMONIC_GATING;
	gate.side = BattleSide::ATTACKER;
	gate.stackNumber = source->unitId();
	gate.gatingCreature = creatureByName("core:imp");
	gate.aimToHex(destination);
	ASSERT_TRUE(gameHandler->battles->makePlayerBattleAction(BattleID(0), PlayerColor(0), gate));
	endRound();

	const auto & gatedState = battle()->getSide(BattleSide::ATTACKER).gatedDemonicStacks;
	ASSERT_EQ(gatedState.size(), 1u);
	auto * enemy = addStack(BattleSide::DEFENDER, creatureByName("core:imp"), BattleHex(rightHex), 1);
	ASSERT_NE(enemy, nullptr);
	giveArtifact(attackerSideHero, ArtifactID::SPELLBOOK, ArtifactPosition::SPELLBOOK);
	attackerSideHero->addSpellToSpellbook(SpellID::MAGIC_ARROW);
	setTestSpellPointTotal(attackerSideHero, 9999);
	server.injuries.clear();

	ASSERT_TRUE(castOn(attackerSideHero, SpellID::MAGIC_ARROW, enemy));
	EXPECT_FALSE(battle()->getSide(BattleSide::ATTACKER).chainGateArmed);
	EXPECT_TRUE(std::ranges::any_of(server.injuries, [enemy](const auto & injury)
	{
		return std::ranges::any_of(injury.stacks, [enemy](const auto & hit)
		{
			return hit.stackAttacked == enemy->unitId() && hit.killed() && hit.attackerID == uint32_t(-1);
		});
	}));
}

TEST_F(NewHorizonsDemonicGatingTest, GatedCreatureSpellLethalKillArmsChainGate)
{
	grantChainGate();
	const auto * source = battle()->battleActiveUnit();
	ASSERT_NE(source, nullptr);
	const auto destination = legalGateHex(source);
	ASSERT_TRUE(destination.isAvailable());

	BattleAction gate;
	gate.actionType = EActionType::DEMONIC_GATING;
	gate.side = BattleSide::ATTACKER;
	gate.stackNumber = source->unitId();
	gate.gatingCreature = creatureByName("core:imp");
	gate.aimToHex(destination);
	ASSERT_TRUE(gameHandler->battles->makePlayerBattleAction(BattleID(0), PlayerColor(0), gate));
	endRound();

	const auto & gatedState = battle()->getSide(BattleSide::ATTACKER).gatedDemonicStacks;
	ASSERT_EQ(gatedState.size(), 1u);
	auto * gated = const_cast<CStack *>(battle()->battleGetStackByID(gatedState.front().unitId, false));
	ASSERT_NE(gated, nullptr);
	const auto enemyHex = adjacentEnemyHex(gated);
	ASSERT_TRUE(enemyHex.isAvailable());
	auto * enemy = addStack(BattleSide::DEFENDER, creatureByName("core:imp"), enemyHex, 1);
	ASSERT_NE(enemy, nullptr);

	// Give the gated stack one deterministic creature spell with enough power to kill the test
	// target. The cast still follows the normal BattleSpellMechanics -> Lua damage script path.
	gated->addNewBonus(std::make_shared<Bonus>(BonusDuration::PERMANENT,
		BonusType::SPELLCASTER, BonusSource::OTHER, 3, BonusSourceID(), BonusSubtypeID(SpellID(SpellID::MAGIC_ARROW))));
	gated->addNewBonus(std::make_shared<Bonus>(BonusDuration::PERMANENT,
		BonusType::CASTS, BonusSource::OTHER, 1, BonusSourceID()));
	gated->addNewBonus(std::make_shared<Bonus>(BonusDuration::PERMANENT,
		BonusType::CREATURE_SPELL_POWER, BonusSource::OTHER, 1000, BonusSourceID()));

	const auto * spell = SpellID(SpellID::MAGIC_ARROW).toSpell();
	spells::BattleCast cast(battle(), gated, spells::Mode::CREATURE_ACTIVE, spell);
	spells::Target target{spells::Destination(enemy)};
	const auto mechanics = spell->battleMechanics(&cast);
	ASSERT_TRUE(mechanics->canBeCastAt(target));
	server.injuries.clear();
	cast.cast(gameHandler->spellEnv.get(), target);

	EXPECT_TRUE(battle()->getSide(BattleSide::ATTACKER).chainGateArmed);
	EXPECT_TRUE(std::ranges::any_of(server.injuries, [enemy, gatedState](const auto & injury)
	{
		return std::ranges::any_of(injury.stacks, [enemy, gatedState](const auto & hit)
		{
			return hit.stackAttacked == enemy->unitId() && hit.attackerID == gatedState.front().unitId
				&& hit.killed() && !hit.cloneKilled() && !hit.willRebirth();
		});
	}));
}

TEST_F(NewHorizonsDemonicGatingTest, HypnotizedGatedUnitCannotRewardOriginalSideForFriendlyKill)
{
	grantChainGate();
	const auto * source = battle()->battleActiveUnit();
	ASSERT_NE(source, nullptr);
	const auto destination = legalGateHex(source);
	ASSERT_TRUE(destination.isAvailable());

	BattleAction gate;
	gate.actionType = EActionType::DEMONIC_GATING;
	gate.side = BattleSide::ATTACKER;
	gate.stackNumber = source->unitId();
	gate.gatingCreature = creatureByName("core:imp");
	gate.aimToHex(destination);
	ASSERT_TRUE(gameHandler->battles->makePlayerBattleAction(BattleID(0), PlayerColor(0), gate));
	endRound();

	const auto & gatedState = battle()->getSide(BattleSide::ATTACKER).gatedDemonicStacks;
	ASSERT_EQ(gatedState.size(), 1u);
	auto * gated = battle()->getStack(static_cast<int>(gatedState.front().unitId), false);
	ASSERT_NE(gated, nullptr);

	BattleHex friendlyHex;
	const auto accessibility = battle()->getAccessibility();
	for(int index = 0; index < GameConstants::BFIELD_SIZE; ++index)
	{
		const BattleHex candidate(index);
		if(candidate.isAvailable() && BattleHex::getDistance(gated->getPosition(), candidate) == 1
			&& accessibility.accessible(candidate, false, BattleSide::ATTACKER)
			&& !battle()->battleGetUnitByPos(candidate, true))
		{
			friendlyHex = candidate;
			break;
		}
	}
	ASSERT_TRUE(friendlyHex.isAvailable());
	auto * friendly = addStack(BattleSide::ATTACKER, creatureByName("core:peasant"), friendlyHex, 1);
	ASSERT_NE(friendly, nullptr);
	blockRetaliation(friendly);
	forceMaximumDamage(gated);
	gated->addNewBonus(std::make_shared<Bonus>(BonusDuration::ONE_BATTLE,
		BonusType::HYPNOTIZED, BonusSource::OTHER, 1, BonusSourceID()));
	ASSERT_TRUE(gated->isHypnotized());

	battle()->activeStack = gated->unitId();
	server.attacks.clear();
	const auto action = BattleAction::makeMeleeAttack(gated, friendly->getPosition(), gated->getPosition());
	ASSERT_TRUE(gameHandler->battles->makePlayerBattleAction(BattleID(0), PlayerColor(1), action));
	EXPECT_FALSE(battle()->getSide(BattleSide::ATTACKER).chainGateArmed);
	EXPECT_FALSE(std::ranges::any_of(server.attacks, [](const auto & attack)
	{
		return attack.chainGateTriggered;
	}));
}

TEST_F(NewHorizonsDemonicGatingTest, RejectedChainGateMarkerLeavesBattleStateUntouched)
{
	const auto * active = battle()->battleActiveUnit();
	ASSERT_NE(active, nullptr);
	BattleAttack attack;
	attack.battleID = BattleID(0);
	attack.attackerChanges.battleID = attack.battleID;
	attack.stackAttacking = active->unitId();
	attack.chainGateTriggered = true;
	attack.fortuneSide = BattleSide::ATTACKER;
	attack.fortuneState = SylvanLuckState{};
	attack.fortuneState->serendipity = true;

	EXPECT_THROW(gameState()->apply(attack), std::runtime_error);
	EXPECT_FALSE(battle()->getSide(BattleSide::ATTACKER).chainGateArmed);
	EXPECT_FALSE(battle()->getSide(BattleSide::ATTACKER).sylvanLuck.serendipity);
}

TEST_F(NewHorizonsDemonicGatingTest, CloneOrRebirthMarkedKillsDoNotArmChainGate)
{
	grantChainGate();
	const auto * source = battle()->battleActiveUnit();
	ASSERT_NE(source, nullptr);
	const auto destination = legalGateHex(source);
	ASSERT_TRUE(destination.isAvailable());

	BattleAction gate;
	gate.actionType = EActionType::DEMONIC_GATING;
	gate.side = BattleSide::ATTACKER;
	gate.stackNumber = source->unitId();
	gate.gatingCreature = creatureByName("core:imp");
	gate.aimToHex(destination);
	ASSERT_TRUE(gameHandler->battles->makePlayerBattleAction(BattleID(0), PlayerColor(0), gate));
	endRound();

	const auto & gated = battle()->getSide(BattleSide::ATTACKER).gatedDemonicStacks;
	ASSERT_EQ(gated.size(), 1u);
	const auto * gatedStack = battle()->battleGetStackByID(gated.front().unitId, false);
	ASSERT_NE(gatedStack, nullptr);
	const auto enemyHex = adjacentEnemyHex(gatedStack);
	ASSERT_TRUE(enemyHex.isAvailable());
	auto * enemy = addStack(BattleSide::DEFENDER, creatureByName("core:peasant"), enemyHex, 1);
	ASSERT_NE(enemy, nullptr);

	StacksInjured injury;
	injury.battleID = BattleID(0);
	for(const auto flags : {BattleStackAttacked::KILLED | BattleStackAttacked::CLONE_KILLED,
		BattleStackAttacked::KILLED | BattleStackAttacked::REBIRTH})
	{
		BattleStackAttacked hit;
		hit.attackerID = gated.front().unitId;
		hit.stackAttacked = enemy->unitId();
		hit.flags = flags;
		hit.newState.id = enemy->unitId();
		hit.newState.operation = UnitChanges::EOperation::UPDATE;
		hit.newState.data = enemy->acquireState()->save();
		injury.stacks.push_back(std::move(hit));
	}
	EXPECT_NO_THROW(gameState()->apply(injury));
	EXPECT_FALSE(battle()->getSide(BattleSide::ATTACKER).chainGateArmed);
}

TEST(NewHorizonsDemonicGatingRules, EndlessLegionRestoresHalfOfGatedCasualtiesRoundedDown)
{
	SideInBattle::GatedDemonicStack gated;
	gated.initialCount = 12;
	EXPECT_EQ(gated.endlessLegionRestoration(12), 0);
	EXPECT_EQ(gated.endlessLegionRestoration(5), 3);
	EXPECT_EQ(gated.endlessLegionRestoration(0), 6);
	EXPECT_EQ(gated.endlessLegionRestoration(20), 0);
}

TEST(NewHorizonsDemonicGatingWire, ChainGateStateAndAttackMarkerRoundTripOnlyOnNewProtocol)
{
	SideInBattle outgoing(nullptr);
	outgoing.chainGateArmed = true;
	outgoing.masterGateUsed = true;
	SideInBattle::PendingDemonicGate accelerated;
	accelerated.chainGateAccelerated = true;
	outgoing.pendingDemonicGates.push_back(accelerated);
	CMemorySerializer current;
	current.oser.version = ESerializationVersion::CURRENT;
	current.iser.version = ESerializationVersion::CURRENT;
	ASSERT_NO_THROW(current.oser & outgoing);
	SideInBattle restored(nullptr);
	ASSERT_NO_THROW(current.iser & restored);
	EXPECT_TRUE(restored.chainGateArmed);
	EXPECT_TRUE(restored.masterGateUsed);
	ASSERT_EQ(restored.pendingDemonicGates.size(), 1u);
	EXPECT_TRUE(restored.pendingDemonicGates.front().chainGateAccelerated);

	CMemorySerializer oldSide;
	oldSide.oser.version = ESerializationVersion::NEW_HORIZONS_DEMONIC_RESERVE;
	EXPECT_THROW(oldSide.oser & outgoing, std::runtime_error);
	EXPECT_TRUE(oldSide.extractBuffer().empty());

	SideInBattle acceleratedOnly(nullptr);
	acceleratedOnly.pendingDemonicGates.push_back(accelerated);
	CMemorySerializer oldAccelerated;
	oldAccelerated.oser.version = ESerializationVersion::NEW_HORIZONS_DEMONIC_RESERVE;
	EXPECT_THROW(oldAccelerated.oser & acceleratedOnly, std::runtime_error);
	EXPECT_TRUE(oldAccelerated.extractBuffer().empty());

	SideInBattle legacySide(nullptr);
	CMemorySerializer previousVersionSide;
	previousVersionSide.oser.version = ESerializationVersion::NEW_HORIZONS_MAGE_GUILD_SLOTS;
	previousVersionSide.iser.version = ESerializationVersion::NEW_HORIZONS_MAGE_GUILD_SLOTS;
	ASSERT_NO_THROW(previousVersionSide.oser & legacySide);
	SideInBattle restoredPreviousSide(nullptr);
	ASSERT_NO_THROW(previousVersionSide.iser & restoredPreviousSide);
	EXPECT_FALSE(restoredPreviousSide.masterGateUsed);

	SideInBattle usedMasterGateOnly(nullptr);
	usedMasterGateOnly.masterGateUsed = true;
	CMemorySerializer oldMasterGateSide;
	oldMasterGateSide.oser.version = ESerializationVersion::NEW_HORIZONS_MAGE_GUILD_SLOTS;
	EXPECT_THROW(oldMasterGateSide.oser & usedMasterGateOnly, std::runtime_error);
	EXPECT_TRUE(oldMasterGateSide.extractBuffer().empty());

	BattleAttack attack;
	attack.battleID = BattleID(7);
	attack.attackerChanges.battleID = attack.battleID;
	attack.stackAttacking = 17;
	attack.chainGateTriggered = true;
	CMemorySerializer attackWire;
	attackWire.oser.version = ESerializationVersion::CURRENT;
	attackWire.iser.version = ESerializationVersion::CURRENT;
	ASSERT_NO_THROW(attackWire.oser & attack);
	BattleAttack restoredAttack;
	ASSERT_NO_THROW(attackWire.iser & restoredAttack);
	EXPECT_TRUE(restoredAttack.chainGateTriggered);

	CMemorySerializer oldAttack;
	oldAttack.oser.version = ESerializationVersion::NEW_HORIZONS_DEMONIC_RESERVE;
	EXPECT_THROW(oldAttack.oser & attack, std::runtime_error);
	EXPECT_TRUE(oldAttack.extractBuffer().empty());

	BattleDemonicGatingStateChanged snapshot;
	snapshot.battleID = BattleID(7);
	snapshot.side = BattleSide::ATTACKER;
	snapshot.chainGateArmed = true;
	snapshot.masterGateUsed = true;
	snapshot.masterGateContinuationUnitId = 17;
	snapshot.pending.push_back(accelerated);
	CMemorySerializer snapshotWire;
	snapshotWire.oser.version = ESerializationVersion::CURRENT;
	snapshotWire.iser.version = ESerializationVersion::CURRENT;
	ASSERT_NO_THROW(snapshotWire.oser & snapshot);
	BattleDemonicGatingStateChanged restoredSnapshot;
	ASSERT_NO_THROW(snapshotWire.iser & restoredSnapshot);
	EXPECT_TRUE(restoredSnapshot.chainGateArmed);
	EXPECT_TRUE(restoredSnapshot.masterGateUsed);
	ASSERT_TRUE(restoredSnapshot.masterGateContinuationUnitId.has_value());
	EXPECT_EQ(*restoredSnapshot.masterGateContinuationUnitId, 17u);
	ASSERT_EQ(restoredSnapshot.pending.size(), 1u);
	EXPECT_TRUE(restoredSnapshot.pending.front().chainGateAccelerated);

	BattleDemonicGatingStateChanged oldSnapshot = snapshot;
	CMemorySerializer oldSnapshotWire;
	oldSnapshotWire.oser.version = ESerializationVersion::NEW_HORIZONS_DEMONIC_RESERVE;
	EXPECT_THROW(oldSnapshotWire.oser & oldSnapshot, std::runtime_error);
	EXPECT_TRUE(oldSnapshotWire.extractBuffer().empty());

	BattleDemonicGatingStateChanged legacySnapshot;
	legacySnapshot.battleID = BattleID(7);
	legacySnapshot.side = BattleSide::ATTACKER;
	CMemorySerializer oldProtocolSnapshot;
	oldProtocolSnapshot.oser.version = ESerializationVersion::NEW_HORIZONS_MAGE_GUILD_SLOTS;
	oldProtocolSnapshot.iser.version = ESerializationVersion::NEW_HORIZONS_MAGE_GUILD_SLOTS;
	ASSERT_NO_THROW(oldProtocolSnapshot.oser & legacySnapshot);
	BattleDemonicGatingStateChanged restoredLegacySnapshot;
	ASSERT_NO_THROW(oldProtocolSnapshot.iser & restoredLegacySnapshot);
	EXPECT_FALSE(restoredLegacySnapshot.masterGateUsed);
	EXPECT_FALSE(restoredLegacySnapshot.masterGateContinuationUnitId.has_value());

	BattleDemonicGatingStateChanged usedMasterGateSnapshot;
	usedMasterGateSnapshot.battleID = BattleID(7);
	usedMasterGateSnapshot.side = BattleSide::ATTACKER;
	usedMasterGateSnapshot.masterGateUsed = true;
	CMemorySerializer oldMasterGateSnapshot;
	oldMasterGateSnapshot.oser.version = ESerializationVersion::NEW_HORIZONS_MAGE_GUILD_SLOTS;
	EXPECT_THROW(oldMasterGateSnapshot.oser & usedMasterGateSnapshot, std::runtime_error);
	EXPECT_TRUE(oldMasterGateSnapshot.extractBuffer().empty());
}

namespace
{
class EndlessLegionResultServer : public RecordingGameServer
{
public:
	std::vector<SetNewHorizonsDemonicReserve> reserveReceipts;
	std::optional<uint32_t> watchedUnit;
	ObjectInstanceID watchedOwner = ObjectInstanceID::NONE;
	int64_t healthAtReservePublication = -1;
	int32_t countAtReservePublication = -1;
	int32_t temporaryCountAtReservePublication = -1;
	void applyPack(CPackForClient & pack) override
	{
		if(const auto * receipt = dynamic_cast<const SetNewHorizonsDemonicReserve *>(&pack))
		{
			reserveReceipts.push_back(*receipt);
			if(watchedUnit && receipt->heroId == watchedOwner)
				if(const auto * activeBattle = gameState->getBattle(BattleID(0)))
					if(const auto * unit = activeBattle->battleGetStackByID(*watchedUnit, false))
					{
						healthAtReservePublication = unit->getAvailableHealth();
						countAtReservePublication = unit->getCount();
						temporaryCountAtReservePublication = unit->getHealth().getResurrected();
					}
		}
		RecordingGameServer::applyPack(pack);
	}
};

class NewHorizonsEndlessLegionResultTest : public NewHorizonsDemonicGatingTest
{
protected:
	EndlessLegionResultServer resultServer;
	CreatureID reserveCreature;
	ObjectInstanceID ownerId;
	CStack * gated = nullptr;

	void SetUp() override
	{
		// Parameterized preparation below must precede the battle's reserve snapshot.
		BattleTestFixture::SetUp();
		ASSERT_TRUE(vstd::contains(LIBRARY->modh->getActiveMods(), GameConstants::NEW_HORIZONS_MOD_SCOPE))
			<< "Principal result witness requires the active New Horizons module";
	}

	void prepareResult(const std::string & creature, bool gate = true)
	{
		startGame();
		resultServer.gameState = gameState();
		gameHandler = std::make_shared<CGameHandler>(resultServer, gameState());
		gameHandler->randomizer->setSeed(seed);
		ownerId = attackerSideHero->id;
		reserveCreature = creatureByName(creature);
		const auto imp = creatureByName("core:imp");
		ASSERT_TRUE(gameHandler->changeStackType(StackLocation(ownerId, SlotID(0)), imp.toCreature()));
		ASSERT_TRUE(gameHandler->changeStackCount(StackLocation(ownerId, SlotID(0)), 12,
			ChangeValueMode::ABSOLUTE));
		const SecondarySkill skill(SecondarySkill::decode("new-horizons:demonicGating"));
		attackerSideHero->setSecSkillLevel(skill, MasteryLevel::BASIC, ChangeValueMode::ABSOLUTE);
		attackerSideHero->applyPerkSelection({"new-horizons:demonicGating", "new-horizons:demonicGating.wideGate"});
		attackerSideHero->setSecSkillLevel(skill, MasteryLevel::ADVANCED, ChangeValueMode::ABSOLUTE);
		attackerSideHero->applyPerkSelection({"new-horizons:demonicGating", "new-horizons:demonicGating.mobileGate"});
		attackerSideHero->setSecSkillLevel(skill, MasteryLevel::EXPERT, ChangeValueMode::ABSOLUTE);
		attackerSideHero->applyPerkSelection({"new-horizons:demonicGating", "new-horizons:demonicGating.endlessLegion"});
		ASSERT_TRUE(attackerSideHero->hasActivePerk("new-horizons:demonicGating",
			"new-horizons:demonicGating.endlessLegion"));
		attackerSideHero->setDemonicReserve({{reserveCreature, 12}});
		startBattle();
		beginCombat();
		ASSERT_EQ(battle()->getSide(BattleSide::ATTACKER).demonicReserve.at(reserveCreature), 12);
		if(!gate)
			return;

		for(int actions = 0; actions < 16 && battle()->battleActiveUnit()
			&& battle()->battleActiveUnit()->unitSide() != BattleSide::ATTACKER; ++actions)
		{
			const auto * active = battle()->battleActiveUnit();
			ASSERT_TRUE(gameHandler->battles->makePlayerBattleAction(BattleID(0),
				battle()->battleGetActionController(active), BattleAction::makeDefend(active)));
		}
		const auto * source = battle()->battleActiveUnit();
		ASSERT_NE(source, nullptr);
		ASSERT_EQ(source->unitSide(), BattleSide::ATTACKER);
		BattleHex destination;
		const auto accessibility = battle()->getAccessibility();
		for(int index = 0; index < GameConstants::BFIELD_SIZE; ++index)
		{
			const BattleHex candidate(index);
			if(candidate.isAvailable() && BattleHex::getDistance(source->getPosition(), candidate) <= 3
				&& accessibility.accessible(candidate, reserveCreature.toCreature()->isDoubleWide(),
					BattleSide::ATTACKER))
			{
				destination = candidate;
				break;
			}
		}
		ASSERT_TRUE(destination.isAvailable());
		BattleAction action;
		action.actionType = EActionType::DEMONIC_GATING;
		action.side = BattleSide::ATTACKER;
		action.stackNumber = source->unitId();
		action.gatingCreature = reserveCreature;
		action.aimToHex(destination);
		ASSERT_TRUE(gameHandler->battles->makePlayerBattleAction(BattleID(0), PlayerColor(0), action));
		endRound();
		const auto & receipts = battle()->getSide(BattleSide::ATTACKER).gatedDemonicStacks;
		ASSERT_EQ(receipts.size(), 1u);
		ASSERT_EQ(receipts.front().initialCount, 12);
		ASSERT_EQ(receipts.front().creature, reserveCreature);
		gated = battle()->getStack(receipts.front().unitId, false);
		ASSERT_NE(gated, nullptr);
		ASSERT_EQ(gated->getCount(), 12);
	}

	void loseSeven(CStack * unit)
	{
		ASSERT_NE(unit, nullptr);
		ASSERT_EQ(unit->getCount(), 12);
		auto state = unit->acquireState();
		int64_t damage = 7 * static_cast<int64_t>(unit->getMaxHealth());
		const auto before = unit->getAvailableHealth();
		state->damage(damage);
		UnitChanges change(unit->unitId(), UnitChanges::EOperation::UPDATE);
		change.data = state->save();
		change.healthDelta = -damage;
		BattleUnitsChanged changes;
		changes.battleID = BattleID(0);
		changes.changedStacks.push_back(std::move(change));
		gameHandler->sendAndApply(changes);
		ASSERT_EQ(unit->getCount(), 5);
		ASSERT_EQ(before - unit->getAvailableHealth(), damage);
	}

	void acceptResult(const std::shared_ptr<CBattleQuery> & query, BattleSide winner)
	{
		ASSERT_TRUE(query->result);
		ASSERT_EQ(query->result->winner, winner);
		for(const auto player : {PlayerColor(0), PlayerColor(1)})
		{
			const auto dialog = gameHandler->queries->topQuery(player);
			if(dialog && dialog->getType() == QueryType::BattleDialog)
				ASSERT_TRUE(gameHandler->queryReply(dialog->queryID, 0, player));
		}
	}

	void finishWinner(BattleSide winner)
	{
		const auto query = std::make_shared<CBattleQuery>(gameHandler.get(), battle());
		gameHandler->queries->addQuery(query);
		// Public deterministic result entry, not a claim of normal combat-victory AI.
		gameHandler->battles->cheatBattleVictory(battle()->sideToPlayer(winner));
		ASSERT_NO_FATAL_FAILURE(acceptResult(query, winner));
	}

	SetNewHorizonsDemonicReserve receipt() const
	{
		const auto found = std::ranges::find(resultServer.reserveReceipts, ownerId,
			&SetNewHorizonsDemonicReserve::heroId);
		EXPECT_NE(found, resultServer.reserveReceipts.end());
		return found == resultServer.reserveReceipts.end() ? SetNewHorizonsDemonicReserve{} : *found;
	}

	void expectReserve(TQuantity expected) const
	{
		const auto published = receipt();
		ASSERT_EQ(published.heroId, ownerId);
		const auto found = published.reserve.find(reserveCreature);
		EXPECT_EQ(found == published.reserve.end() ? 0 : found->second, expected);
	}
};
}

TEST_F(NewHorizonsEndlessLegionResultTest, VictoriousGatedCorePublishesHalfCasualtiesAndSavedReserveReceipt)
{
	ASSERT_NO_FATAL_FAILURE(prepareResult("core:imp"));
	ASSERT_EQ(battle()->battleGetCreatureCategory(reserveCreature)->category,
		newHorizonsCreatures::CreatureCategory::CORE);
	ASSERT_NO_FATAL_FAILURE(loseSeven(gated));
	ASSERT_NO_FATAL_FAILURE(finishWinner(BattleSide::ATTACKER));
	ASSERT_NO_FATAL_FAILURE(expectReserve(8)); // Five survivors plus floor(seven / two).
	EXPECT_EQ(attackerSideHero->getDemonicReserve().at(reserveCreature), 8);
	const auto published = receipt();
	auto outgoing = published;
	CMemorySerializer current;
	current.oser.version = ESerializationVersion::CURRENT;
	current.iser.version = ESerializationVersion::CURRENT;
	ASSERT_NO_THROW(current.oser & outgoing);
	SetNewHorizonsDemonicReserve restored;
	ASSERT_NO_THROW(current.iser & restored);
	EXPECT_EQ(restored.heroId, published.heroId);
	EXPECT_EQ(restored.reserve, published.reserve);
	CMemorySerializer old;
	old.oser.version = ESerializationVersion::NEW_HORIZONS_MUSTER_PERKS;
	EXPECT_THROW(old.oser & outgoing, std::runtime_error);
	EXPECT_TRUE(old.extractBuffer().empty());
}

TEST_F(NewHorizonsEndlessLegionResultTest, VictoriousGatedEliteRestoresOnlyItsCapturedCasualties)
{
	ASSERT_NO_FATAL_FAILURE(prepareResult("core:demon"));
	ASSERT_EQ(battle()->battleGetCreatureCategory(reserveCreature)->category,
		newHorizonsCreatures::CreatureCategory::ELITE);
	ASSERT_NO_FATAL_FAILURE(loseSeven(gated));
	ASSERT_NO_FATAL_FAILURE(finishWinner(BattleSide::ATTACKER));
	ASSERT_NO_FATAL_FAILURE(expectReserve(8));
	EXPECT_EQ(attackerSideHero->getDemonicReserve().at(reserveCreature), 8);
}

TEST_F(NewHorizonsEndlessLegionResultTest, VictoriousGatedChampionReturnsSurvivorsWithoutRestoration)
{
	ASSERT_NO_FATAL_FAILURE(prepareResult("core:devil"));
	ASSERT_EQ(battle()->battleGetCreatureCategory(reserveCreature)->category,
		newHorizonsCreatures::CreatureCategory::CHAMPION);
	ASSERT_NO_FATAL_FAILURE(loseSeven(gated));
	ASSERT_NO_FATAL_FAILURE(finishWinner(BattleSide::ATTACKER));
	ASSERT_NO_FATAL_FAILURE(expectReserve(5));
	EXPECT_EQ(attackerSideHero->getDemonicReserve().at(reserveCreature), 5);
}

TEST_F(NewHorizonsEndlessLegionResultTest, VictoryDoesNotConvertOrdinaryArmyCasualtiesIntoReserve)
{
	ASSERT_NO_FATAL_FAILURE(prepareResult("core:imp", false));
	CStack * original = nullptr;
	for(const auto & stack : battle()->stacks)
		if(stack->unitSide() == BattleSide::ATTACKER && stack->base
			&& stack->unitSlot() == SlotID(0))
			original = stack.get();
	ASSERT_NE(original, nullptr);
	ASSERT_TRUE(battle()->getSide(BattleSide::ATTACKER).gatedDemonicStacks.empty());
	ASSERT_NO_FATAL_FAILURE(loseSeven(original));
	ASSERT_NO_FATAL_FAILURE(finishWinner(BattleSide::ATTACKER));
	ASSERT_NO_FATAL_FAILURE(expectReserve(12)); // Uncommitted reserve only.
	EXPECT_EQ(attackerSideHero->getDemonicReserve().at(reserveCreature), 12);
}

TEST_F(NewHorizonsEndlessLegionResultTest, DefeatPublishesNoEndlessLegionRestoration)
{
	ASSERT_NO_FATAL_FAILURE(prepareResult("core:imp"));
	ASSERT_NO_FATAL_FAILURE(loseSeven(gated));
	ASSERT_NO_FATAL_FAILURE(finishWinner(BattleSide::DEFENDER));
	ASSERT_NO_FATAL_FAILURE(expectReserve(0)); // Defeat also destroys the five survivors.
}

TEST_F(NewHorizonsEndlessLegionResultTest, AcceptedMutualArmageddonDrawPublishesNoRestoration)
{
	ASSERT_NO_FATAL_FAILURE(prepareResult("core:imp"));
	if(!attackerSideHero->hasSpellbook())
		giveArtifact(attackerSideHero, ArtifactID::SPELLBOOK, ArtifactPosition::SPELLBOOK);
	attackerSideHero->addSpellToSpellbook(SpellID(SpellID::ARMAGEDDON));
	attackerSideHero->setPrimarySkill(PrimarySkill::SPELL_POWER, 100000, ChangeValueMode::ABSOLUTE);
	setTestSpellPointTotal(attackerSideHero, 1000);
	for(int actions = 0; actions < 16 && battle()->battleActiveUnit()
		&& battle()->battleActiveUnit()->unitSide() != BattleSide::ATTACKER; ++actions)
	{
		const auto * active = battle()->battleActiveUnit();
		ASSERT_TRUE(gameHandler->battles->makePlayerBattleAction(BattleID(0),
			battle()->battleGetActionController(active), BattleAction::makeDefend(active)));
	}
	ASSERT_NE(battle()->battleActiveUnit(), nullptr);
	ASSERT_EQ(battle()->battleActiveUnit()->unitSide(), BattleSide::ATTACKER);
	const auto query = std::make_shared<CBattleQuery>(gameHandler.get(), battle());
	gameHandler->queries->addQuery(query);
	BattleAction action;
	action.actionType = EActionType::HERO_SPELL;
	action.side = BattleSide::ATTACKER;
	action.spell = SpellID(SpellID::ARMAGEDDON);
	action.aimToHex(BattleHex::INVALID);
	ASSERT_TRUE(gameHandler->battles->makePlayerBattleAction(BattleID(0), PlayerColor(0), action));
	ASSERT_NO_FATAL_FAILURE(acceptResult(query, BattleSide::NONE));
	ASSERT_NO_FATAL_FAILURE(expectReserve(0));
}

TEST_F(NewHorizonsEndlessLegionResultTest, TemporaryReanimateTroopsDisappearBeforeReserveSurvivorsAndHalfLossAward)
{
	ASSERT_NO_FATAL_FAILURE(prepareResult("core:imp"));
	ASSERT_NO_FATAL_FAILURE(loseSeven(gated));
	if(!attackerSideHero->hasSpellbook())
		giveArtifact(attackerSideHero, ArtifactID::SPELLBOOK, ArtifactPosition::SPELLBOOK);
	const SpellID reanimate(SpellID::decode(std::string(newHorizonsMagic::SHADOW_REANIMATE_SPELL)));
	ASSERT_TRUE(reanimate.hasValue());
	attackerSideHero->addSpellToSpellbook(reanimate);
	attackerSideHero->setPrimarySkill(PrimarySkill::SPELL_POWER, 1000, ChangeValueMode::ABSOLUTE);
	setTestSpellPointTotal(attackerSideHero, 1000);
	for(int actions = 0; actions < 16 && battle()->battleActiveUnit()
		&& battle()->battleActiveUnit()->unitSide() != BattleSide::ATTACKER; ++actions)
	{
		const auto * active = battle()->battleActiveUnit();
		ASSERT_TRUE(gameHandler->battles->makePlayerBattleAction(BattleID(0),
			battle()->battleGetActionController(active), BattleAction::makeDefend(active)));
	}
	ASSERT_NE(battle()->battleActiveUnit(), nullptr);
	ASSERT_EQ(battle()->battleActiveUnit()->unitSide(), BattleSide::ATTACKER);
	const auto manaBefore = attackerSideHero->getManaAvailable();
	BattleAction restore;
	restore.actionType = EActionType::HERO_SPELL;
	restore.side = BattleSide::ATTACKER;
	restore.spell = reanimate;
	restore.aimToUnit(gated);
	ASSERT_TRUE(gameHandler->battles->makePlayerBattleAction(BattleID(0), PlayerColor(0), restore));
	EXPECT_LT(attackerSideHero->getManaAvailable(), manaBefore);
	ASSERT_EQ(gated->getCount(), 12);
	ASSERT_EQ(gated->getHealth().getResurrected(), 7);
	const auto temporaryHealth = gated->getAvailableHealth();
	resultServer.watchedUnit = gated->unitId();
	resultServer.watchedOwner = ownerId;
	ASSERT_NO_FATAL_FAILURE(finishWinner(BattleSide::ATTACKER));
	ASSERT_NO_FATAL_FAILURE(expectReserve(8)); // Five permanent survivors + three restored casualties.
	EXPECT_EQ(attackerSideHero->getDemonicReserve().at(reserveCreature), 8);
	// Accounting did not strip the live stack before the normal battle teardown.
	EXPECT_EQ(resultServer.healthAtReservePublication, temporaryHealth);
	EXPECT_EQ(resultServer.countAtReservePublication, 12);
	EXPECT_EQ(resultServer.temporaryCountAtReservePublication, 7);
}
