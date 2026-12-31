/*
 * OverwhelmingFormulaTest.cpp, part of VCMI engine
 * License: GNU General Public License v2.0 or later; see license.txt
 */
#include "StdInc.h"
#include "../../PerkTestSetup.h"

#include "HeroCommandFixture.h"
#include "../../hero/NewHorizonsHeroRulesFixture.h"

#include "../../../lib/GameConstants.h"
#include "../../../lib/battle/CPlayerBattleCallback.h"
#include "../../../lib/battle/CObstacleInstance.h"
#include "../../../lib/battle/NewHorizonsPlague.h"
#include "../../../lib/bonuses/Bonus.h"
#include "../../../lib/modding/CModHandler.h"
#include "../../../lib/spells/CSpell.h"
#include "../../../lib/spells/ISpellMechanics.h"
#include "../../../lib/spells/MagicalDamageReduction.h"
#include "../../../lib/spells/ObstacleCasterProxy.h"

namespace
{
constexpr auto spellcraft = "new-horizons:spellcraft";
constexpr auto formula = "new-horizons:spellcraft.overwhelmingFormula";
constexpr auto side = BattleSide::ATTACKER;

std::shared_ptr<Bonus> reduction(int percent)
{
	return std::make_shared<Bonus>(BonusDuration::PERMANENT, BonusType::SPELL_DAMAGE_REDUCTION,
		BonusSource::OTHER, percent, BonusSourceID(), BonusSubtypeID(SpellSchool::ANY));
}

class FormulaEnvironment final : public Environment
{
	std::shared_ptr<CGameState> state;
public:
	explicit FormulaEnvironment(std::shared_ptr<CGameState> value) : state(std::move(value)) {}
	const Services * services() const override { return LIBRARY; }
	const BattleCb * battle(const BattleID & id) const override { return state->getBattle(id); }
	const GameCb * game() const override { return state.get(); }
};

class OverwhelmingFormulaTest : public HeroCommandFixture
{
protected:
	CStack * actor = nullptr;
	CStack * target = nullptr;

	void SetUp() override
	{
		HeroCommandFixture::SetUp();
		if(!vstd::contains(LIBRARY->modh->getActiveMods(), GameConstants::NEW_HORIZONS_MOD_SCOPE))
			GTEST_SKIP() << "Requires the New Horizons content module";
	}

