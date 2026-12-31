/*
 * NewHorizonsMultipleOrdersTest.cpp, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 */
#include "StdInc.h"
#include "../../PerkTestSetup.h"
#include "HistoricalOrderFixture.h"
#include "HeroCommandFixture.h"
#include "../../../lib/spells/NewHorizonsMagic.h"

#include "../../../lib/GameConstants.h"
#include "../../../lib/GameSettings.h"
#include "../../../lib/battle/BattleAction.h"
#include "../../../lib/battle/BattleAttackInfo.h"
#include "../../../lib/battle/CPlayerBattleCallback.h"
#include "../../../lib/battle/SideInBattle.h"
#include "../../../lib/bonuses/Bonus.h"
#include "../../../lib/gameState/CGameState.h"
#include "../../../lib/mapObjects/CGHeroInstance.h"
#include "../../../lib/modding/CModHandler.h"
#include "../../../lib/networkPacks/PacksForClientBattle.h"
#include "../../../lib/serializer/CMemorySerializer.h"

namespace
{
constexpr auto commandSkill = "new-horizons:command";
constexpr auto basicCommandPerk = "new-horizons:command.aggressiveCommander";
constexpr auto commandingPresencePerk = "new-horizons:command.commandingPresence";

class MultipleOrdersEnvironment final : public Environment
{
	std::shared_ptr<CGameState> state;
public:
	explicit MultipleOrdersEnvironment(std::shared_ptr<CGameState> value) : state(std::move(value)) {}
	const Services * services() const override { return LIBRARY; }
	const BattleCb * battle(const BattleID & id) const override { return state->getBattle(id); }
	const GameCb * game() const override { return state.get(); }
};

class NewHorizonsMultipleOrdersTest : public HeroCommandFixture
{
protected:
	void SetUp() override
	{
		HeroCommandFixture::SetUp();
		if(!vstd::contains(LIBRARY->modh->getActiveMods(), GameConstants::NEW_HORIZONS_MOD_SCOPE))
			GTEST_SKIP() << "Requires the New Horizons content module";
	}

	bool pairedOrders = false;

	void mapLoaded(CMap * loaded) override
	{
		HeroCommandFixture::mapLoaded(loaded);
		if(pairedOrders)
		{
			historicalOrderTest::install(*loaded);
		}
		else
			loaded->overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS_PERKS,
				JsonNode(JsonPath::builtin("config/newHorizonsPerks")));
		auto magicRules = JsonNode(JsonPath::builtin("config/newHorizonsMagic"));
		magicRules["physicalDamageReductionCapPercent"].Integer() = 12;
		loaded->overrideGameSetting(EGameSettings::MAGIC_NEW_HORIZONS, std::move(magicRules));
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

	void selectAdvancedCommandPerk(CGHeroInstance * hero, const std::string & advancedPerk)
	{
		const int decoded = SecondarySkill::decode(commandSkill);
		ASSERT_GE(decoded, 0);
		const auto skill = SecondarySkill(decoded);
		hero->setSecSkillLevel(skill, MasteryLevel::BASIC, ChangeValueMode::ABSOLUTE);
		EXPECT_FALSE(offerContains(hero, advancedPerk))
			<< "An Advanced Command perk is unavailable at Basic Command";
		acceptPerk(hero, basicCommandPerk);
		hero->setSecSkillLevel(skill, MasteryLevel::ADVANCED, ChangeValueMode::ABSOLUTE);
		ASSERT_TRUE(offerContains(hero, advancedPerk));
		acceptPerk(hero, advancedPerk);
	}

	void clearStartingUnits()
	{
		BattleUnitsChanged changes;
		changes.battleID = BattleID(0);
		for(const auto * unit : battle()->battleGetAllUnits(false))
			changes.changedStacks.emplace_back(unit->unitId(), UnitChanges::EOperation::REMOVE);
		gameHandler->sendAndApply(changes);
	}

