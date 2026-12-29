/*
 * NewHorizonsCommandingPresenceTest.cpp, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#include "StdInc.h"
#include "../../PerkTestSetup.h"
#include "HeroCommandFixture.h"

#include "../../../lib/GameConstants.h"
#include "../../../lib/GameSettings.h"
#include "../../../lib/battle/BattleAction.h"
#include "../../../lib/battle/CPlayerBattleCallback.h"
#include "../../../lib/bonuses/Bonus.h"
#include "../../../lib/gameState/CGameState.h"
#include "../../../lib/mapObjects/CGHeroInstance.h"
#include "../../../lib/modding/CModHandler.h"
#include "../../../server/CGameHandler.h"
#include "../../../server/battles/BattleProcessor.h"

namespace
{
constexpr auto commandSkill = "new-horizons:command";
constexpr auto basicCommandPerk = "new-horizons:command.aggressiveCommander";
constexpr auto commandingPresence = "new-horizons:command.commandingPresence";

class CommandingPresenceEnvironment final : public Environment
{
	std::shared_ptr<CGameState> state;
public:
	explicit CommandingPresenceEnvironment(std::shared_ptr<CGameState> value) : state(std::move(value)) {}
	const Services * services() const override { return LIBRARY; }
	const BattleCb * battle(const BattleID & id) const override { return state->getBattle(id); }
	const GameCb * game() const override { return state.get(); }
};

class NewHorizonsCommandingPresenceTest : public HeroCommandFixture
{
protected:
	void SetUp() override
	{
		HeroCommandFixture::SetUp();
		if(!vstd::contains(LIBRARY->modh->getActiveMods(), GameConstants::NEW_HORIZONS_MOD_SCOPE))
			GTEST_SKIP() << "Requires the New Horizons content module";
	}

	void mapLoaded(CMap * loaded) override
	{
		HeroCommandFixture::mapLoaded(loaded);
		auto perks = JsonNode(JsonPath::builtin("config/newHorizonsPerks"));
		bool found = false;
		for(auto & perk : perks["skills"][commandSkill]["perks"].Vector())
		{
			if(perk["id"].String() == commandingPresence)
			{
				perk["effect"]["status"].String() = "active";
				found = true;
			}
		}
		if(!found)
			throw std::runtime_error("Missing Commanding Presence registry entry");
		loaded->overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS_PERKS, std::move(perks));
	}

	bool offerContains(CGHeroInstance * hero, const std::string & perkId)
	{
		const auto rankLookup = [hero](const std::string & skill)
		{
			return hero->getPerkSkillRank(skill);
		};
		for(uint64_t seed = 0; seed < perkTestSetup::seedLimit(hero->getPerkState(), 4096); ++seed)
		{
			const auto offers = perkTestSetup::forSkill(hero->getPerkState(), commandSkill, rankLookup, seed, hero->getPerkOfferWeightContext());
			for(const auto & offer : offers)
				if(offer.selection.skillId == commandSkill && offer.selection.perkId == perkId)
					return true;
		}
		return false;
	}

	void acceptPerk(CGHeroInstance * hero, const std::string & perkId)
	{
		const auto rankLookup = [hero](const std::string & skill)
		{
			return hero->getPerkSkillRank(skill);
		};
		for(uint64_t seed = 0; seed < perkTestSetup::seedLimit(hero->getPerkState(), 4096); ++seed)
		{
			const auto offers = perkTestSetup::forSkill(hero->getPerkState(), commandSkill, rankLookup, seed, hero->getPerkOfferWeightContext());
			for(size_t choice = 0; choice < offers.size(); ++choice)
			{
				if(offers[choice].selection.skillId == commandSkill && offers[choice].selection.perkId == perkId)
				{
					gameHandler->levelUpHero(hero, offers, choice, seed);
					ASSERT_TRUE(hero->hasActivePerk(commandSkill, perkId));
					return;
				}
			}
		}
		FAIL() << "No legal perk offer for " << perkId;
	}

	void selectCommandingPresence(CGHeroInstance * hero)
	{
		const int decoded = SecondarySkill::decode(commandSkill);
		ASSERT_GE(decoded, 0);
		const auto skill = SecondarySkill(decoded);
		hero->setSecSkillLevel(skill, MasteryLevel::BASIC, ChangeValueMode::ABSOLUTE);
		ASSERT_FALSE(offerContains(hero, commandingPresence))
			<< "Commanding Presence is unavailable at Basic Command";
		acceptPerk(hero, basicCommandPerk);
		hero->setSecSkillLevel(skill, MasteryLevel::ADVANCED, ChangeValueMode::ABSOLUTE);
		ASSERT_TRUE(offerContains(hero, commandingPresence));
		acceptPerk(hero, commandingPresence);
	}

	void preparePresenceBattle()
	{
		startGame();
		selectCommandingPresence(attackerSideHero);
		startBattle();
		clearStartingUnits();
	}

	void clearStartingUnits()
	{
		BattleUnitsChanged changes;
		changes.battleID = BattleID(0);
		for(const auto * unit : battle()->battleGetAllUnits(false))
			changes.changedStacks.emplace_back(unit->unitId(), UnitChanges::EOperation::REMOVE);
		gameHandler->sendAndApply(changes);
	}

	void beginPresenceCombat(const CStack * activeStack)
	{
		beginCombat();
		BattleSetActiveStack active;
		active.battleID = BattleID(0);
		active.stack = activeStack->unitId();
		active.reason = BattleUnitTurnReason::TURN_QUEUE;
		gameHandler->sendAndApply(active);
		ASSERT_EQ(battle()->battleGetOwner(battle()->battleActiveUnit()), PlayerColor(0));
	}

	void giveNegativeMorale(CStack * stack)
	{
		stack->addNewBonus(std::make_shared<Bonus>(BonusDuration::PERMANENT,
			BonusType::MORALE, BonusSource::OTHER, -100, BonusSourceID()));
	}

	int expectedNegativeMorale() const
	{
		// The active battle carries the morale limits for this capture.
		const auto & morale = battle()->getMagicRules()["morale"];
		EXPECT_TRUE(morale["minimum"].isNumber());
		EXPECT_LT(morale["minimum"].Integer(), 0);
		return static_cast<int>(morale["minimum"].Integer());
	}

	bool issueTargeted(HeroCommand command, const CStack * target)
	{
		return gameHandler->battles->makePlayerBattleAction(BattleID(0), PlayerColor(0),
			BattleAction::makeTargetedHeroCommand(BattleSide::ATTACKER, command, target->unitId()));
	}

	bool act(const CStack * stack, const BattleAction & action)
	{
		return gameHandler->battles->makePlayerBattleAction(BattleID(0), battle()->battleGetOwner(stack), action);
	}

};
}

TEST_F(NewHorizonsCommandingPresenceTest, AdvancedPerkRequiresLegalBasicThenAdvancedOffers)
{
	startGame();
	const int decoded = SecondarySkill::decode(commandSkill);
	ASSERT_GE(decoded, 0);
	attackerSideHero->setSecSkillLevel(SecondarySkill(decoded), MasteryLevel::BASIC, ChangeValueMode::ABSOLUTE);
	EXPECT_FALSE(offerContains(attackerSideHero, commandingPresence));
	acceptPerk(attackerSideHero, basicCommandPerk);

	attackerSideHero->setSecSkillLevel(SecondarySkill(decoded), MasteryLevel::ADVANCED, ChangeValueMode::ABSOLUTE);
	EXPECT_TRUE(offerContains(attackerSideHero, commandingPresence));
	acceptPerk(attackerSideHero, commandingPresence);
	EXPECT_TRUE(attackerSideHero->hasActivePerk(commandSkill, commandingPresence));
}


TEST_F(NewHorizonsCommandingPresenceTest, FocusFireCoversShootersAndMeleeStacks)
{
	preparePresenceBattle();
	auto * shooter = addStack(BattleSide::ATTACKER, creatureByName("core:archer"), BattleHex(3, 5), 100);
	auto * melee = addStack(BattleSide::ATTACKER, creatureByName("core:pikeman"), BattleHex(5, 5), 100);
	auto * target = addStack(BattleSide::DEFENDER, creatureByName("core:angel"), BattleHex(9, 5), 100);
	beginPresenceCombat(shooter);
	giveNegativeMorale(shooter);
	giveNegativeMorale(melee);
	EXPECT_EQ(battle()->battleGetMorale(shooter), expectedNegativeMorale());
	EXPECT_EQ(battle()->battleGetMorale(melee), expectedNegativeMorale());
	ASSERT_TRUE(battle()->battleCanShoot(shooter, target->getPosition()));
	ASSERT_TRUE(issueTargeted(HeroCommand::FOCUS_FIRE, target));
	EXPECT_EQ(battle()->battleGetMorale(shooter), 0);
	EXPECT_EQ(battle()->battleGetMorale(melee), 0);

	auto control = std::make_shared<Bonus>(BonusDuration::ONE_BATTLE,
		BonusType::HYPNOTIZED, BonusSource::OTHER, 1, BonusSourceID());
	target->addNewBonus(control);
	EXPECT_EQ(battle()->battleGetMorale(shooter), expectedNegativeMorale())
		<< "The army loses its floor when the marked enemy is no longer hostile";
}

TEST_F(NewHorizonsCommandingPresenceTest, StandReadyCoversItsStackUntilTheRoundEnds)
{
	preparePresenceBattle();
	auto * first = addStack(BattleSide::ATTACKER, creatureByName("core:pikeman"), BattleHex(70), 100);
	auto * second = addStack(BattleSide::ATTACKER, creatureByName("core:sprite"), BattleHex(54), 100);
	auto * enemy = addStack(BattleSide::DEFENDER, creatureByName("core:pikeman"), BattleHex(71), 100);
	giveNegativeMorale(enemy);
	beginPresenceCombat(first);
	giveNegativeMorale(first);
	giveNegativeMorale(second);
	EXPECT_EQ(battle()->battleGetMorale(first), expectedNegativeMorale());
	ASSERT_TRUE(issue(HeroCommand::STAND_READY, first));
	EXPECT_EQ(battle()->battleGetMorale(first), 0);
	EXPECT_EQ(battle()->battleGetMorale(second), expectedNegativeMorale()) << "the Order is for one stack";
	EXPECT_EQ(battle()->battleGetMorale(enemy), expectedNegativeMorale());
	advanceRound();
	EXPECT_EQ(battle()->battleGetMorale(first), expectedNegativeMorale()) << "the Order ends with its round";
}

TEST_F(NewHorizonsCommandingPresenceTest, HoldOnlyProtectsAnchoredStacksAndEndsWhenAnchorBreaks)
{
	preparePresenceBattle();
	auto * anchored = addStack(BattleSide::ATTACKER, creatureByName("core:angel"), BattleHex(70), 100);
	auto * enemy = addStack(BattleSide::DEFENDER, creatureByName("core:pikeman"), BattleHex(71), 100);
	ASSERT_NE(enemy, nullptr);
	beginPresenceCombat(anchored);
	giveNegativeMorale(anchored);
	EXPECT_EQ(battle()->battleGetMorale(anchored), expectedNegativeMorale());
	ASSERT_TRUE(issue(HeroCommand::HOLD_THE_LINE));
	EXPECT_EQ(battle()->battleGetMorale(anchored), 0);

	auto * lateArrival = addStack(BattleSide::ATTACKER, creatureByName("core:pikeman"), BattleHex(54), 100);
	giveNegativeMorale(lateArrival);
	EXPECT_EQ(battle()->battleGetMorale(lateArrival), expectedNegativeMorale());

	BattleStackMoved moved;
	moved.battleID = BattleID(0);
	moved.stack = anchored->unitId();
	moved.tilesToMove.insert(BattleHex(72));
	gameHandler->sendAndApply(moved);
	const auto state = battle()->battleGetHeroOrderState(BattleSide::ATTACKER);
	ASSERT_TRUE(state);
	EXPECT_TRUE(state->containsHoldBroken(anchored->unitId()));
	EXPECT_EQ(battle()->battleGetMorale(anchored), expectedNegativeMorale())
		<< "Returning to the original hex cannot restore a broken Hold benefit";
}

TEST_F(NewHorizonsCommandingPresenceTest, SecondWindFloorEndsWithItsExtraActivation)
{
	preparePresenceBattle();
	auto * target = addStack(BattleSide::ATTACKER, creatureByName("core:angel"), BattleHex(70), 100);
	auto * other = addStack(BattleSide::ATTACKER, creatureByName("core:pikeman"), BattleHex(54), 100);
	addStack(BattleSide::DEFENDER, creatureByName("core:angel"), BattleHex(71), 100);
	beginPresenceCombat(target);
	giveNegativeMorale(target);
	giveNegativeMorale(other);
	target->movedThisRound = true;
	const auto beforeOrder = battle()->battleGetMoraleInfo(target);
	EXPECT_EQ(beforeOrder.real, expectedNegativeMorale());
	EXPECT_EQ(beforeOrder.effective, expectedNegativeMorale());
	EXPECT_FALSE(beforeOrder.commandingPresenceFloorApplied);
	EXPECT_EQ(battle()->battleGetMorale(other), expectedNegativeMorale());
	ASSERT_TRUE(issueTargeted(HeroCommand::SECOND_WIND, target));
	const auto active = battle()->battleGetHeroOrderState(BattleSide::ATTACKER);
	ASSERT_TRUE(active);
	EXPECT_TRUE(active->secondWindActive);
	EXPECT_EQ(battle()->battleActiveUnit(), target);
	const auto duringOrder = battle()->battleGetMoraleInfo(target);
	EXPECT_EQ(duringOrder.real, expectedNegativeMorale());
	EXPECT_EQ(duringOrder.effective, 0);
	EXPECT_TRUE(duringOrder.commandingPresenceFloorApplied);
	EXPECT_EQ(battle()->battleGetMorale(other), expectedNegativeMorale())
		<< "Second Wind affects only its designated extra-activation recipient";

	ASSERT_TRUE(act(target, BattleAction::makeDefend(target)));
	const auto spent = battle()->battleGetHeroOrderState(BattleSide::ATTACKER);
	ASSERT_TRUE(spent);
	EXPECT_FALSE(spent->secondWindActive);
	const auto afterOrder = battle()->battleGetMoraleInfo(target);
	EXPECT_EQ(afterOrder.real, expectedNegativeMorale());
	EXPECT_EQ(afterOrder.effective, expectedNegativeMorale())
		<< "The floor ends as the extra activation is spent, not at round end";
	EXPECT_FALSE(afterOrder.commandingPresenceFloorApplied);
}

TEST_F(NewHorizonsCommandingPresenceTest, PressTheAttackKeepsItsFloorAfterAnAttackAndFollowsControl)
{
	preparePresenceBattle();
	auto * charger = addStack(BattleSide::ATTACKER, creatureByName("core:angel"), BattleHex(89), 100);
	auto * enemy = addStack(BattleSide::DEFENDER, creatureByName("core:pikeman"), BattleHex(93), 100);
	auto * otherFriendly = addStack(BattleSide::ATTACKER, creatureByName("core:pikeman"), BattleHex(70), 100);
	beginPresenceCombat(charger);
	giveNegativeMorale(charger);
	giveNegativeMorale(otherFriendly);
	giveNegativeMorale(enemy);
	ASSERT_EQ(battle()->battleGetMorale(charger), expectedNegativeMorale());
	ASSERT_TRUE(issue(HeroCommand::PRESS_THE_ATTACK));
	EXPECT_EQ(battle()->battleGetMorale(charger), 0);
	EXPECT_EQ(battle()->battleGetMorale(otherFriendly), 0);
	EXPECT_EQ(battle()->battleGetMorale(enemy), expectedNegativeMorale())
		<< "An enemy unit is not protected by this hero's Order or perk";

	auto control = std::make_shared<Bonus>(BonusDuration::ONE_BATTLE,
		BonusType::HYPNOTIZED, BonusSource::OTHER, 1, BonusSourceID());
	charger->addNewBonus(control);
	ASSERT_EQ(battle()->battleGetOwnerHero(charger), defenderSideHero);
	EXPECT_EQ(battle()->battleGetMorale(charger), expectedNegativeMorale())
		<< "An old-side Order and its hero perk do not follow a unit after hostile control changes";
	charger->removeBonus(control);
	EXPECT_EQ(battle()->battleGetMorale(charger), 0);

	blockRetaliation(charger);
	blockRetaliation(enemy);
	battle()->activeStack = charger->unitId();
	const auto chargeAttack = BattleAction::makeMeleeAttack(charger, enemy, BattleHex(92), false);
	ASSERT_TRUE(gameHandler->battles->makePlayerBattleAction(BattleID(0), PlayerColor(0), chargeAttack));
	EXPECT_EQ(battle()->battleGetMorale(charger), 0) << "the stance helps every melee attack of the round";
	EXPECT_EQ(battle()->battleGetMorale(otherFriendly), 0);
}