	void mapLoaded(CMap * loaded) override
	{
		HeroCommandFixture::mapLoaded(loaded);
		loaded->overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS, testHeroRules());
		loaded->overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS_PERKS,
			JsonNode(JsonPath::builtin("config/newHorizonsPerks")));
		loaded->overrideGameSetting(EGameSettings::MAGIC_NEW_HORIZONS,
			JsonNode(JsonPath::builtin("config/newHorizonsMagic")));
		captureLegacyPerkOfferPolicy(*loaded);
	}

	void acquire(const std::string & perk, int rank)
	{
		const auto rankLookup = [this](const std::string & skill)
		{
			return attackerSideHero->getPerkSkillRank(skill);
		};
		for(uint64_t seed = 0; seed < perkTestSetup::seedLimit(attackerSideHero->getPerkState(), 4096); ++seed)
		{
			const auto offers = perkTestSetup::forSkill(attackerSideHero->getPerkState(), spellcraft, rankLookup, seed, attackerSideHero->getPerkOfferWeightContext());
			const auto found = std::find_if(offers.begin(), offers.end(), [&](const auto & offer)
			{
				return offer.selection.skillId == spellcraft && offer.selection.perkId == perk;
			});
			if(found == offers.end())
				continue;
			ASSERT_EQ(found->requiredRank, rank);
			gameHandler->levelUpHero(attackerSideHero, offers,
				static_cast<size_t>(std::distance(offers.begin(), found)), seed);
			ASSERT_TRUE(attackerSideHero->hasActivePerk(spellcraft, perk));
			return;
		}
		FAIL() << "Missing legitimate active perk offer: " << perk;
	}

	void prepare()
	{
		startGame();
		const int decoded = SecondarySkill::decode(spellcraft);
		ASSERT_GE(decoded, 0);
		const auto skill = SecondarySkill(decoded);
		attackerSideHero->setSecSkillLevel(skill, MasteryLevel::BASIC, ChangeValueMode::ABSOLUTE);
		// Real prerequisites, without Spell Penetration's independent 20%.
		// Their numerical spell bonuses are included in each cast's raw value.
		ASSERT_NO_FATAL_FAILURE(acquire("new-horizons:spellcraft.arcaneFocus", MasteryLevel::BASIC));
		gameHandler->levelUpHero(attackerSideHero, skill);
		ASSERT_NO_FATAL_FAILURE(acquire("new-horizons:spellcraft.empowerSpell", MasteryLevel::ADVANCED));
		gameHandler->levelUpHero(attackerSideHero, skill);
		ASSERT_NO_FATAL_FAILURE(acquire(formula, MasteryLevel::EXPERT));
		ASSERT_FALSE(attackerSideHero->hasActivePerk(spellcraft, "new-horizons:spellcraft.spellPenetration"));
		const int fireMagic = SecondarySkill::decode("new-horizons:fireMagic");
		ASSERT_GE(fireMagic, 0);
		attackerSideHero->setSecSkillLevel(SecondarySkill(fireMagic), MasteryLevel::BASIC,
			ChangeValueMode::ABSOLUTE);
		const int havocMagic = SecondarySkill::decode("new-horizons:havocMagic");
		ASSERT_GE(havocMagic, 0);
		attackerSideHero->setSecSkillLevel(SecondarySkill(havocMagic), MasteryLevel::EXPERT,
			ChangeValueMode::ABSOLUTE);
		attackerSideHero->setPrimarySkill(PrimarySkill::SPELL_POWER, 1, ChangeValueMode::ABSOLUTE);
		attackerSideHero->addNewBonus(std::make_shared<Bonus>(BonusDuration::PERMANENT,
			BonusType::MAGIC_SCHOOL_SKILL, BonusSource::OTHER, 3, BonusSourceID(), BonusSubtypeID(SpellSchool::ANY)));
		giveArtifact(attackerSideHero, ArtifactID::SPELLBOOK, ArtifactPosition::SPELLBOOK);
		attackerSideHero->addSpellToSpellbook(SpellID::LIGHTNING_BOLT);
		attackerSideHero->addSpellToSpellbook(SpellID::FIREBALL);
		attackerSideHero->addSpellToSpellbook(SpellID::LAND_MINE);
		attackerSideHero->addSpellToSpellbook(SpellID::FIRE_WALL);
		setTestSpellPointTotal(attackerSideHero, 1000);
		startBattle();
		BattleUnitsChanged remove;
		remove.battleID = BattleID(0);
		for(const auto * unit : battle()->battleGetAllUnits(false))
			remove.changedStacks.emplace_back(unit->unitId(), UnitChanges::EOperation::REMOVE);
		gameHandler->sendAndApply(remove);
		actor = addStack(side, creatureByName("core:pikeman"), BattleHex(3, 5), 1000);
		target = addStack(BattleSide::DEFENDER, creatureByName("core:peasant"), BattleHex(12, 5), 10000);
		ASSERT_NE(actor, nullptr);
		ASSERT_NE(target, nullptr);
		beginCombat();
		activateActor();
		EXPECT_EQ(battle()->getOverwhelmingFormulaState(side), OverwhelmingFormulaState{});
	}

	void activateActor()
	{
		BattleSetActiveStack activation;
		activation.battleID = BattleID(0);
		activation.stack = actor->unitId();
		activation.reason = BattleUnitTurnReason::TURN_QUEUE;
		gameHandler->sendAndApply(activation);
	}

	void nextHeroAction()
	{
		advanceRound();
		activateActor();
	}

	int64_t rawDamage(SpellID spell) const
	{
		spells::BattleCast event(battle(), attackerSideHero, spells::Mode::HERO, spell.toSpell());
		return spell.toSpell()->battleMechanics(&event)->getEffectValue();
	}

	bool cast(SpellID spell, const CStack * victim, bool area = false)
	{
		BattleAction action;
		action.actionType = EActionType::HERO_SPELL;
		action.side = side;
		action.spell = spell;
		if(area)
			action.aimToHex(victim->getPosition());
		else
			action.aimToUnit(victim);
		return gameHandler->battles->makePlayerBattleAction(BattleID(0), PlayerColor(0), action);
	}

	std::shared_ptr<const SpellCreatedObstacle> createHazard(SpellID spell)
	{
		BattleAction action;
		action.actionType = EActionType::HERO_SPELL;
		action.side = side;
		action.spell = spell;
		if(spell == SpellID::FIRE_WALL)
		{
			action.aimToHex(BattleHex(70));
			action.spellFireWallDirection = BattleHex::RIGHT;
		}
		else
		{
			// The caster chooses the mined hexes, away from both stacks.
			spells::BattleCast event(battle(), attackerSideHero, spells::Mode::HERO, spell.toSpell());
			const int patches = spell.toSpell()->battleMechanics(&event)->getNewHorizonsLandMinePatchCount();
			for(int index = 0; index < patches; ++index)
				action.aimToHex(BattleHex(8, index));
		}
		if(!gameHandler->battles->makePlayerBattleAction(BattleID(0), PlayerColor(0), action))
		{
			ADD_FAILURE() << "Hero hazard creation request rejected";
			return {};
		}
		for(const auto & obstacle : battle()->obstacles)
			if(obstacle->ID == spell.getNum())
				return std::dynamic_pointer_cast<const SpellCreatedObstacle>(obstacle);
		ADD_FAILURE() << "Accepted creation did not install a hazard";
		return {};
	}

	void trigger(const SpellCreatedObstacle & obstacle, const battle::Unit * victim)
	{
		spells::ObstacleCasterProxy caster(PlayerColor(0), attackerSideHero, obstacle);
		const auto * spell = obstacle.getTrigger().toSpell();
		ASSERT_NE(spell, nullptr);
		spells::BattleCast event(battle(), &caster, spells::Mode::PASSIVE, spell);
		// Production Fire Wall uses this option to include both armies. The
		// proxy seam also exercises allied mine damage without inventing movement.
		event.setForceNonSmartTargeting(true);
		const spells::Target aim{spells::Destination(victim)};
		event.cast(gameHandler->spellEnv.get(), aim);
	}

	/// Only a direct cast has the perk: what a hazard deals later neither uses it up nor gains from it.
	void checkHazardLeavesThePerkAlone(SpellID spell)
	{
		ASSERT_NO_FATAL_FAILURE(prepare());
		const auto obstacle = createHazard(spell);
		ASSERT_NE(obstacle, nullptr);
		ASSERT_TRUE(obstacle->damageSnapshot);
		// Magic Resistance is installed AFTER creation: the trigger meets the current one.
		actor->addNewBonus(reduction(50));
		target->addNewBonus(reduction(80));
		for(auto * victim : {actor, target})
		{
			const auto before = victim->getAvailableHealth();
			ASSERT_NO_FATAL_FAILURE(trigger(*obstacle, victim));
			EXPECT_EQ(before - victim->getAvailableHealth(), obstacle->minimalDamage * 50 / 100);
			EXPECT_EQ(battle()->getOverwhelmingFormulaState(side).winningCastToken, 0u);
		}
		nextHeroAction();
		const auto raw = rawDamage(SpellID::LIGHTNING_BOLT);
		const auto before = target->getAvailableHealth();
		ASSERT_TRUE(cast(SpellID::LIGHTNING_BOLT, target));
		EXPECT_EQ(before - target->getAvailableHealth(), raw * 65 / 100) << "The first direct cast still has the perk";
		EXPECT_NE(battle()->getOverwhelmingFormulaState(side).winningCastToken, 0u);
	}

	void checkDirectCastPreemptsPendingHazard(SpellID spell)
	{
		ASSERT_NO_FATAL_FAILURE(prepare());
		const auto obstacle = createHazard(spell);
		ASSERT_NE(obstacle, nullptr);
		EXPECT_EQ(battle()->getOverwhelmingFormulaState(side).winningCastToken, 0u);
		target->addNewBonus(reduction(50));
		nextHeroAction();
		const auto raw = rawDamage(SpellID::LIGHTNING_BOLT);
		const auto directBefore = target->getAvailableHealth();
		ASSERT_TRUE(cast(SpellID::LIGHTNING_BOLT, target));
		EXPECT_EQ(directBefore - target->getAvailableHealth(), raw * 65 / 100);
		const auto winner = battle()->getOverwhelmingFormulaState(side);
		EXPECT_NE(winner.winningCastToken, 0u);
		const auto triggerBefore = target->getAvailableHealth();
		ASSERT_NO_FATAL_FAILURE(trigger(*obstacle, target));
		EXPECT_EQ(triggerBefore - target->getAvailableHealth(), obstacle->minimalDamage * 50 / 100);
		EXPECT_EQ(battle()->getOverwhelmingFormulaState(side), winner);
	}

	int64_t forecast(SpellID spell, const CStack * victim) const
	{
		spells::BattleCast event(battle(), attackerSideHero, spells::Mode::HERO, spell.toSpell());
		return spell.toSpell()->battleMechanics(&event)->adjustEffectValue(victim);
	}
};
}