	void beginWith(CStack * activeStack)
	{
		beginCombat();
		BattleSetActiveStack active;
		active.battleID = BattleID(0);
		active.stack = activeStack->unitId();
		active.reason = BattleUnitTurnReason::TURN_QUEUE;
		gameHandler->sendAndApply(active);
		ASSERT_EQ(battle()->battleActiveUnit(), activeStack);
	}

	void startPairedGame(bool bothSides = false)
	{
		pairedOrders = true;
		ASSERT_NO_FATAL_FAILURE(startGame());
		const SecondarySkill mandate(SecondarySkill::decode("new-horizons:divineMandate"));
		ASSERT_TRUE(mandate.hasValue());
		attackerSideHero->setSecSkillLevel(mandate, MasteryLevel::BASIC, ChangeValueMode::ABSOLUTE);
		if(bothSides)
			defenderSideHero->setSecSkillLevel(mandate, MasteryLevel::BASIC, ChangeValueMode::ABSOLUTE);
	}

	void grantOrderAllowance(BattleSide side)
	{
		// The fixture starts with a typed grant. Only an active paired Mandate
		// can supply that Order today, and its selected grant ID must match.
		using Ledger = HeroActionAllowanceState;
		const auto status = battle()->battleGetDivineMandateStatus(side);
		ASSERT_TRUE(status.active);
		ASSERT_FALSE(status.pendingFollowup);
		const auto id = battle()->getSide(side).heroActionAllowances.grantAllowance(
			Ledger::AllowanceKind::ORDER, Ledger::GrantSource::DIVINE_MANDATE, battle()->getRound());
		const auto selected = battle()->battleGetOrderActionAllowance(side);
		ASSERT_TRUE(selected);
		ASSERT_EQ(selected->grantId, id);
		ASSERT_EQ(selected->source, Ledger::GrantSource::DIVINE_MANDATE);
	}

	bool issue(BattleSide side, HeroCommand command)
	{
		return gameHandler->battles->makePlayerBattleAction(BattleID(0), battle()->sideToPlayer(side),
			BattleAction::makeHeroCommand(side, command));
	}

	bool issueTargeted(BattleSide side, HeroCommand command, const CStack * target)
	{
		return gameHandler->battles->makePlayerBattleAction(BattleID(0), battle()->sideToPlayer(side),
			BattleAction::makeTargetedHeroCommand(side, command, target->unitId()));
	}

	int expectedNegativeMorale() const
	{
		const auto limits = newHorizonsMagic::moraleLimits(battle()->getMagicRules());
		EXPECT_TRUE(limits);
		if(limits)
			EXPECT_EQ(limits->first, -10);
		return -10;
	}

	void giveNegativeMorale(CStack * stack)
	{
		stack->addNewBonus(std::make_shared<Bonus>(BonusDuration::PERMANENT,
			BonusType::MORALE, BonusSource::OTHER, -100, BonusSourceID()));
	}

	BattleHeroOrderStateChanged orderStatePacket(BattleSide side, std::vector<HeroOrderState> states) const
	{
		BattleHeroOrderStateChanged packet;
		packet.battleID = BattleID(0);
		packet.side = side;
		packet.states = std::move(states);
		if(!packet.states->empty())
			packet.state = packet.states->back();
		return packet;
	}
};
}

TEST_F(NewHorizonsMultipleOrdersTest, AdvancedCommandPerksRequireTheirLegalRankOffers)
{
	startGame();
	selectAdvancedCommandPerk(attackerSideHero, commandingPresencePerk);
	const int decoded = SecondarySkill::decode(commandSkill);
	ASSERT_GE(decoded, 0);
	EXPECT_EQ(attackerSideHero->getSecSkillLevel(SecondarySkill(decoded)), MasteryLevel::ADVANCED);
	EXPECT_TRUE(attackerSideHero->hasActivePerk(commandSkill, basicCommandPerk));
	EXPECT_TRUE(attackerSideHero->hasActivePerk(commandSkill, commandingPresencePerk));
}