// Magic Resistance of 50 or more counts as 50; Overwhelming Formula takes 15 points off, leaving 35.
TEST_F(OverwhelmingFormulaTest, FirstActualProtectedInjuryIgnoresFifteenPointsButSecondCastDoesNot)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	target->addNewBonus(reduction(50));
	const auto firstRaw = rawDamage(SpellID::LIGHTNING_BOLT);
	ASSERT_GT(firstRaw, 0);
	const auto before = target->getAvailableHealth();
	ASSERT_TRUE(cast(SpellID::LIGHTNING_BOLT, target));
	EXPECT_EQ(before - target->getAvailableHealth(), firstRaw * 65 / 100);
	const auto winner = battle()->getOverwhelmingFormulaState(side);
	EXPECT_EQ(winner.lastCandidateCastToken, 1u);
	EXPECT_EQ(winner.winningCastToken, 1u);

	nextHeroAction();
	const auto secondRaw = rawDamage(SpellID::LIGHTNING_BOLT);
	const auto secondBefore = target->getAvailableHealth();
	ASSERT_TRUE(cast(SpellID::LIGHTNING_BOLT, target));
	EXPECT_EQ(secondBefore - target->getAvailableHealth(), secondRaw * 50 / 100);
	EXPECT_EQ(battle()->getOverwhelmingFormulaState(side).winningCastToken, winner.winningCastToken);
}