TEST_F(NewHorizonsMultipleOrdersTest, ExistingOrderAllowanceEnablesADistinctSecondOrderButNotARepeat)
{
	ASSERT_NO_FATAL_FAILURE(startPairedGame());
	selectAdvancedCommandPerk(attackerSideHero, commandingPresencePerk);
	startBattle();
	clearStartingUnits();
	auto * friendly = addStack(BattleSide::ATTACKER, creatureByName("core:angel"), BattleHex(70), 100);
	auto * enemy = addStack(BattleSide::DEFENDER, creatureByName("core:pikeman"), BattleHex(71), 100);
	ASSERT_NE(enemy, nullptr);
	beginWith(friendly);

	ASSERT_NO_FATAL_FAILURE(grantOrderAllowance(BattleSide::ATTACKER));
	const auto before = battle()->getHeroActionAllowances(BattleSide::ATTACKER).remainingCounts(battle()->getRound());
	ASSERT_EQ(before.heroActions, 1u);
	ASSERT_EQ(before.orderActions, 1u);
	ASSERT_TRUE(issue(BattleSide::ATTACKER, HeroCommand::PRESS_THE_ATTACK));
	const auto afterFirst = battle()->getHeroActionAllowances(BattleSide::ATTACKER).remainingCounts(battle()->getRound());
	EXPECT_EQ(afterFirst.heroActions, 1u);
	EXPECT_EQ(afterFirst.orderActions, 0u);

	EXPECT_FALSE(issue(BattleSide::ATTACKER, HeroCommand::PRESS_THE_ATTACK))
		<< "The still-unspent flexible Hero allowance cannot reissue an already active Order";
	EXPECT_EQ(battle()->getHeroActionAllowances(BattleSide::ATTACKER).remainingCounts(battle()->getRound()), afterFirst);
	EXPECT_EQ(battle()->battleGetHeroOrderStates(BattleSide::ATTACKER).size(), 1u);

	ASSERT_TRUE(issueTargeted(BattleSide::ATTACKER, HeroCommand::FOCUS_FIRE, enemy));
	const auto orders = battle()->battleGetHeroOrderStates(BattleSide::ATTACKER);
	ASSERT_EQ(orders.size(), 2u) << "An Order leaves the stance in force";
	EXPECT_EQ(orders[0].command, HeroCommand::PRESS_THE_ATTACK);
	EXPECT_EQ(orders[1].command, HeroCommand::FOCUS_FIRE);
	EXPECT_EQ(battle()->battleGetActiveOrder(BattleSide::ATTACKER), HeroCommand::FOCUS_FIRE);
	EXPECT_EQ(battle()->battleGetHeroOrderState(BattleSide::ATTACKER, HeroCommand::PRESS_THE_ATTACK), orders[0]);
	EXPECT_EQ(battle()->battleGetHeroOrderState(BattleSide::ATTACKER, HeroCommand::FOCUS_FIRE), orders[1]);
	const auto afterSecond = battle()->getHeroActionAllowances(BattleSide::ATTACKER).remainingCounts(battle()->getRound());
	EXPECT_EQ(afterSecond.heroActions, 0u);
	EXPECT_EQ(afterSecond.orderActions, 0u);
}


TEST_F(NewHorizonsMultipleOrdersTest, AStanceAndAnOrderAddTheirDamage)
{
	ASSERT_NO_FATAL_FAILURE(startPairedGame());
	startBattle();
	clearStartingUnits();
	auto * attacker = addStack(BattleSide::ATTACKER, creatureByName("core:angel"), BattleHex(70), 100);
	// The same creature: a difference of Attack and Defense would add to the same bonus.
	auto * defender = addStack(BattleSide::DEFENDER, creatureByName("core:angel"), BattleHex(71), 100);
	ASSERT_NE(defender, nullptr);
	beginWith(attacker);
	const BattleAttackInfo attackInfo(attacker, defender, 0, false);
	const auto base = battle()->calculateDmgRange(attackInfo).damageBeforeDefense.max;
	ASSERT_GT(base, 0);

	ASSERT_NO_FATAL_FAILURE(grantOrderAllowance(BattleSide::ATTACKER));
	ASSERT_TRUE(issueTargeted(BattleSide::ATTACKER, HeroCommand::FOCUS_FIRE, defender));
	const auto focusOnly = battle()->calculateDmgRange(attackInfo);
	EXPECT_THAT(focusOnly.attackerOrderCauses, ::testing::ElementsAre(HeroCommand::FOCUS_FIRE));
	EXPECT_GT(focusOnly.damageBeforeDefense.max, base);
	ASSERT_TRUE(issue(BattleSide::ATTACKER, HeroCommand::PRESS_THE_ATTACK));
	const auto both = battle()->calculateDmgRange(attackInfo);
	EXPECT_THAT(both.attackerOrderCauses,
		::testing::UnorderedElementsAre(HeroCommand::FOCUS_FIRE, HeroCommand::PRESS_THE_ATTACK));
	const auto values = battle()->battleGetCommandValues(BattleSide::ATTACKER, HeroCommand::PRESS_THE_ATTACK);
	ASSERT_TRUE(values);
	EXPECT_NEAR(both.damageBeforeDefense.max - focusOnly.damageBeforeDefense.max, base * values->percent / 100.0, 2.0)
		<< "Both add to the same bonus instead of one replacing the other";
}

TEST_F(NewHorizonsMultipleOrdersTest, CurrentSavePreservesTheCollection)
{
	ASSERT_NO_FATAL_FAILURE(startPairedGame());
	startBattle();
	clearStartingUnits();
	auto * friendly = addStack(BattleSide::ATTACKER, creatureByName("core:angel"), BattleHex(70), 100);
	auto * enemy = addStack(BattleSide::DEFENDER, creatureByName("core:pikeman"), BattleHex(71), 100);
	beginWith(friendly);
	ASSERT_NO_FATAL_FAILURE(grantOrderAllowance(BattleSide::ATTACKER));
	ASSERT_TRUE(issue(BattleSide::ATTACKER, HeroCommand::PRESS_THE_ATTACK));
	ASSERT_TRUE(issueTargeted(BattleSide::ATTACKER, HeroCommand::FOCUS_FIRE, enemy));
	const auto original = battle()->battleGetHeroOrderStates(BattleSide::ATTACKER);
	ASSERT_EQ(original.size(), 2u);

	const auto restored = CMemorySerializer::deepCopy(*battle(), gameState().get());
	ASSERT_NE(restored, nullptr);
	EXPECT_EQ(restored->battleGetHeroOrderStates(BattleSide::ATTACKER), original);
	EXPECT_EQ(restored->battleGetActiveOrder(BattleSide::ATTACKER), HeroCommand::FOCUS_FIRE);
	EXPECT_EQ(restored->battleGetStance(BattleSide::ATTACKER), HeroCommand::PRESS_THE_ATTACK);
}

TEST(NewHorizonsMultipleOrdersLegacyMigrationTest, OlderSingletonProjectionLoadsIntoTheCollection)
{
	HeroOrderState charge;
	charge.command = HeroCommand::PRESS_THE_ATTACK;
	charge.issuedRound = 1;
	SideInBattle original(nullptr);
	original.activeOrder = HeroCommand::PRESS_THE_ATTACK;
	original.upsertOrder(charge);

	CMemorySerializer older;
	older.oser.version = ESerializationVersion::NEW_HORIZONS_BLOOD_SCENT;
	older.iser.version = ESerializationVersion::NEW_HORIZONS_BLOOD_SCENT;
	ASSERT_NO_THROW(older.oser & original);
	SideInBattle restored(nullptr);
	ASSERT_NO_THROW(older.iser & restored);
	ASSERT_EQ(restored.orderStates.size(), 1u);
	EXPECT_EQ(restored.orderStates.front(), charge);
	EXPECT_EQ(restored.lastOrder(), charge);
}