TEST_F(OverwhelmingFormulaTest, UnprotectedFirstDamageRegistersButDoesNotConsumeWinner)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	const auto raw = rawDamage(SpellID::LIGHTNING_BOLT);
	const auto before = target->getAvailableHealth();
	ASSERT_TRUE(cast(SpellID::LIGHTNING_BOLT, target));
	EXPECT_EQ(before - target->getAvailableHealth(), raw);
	EXPECT_EQ(battle()->getOverwhelmingFormulaState(side).lastCandidateCastToken, 1u);
	EXPECT_EQ(battle()->getOverwhelmingFormulaState(side).winningCastToken, 0u);

	nextHeroAction();
	target->addNewBonus(reduction(80));
	const auto protectedRaw = rawDamage(SpellID::LIGHTNING_BOLT);
	const auto protectedBefore = target->getAvailableHealth();
	ASSERT_TRUE(cast(SpellID::LIGHTNING_BOLT, target));
	EXPECT_EQ(protectedBefore - target->getAvailableHealth(), protectedRaw * 65 / 100);
	EXPECT_EQ(battle()->getOverwhelmingFormulaState(side).winningCastToken, 2u);
}

TEST_F(OverwhelmingFormulaTest, ImmuneRejectedRequestDoesNotRegisterOrConsume)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	target->addNewBonus(reduction(50));
	auto immunity = std::make_shared<Bonus>(BonusDuration::PERMANENT, BonusType::SPELL_IMMUNITY,
		BonusSource::OTHER, 1, BonusSourceID(), BonusSubtypeID(SpellID(SpellID::LIGHTNING_BOLT)));
	target->addNewBonus(immunity);
	const auto before = target->getAvailableHealth();
	const auto allowanceBefore = battle()->getHeroActionAllowances(side);
	ASSERT_FALSE(cast(SpellID::LIGHTNING_BOLT, target));
	EXPECT_EQ(target->getAvailableHealth(), before);
	EXPECT_EQ(battle()->getOverwhelmingFormulaState(side), OverwhelmingFormulaState{});
	EXPECT_EQ(battle()->getHeroActionAllowances(side), allowanceBefore);
	target->removeBonus(immunity);
	const auto raw = rawDamage(SpellID::LIGHTNING_BOLT);
	ASSERT_TRUE(cast(SpellID::LIGHTNING_BOLT, target));
	EXPECT_EQ(before - target->getAvailableHealth(), raw * 65 / 100);
	EXPECT_EQ(battle()->getOverwhelmingFormulaState(side).winningCastToken, 1u);
}

TEST_F(OverwhelmingFormulaTest, WinningAreaCastKeepsItsPenetrationForEveryProtectedTarget)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	target->addNewBonus(reduction(50));
	auto * second = addStack(BattleSide::DEFENDER, creatureByName("core:peasant"),
		BattleHex(11, 5), 10000);
	ASSERT_NE(second, nullptr);
	second->addNewBonus(reduction(80));
	const auto raw = rawDamage(SpellID::FIREBALL);
	ASSERT_GT(raw, 0);
	const auto firstBefore = target->getAvailableHealth();
	const auto secondBefore = second->getAvailableHealth();
	ASSERT_TRUE(cast(SpellID::FIREBALL, target, true));
	EXPECT_EQ(firstBefore - target->getAvailableHealth(), raw * 65 / 100);
	EXPECT_EQ(secondBefore - second->getAvailableHealth(), raw * 65 / 100);
	EXPECT_EQ(battle()->getOverwhelmingFormulaState(side).lastCandidateCastToken, 1u);
	EXPECT_EQ(battle()->getOverwhelmingFormulaState(side).winningCastToken, 1u);
}


TEST_F(OverwhelmingFormulaTest, MineNeitherConsumesNorReceivesThePenetration)
{
	ASSERT_NO_FATAL_FAILURE(checkHazardLeavesThePerkAlone(SpellID::LAND_MINE));
}

TEST_F(OverwhelmingFormulaTest, FireWallNeitherConsumesNorReceivesThePenetration)
{
	ASSERT_NO_FATAL_FAILURE(checkHazardLeavesThePerkAlone(SpellID::FIRE_WALL));
}

TEST_F(OverwhelmingFormulaTest, DirectProtectedInjuryPreemptsPreviouslyCreatedMine)
{
	ASSERT_NO_FATAL_FAILURE(checkDirectCastPreemptsPendingHazard(SpellID::LAND_MINE));
}

TEST_F(OverwhelmingFormulaTest, DirectProtectedInjuryPreemptsPreviouslyCreatedFireWall)
{
	ASSERT_NO_FATAL_FAILURE(checkDirectCastPreemptsPendingHazard(SpellID::FIRE_WALL));
}