TEST_F(NewHorizonsMultipleOrdersTest, PresenceHoldsUnderAStanceAndAnOrderAndInvalidPacketsAreRejected)
{
	ASSERT_NO_FATAL_FAILURE(startPairedGame());
	selectAdvancedCommandPerk(attackerSideHero, commandingPresencePerk);
	startBattle();
	clearStartingUnits();
	auto * held = addStack(BattleSide::ATTACKER, creatureByName("core:angel"), BattleHex(70), 100);
	auto * enemy = addStack(BattleSide::DEFENDER, creatureByName("core:pikeman"), BattleHex(71), 100);
	ASSERT_NE(enemy, nullptr);
	beginWith(held);
	giveNegativeMorale(held);
	ASSERT_EQ(battle()->battleGetMorale(held), expectedNegativeMorale());

	ASSERT_NO_FATAL_FAILURE(grantOrderAllowance(BattleSide::ATTACKER));
	ASSERT_TRUE(issueTargeted(BattleSide::ATTACKER, HeroCommand::FEINT, held));
	ASSERT_TRUE(issue(BattleSide::ATTACKER, HeroCommand::HOLD_THE_LINE));
	auto orders = battle()->battleGetHeroOrderStates(BattleSide::ATTACKER);
	ASSERT_EQ(orders.size(), 2u);
	ASSERT_EQ(orders[0].command, HeroCommand::FEINT);
	ASSERT_EQ(orders[1].command, HeroCommand::HOLD_THE_LINE);
	EXPECT_EQ(battle()->battleGetMorale(held), 0);

	const auto allowancesBeforeInvalidUpdates = battle()->getHeroActionAllowances(BattleSide::ATTACKER);
	const auto activeOrderBeforeInvalidUpdates = battle()->battleGetActiveOrder(BattleSide::ATTACKER);
	auto droppedSibling = orderStatePacket(BattleSide::ATTACKER, {orders.back()});
	EXPECT_THROW(gameHandler->sendAndApply(droppedSibling), std::runtime_error)
		<< "A same-command update may not silently remove the issued Feint sibling";
	EXPECT_EQ(battle()->battleGetHeroOrderStates(BattleSide::ATTACKER), orders);
	EXPECT_EQ(battle()->getHeroActionAllowances(BattleSide::ATTACKER), allowancesBeforeInvalidUpdates);
	EXPECT_EQ(battle()->battleGetActiveOrder(BattleSide::ATTACKER), activeOrderBeforeInvalidUpdates);
	EXPECT_EQ(battle()->battleGetMorale(held), 0);

	auto changedAnchor = orders;
	auto hold = std::ranges::find(changedAnchor, HeroCommand::HOLD_THE_LINE, &HeroOrderState::command);
	ASSERT_NE(hold, changedAnchor.end());
	ASSERT_FALSE(hold->anchors.empty());
	hold->anchors.front().unitId = 123456789u; // valid wire ID, but no such issued recipient exists
	auto forgedAnchorUpdate = orderStatePacket(BattleSide::ATTACKER, changedAnchor);
	EXPECT_THROW(gameHandler->sendAndApply(forgedAnchorUpdate), std::runtime_error)
		<< "An active Order snapshot cannot replace its issued Hold anchor";
	EXPECT_EQ(battle()->battleGetHeroOrderStates(BattleSide::ATTACKER), orders);
	EXPECT_EQ(battle()->getHeroActionAllowances(BattleSide::ATTACKER), allowancesBeforeInvalidUpdates);
	EXPECT_EQ(battle()->battleGetActiveOrder(BattleSide::ATTACKER), activeOrderBeforeInvalidUpdates);
	EXPECT_EQ(battle()->battleGetMorale(held), 0);
}