TEST_F(OverwhelmingFormulaTest, ATriggeredMineDoesNotTakeTheClaimFromAnEarlierCastWithoutProtectedTargets)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	const auto obstacle = createHazard(SpellID::LAND_MINE);
	ASSERT_NE(obstacle, nullptr);
	nextHeroAction();
	ASSERT_TRUE(cast(SpellID::LIGHTNING_BOLT, target)); // No Magic Resistance yet: nothing claimed.
	target->addNewBonus(reduction(50));
	ASSERT_NO_FATAL_FAILURE(trigger(*obstacle, target));
	EXPECT_EQ(battle()->getOverwhelmingFormulaState(side).winningCastToken, 0u);
}

TEST_F(OverwhelmingFormulaTest, FireWallTriggerAfterTheClaimStaysAtTheFullResistance)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	target->addNewBonus(reduction(50));
	ASSERT_TRUE(cast(SpellID::LIGHTNING_BOLT, target));
	const auto winner = battle()->getOverwhelmingFormulaState(side);
	ASSERT_NE(winner.winningCastToken, 0u);
	nextHeroAction();
	const auto obstacle = createHazard(SpellID::FIRE_WALL);
	ASSERT_NE(obstacle, nullptr);
	const auto before = target->getAvailableHealth();
	ASSERT_NO_FATAL_FAILURE(trigger(*obstacle, target));
	EXPECT_EQ(before - target->getAvailableHealth(), obstacle->minimalDamage * 50 / 100);
	EXPECT_EQ(battle()->getOverwhelmingFormulaState(side).winningCastToken, winner.winningCastToken);
}

TEST_F(OverwhelmingFormulaTest, PlagueTicksNeitherConsumeNorReceiveThePenetration)
{
	const SpellID plague(SpellID::decode("new-horizons:plague"));
	ASSERT_TRUE(plague.hasValue());
	ASSERT_NO_FATAL_FAILURE(prepare());
	attackerSideHero->setSecSkillLevel(SecondarySkill(SecondarySkill::decode("new-horizons:shadowMagic")),
		MasteryLevel::EXPERT, ChangeValueMode::ABSOLUTE);
	attackerSideHero->addSpellToSpellbook(plague);
	target->addNewBonus(reduction(50));
	ASSERT_TRUE(cast(plague, target));
	const auto afterCast = target->getAvailableHealth();
	const auto winnerAfterCast = battle()->getOverwhelmingFormulaState(side).winningCastToken;
	EXPECT_EQ(winnerAfterCast, 0u) << "The plague deals its damage later";
	newHorizonsPlague::completeActivation(*battle(), *gameHandler->spellEnv, target->unitId());
	ASSERT_LT(target->getAvailableHealth(), afterCast) << "The plague ticked";
	EXPECT_EQ(battle()->getOverwhelmingFormulaState(side).winningCastToken, 0u);
	nextHeroAction();
	EXPECT_EQ(forecast(SpellID::LIGHTNING_BOLT, target), rawDamage(SpellID::LIGHTNING_BOLT) * 65 / 100);
}

TEST_F(OverwhelmingFormulaTest, TheForecastHasThePenetrationExactlyWhenTheCastHasIt)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	target->addNewBonus(reduction(50));
	const auto untouched = battle()->getOverwhelmingFormulaState(side);
	const auto raw = rawDamage(SpellID::LIGHTNING_BOLT);
	const auto first = forecast(SpellID::LIGHTNING_BOLT, target);
	EXPECT_EQ(first, raw * 65 / 100);
	EXPECT_EQ(battle()->getOverwhelmingFormulaState(side), untouched) << "Asking spends nothing";
	auto before = target->getAvailableHealth();
	ASSERT_TRUE(cast(SpellID::LIGHTNING_BOLT, target));
	EXPECT_EQ(before - target->getAvailableHealth(), first);

	nextHeroAction();
	const auto second = forecast(SpellID::LIGHTNING_BOLT, target);
	EXPECT_EQ(second, rawDamage(SpellID::LIGHTNING_BOLT) * 50 / 100);
	before = target->getAvailableHealth();
	ASSERT_TRUE(cast(SpellID::LIGHTNING_BOLT, target));
	EXPECT_EQ(before - target->getAvailableHealth(), second);
}
