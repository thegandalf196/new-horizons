/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "HeroCommandFixture.h"
#include "../../../lib/battle/NewHorizonsArchery.h"
#include "../../../lib/battle/NewHorizonsOpportunityAttack.h"
#include "../../../lib/battle/NewHorizonsShroud.h"
#include "../../../lib/battle/NewHorizonsStun.h"
#include "../../../lib/battle/ReachabilityInfo.h"
#include "../../../lib/battle/engagement/Engagement.h"
#include "../../../lib/json/JsonNode.h"
#include "../../../lib/serializer/CMemorySerializer.h"

namespace
{
class NewHorizonsOpportunityAttackTest : public HeroCommandFixture
{
protected:
	void clearStacks()
	{
		BattleUnitsChanged pack;
		pack.battleID = BattleID(0);
		for(const auto * unit : battle()->battleGetAllUnits(false))
			pack.changedStacks.emplace_back(unit->unitId(), UnitChanges::EOperation::REMOVE);
		if(!pack.changedStacks.empty())
			gameHandler->sendAndApply(pack);
	}

	CStack * place(BattleSide side, const char * key, BattleHex hex, int count, int initiative = 100)
	{
		auto * stack = addStack(side, creatureByName(key), hex, count);
		if(!stack) return nullptr;
		stack->addNewBonus(std::make_shared<Bonus>(BonusDuration::PERMANENT, BonusType::NO_MORALE, BonusSource::OTHER, 0, BonusSourceID()));
		stack->addNewBonus(std::make_shared<Bonus>(BonusDuration::PERMANENT, BonusType::NO_LUCK, BonusSource::OTHER, 0, BonusSourceID()));
		stack->addNewBonus(std::make_shared<Bonus>(BonusDuration::PERMANENT, BonusType::STACKS_INITIATIVE_BASE, BonusSource::OTHER, initiative, BonusSourceID()));
		return stack;
	}

	void activate(const CStack * stack)
	{
		battle()->activeStack = stack->unitId();
	}
};
}

TEST_F(NewHorizonsOpportunityAttackTest, LeavingThreatenedHexProvokesOncePerRoundIncludingShootersAndFlyerTakeOff)
{
	startGame();
	startBattle();
	clearStacks();
	beginCombat();

	// Swordsman adjacent to an enemy Archer (shooter still threatens adjacent hexes with Melee Attack).
	auto * mover1 = place(BattleSide::ATTACKER, "core:swordsman", BattleHex(6, 5), 30, 300);
	auto * mover2 = place(BattleSide::ATTACKER, "core:swordsman", BattleHex(7, 4), 30, 250);
	auto * flyer = place(BattleSide::ATTACKER, "core:griffin", BattleHex(7, 6), 30, 200);
	auto * archer = place(BattleSide::DEFENDER, "core:archer", BattleHex(7, 5), 20, 100);
	auto * pike = place(BattleSide::DEFENDER, "core:pikeman", BattleHex(6, 6), 20, 100);
	ASSERT_TRUE(mover1 && mover2 && flyer && archer && pike);

	// 1. Mover1 steps away from Archer (and Pikeman): both strike once; neither consumes retaliation.
	const int64_t m1Before = mover1->getAvailableHealth();
	const int32_t archerRetals = archer->counterAttacks.available();
	activate(mover1);
	ASSERT_TRUE(gameHandler->battles->makePlayerBattleAction(BattleID(0), PlayerColor(0),
		BattleAction::makeMove(mover1, BattleHex(4, 5))));
	EXPECT_LT(mover1->getAvailableHealth(), m1Before);
	EXPECT_EQ(archer->opportunityAttacksUsed, 1);
	EXPECT_EQ(pike->opportunityAttacksUsed, 1);
	EXPECT_EQ(archer->counterAttacks.available(), archerRetals);

	// 2. Mover2 steps away from Archer in the same round: Archer already spent its 1/round strike!
	const int64_t m2Before = mover2->getAvailableHealth();
	activate(mover2);
	ASSERT_TRUE(gameHandler->battles->makePlayerBattleAction(BattleID(0), PlayerColor(0),
		BattleAction::makeMove(mover2, BattleHex(9, 4))));
	EXPECT_EQ(mover2->getAvailableHealth(), m2Before);
	EXPECT_EQ(archer->opportunityAttacksUsed, 1);

	// 3. New round resets opportunityAttacksUsed: flyer take-off from adjacent hex provokes!
	advanceRound();
	EXPECT_EQ(archer->opportunityAttacksUsed, 0);
	const int64_t flyerBefore = flyer->getAvailableHealth();
	activate(flyer);
	ASSERT_TRUE(gameHandler->battles->makePlayerBattleAction(BattleID(0), PlayerColor(0),
		BattleAction::makeMove(flyer, BattleHex(12, 6))));
	EXPECT_LT(flyer->getAvailableHealth(), flyerBefore);
	EXPECT_EQ(archer->opportunityAttacksUsed, 1);
}

TEST_F(NewHorizonsOpportunityAttackTest, CreatureExceptionsMultiStrikesAndDendroidRootStopMover)
{
	startGame();
	startBattle();
	clearStacks();
	beginCombat();

	// Exempt creatures: Wisp, Devil, Harpy Hag, Fire Dragon Fly, Wraith.
	for(const char * exemptKey : {"new-horizons:wisp", "core:devil", "core:harpyHag", "core:fireDragonFly", "core:wraith"})
	{
		auto * unit = place(BattleSide::ATTACKER, exemptKey, BattleHex(6, 5), 10, 300);
		ASSERT_TRUE(unit) << exemptKey;
		EXPECT_TRUE(newHorizonsOpportunityAttack::creatureExempt(*unit)) << exemptKey;
		BattleUnitsChanged rm;
		rm.battleID = BattleID(0);
		rm.changedStacks.emplace_back(unit->unitId(), UnitChanges::EOperation::REMOVE);
		gameHandler->sendAndApply(rm);
	}

	// Extra strike caps: Griffin (2), Cerberus (3), Royal Griffin (unlimited), Chaos Hydra (unlimited).
	auto * griffin = place(BattleSide::DEFENDER, "core:griffin", BattleHex(10, 2), 10, 100);
	auto * cerberus = place(BattleSide::DEFENDER, "core:cerberus", BattleHex(10, 4), 10, 100);
	auto * royalGriffin = place(BattleSide::DEFENDER, "core:royalGriffin", BattleHex(10, 6), 10, 100);
	auto * hydra = place(BattleSide::DEFENDER, "core:chaosHydra", BattleHex(10, 8), 10, 100);
	ASSERT_TRUE(griffin && cerberus && royalGriffin && hydra);
	EXPECT_EQ(newHorizonsOpportunityAttack::maxPerRound(*griffin), 2);
	EXPECT_EQ(newHorizonsOpportunityAttack::maxPerRound(*cerberus), 3);
	EXPECT_GT(newHorizonsOpportunityAttack::maxPerRound(*royalGriffin), 1000);
	EXPECT_GT(newHorizonsOpportunityAttack::maxPerRound(*hydra), 1000);

	// Dendroid Guard roots mover on opportunity strike, stops it at the left hex,
	// and ends the walk in basic Defend (NOT Holding).
	auto * swords = place(BattleSide::ATTACKER, "core:swordsman", BattleHex(5, 5), 30, 300);
	auto * dendroid = place(BattleSide::DEFENDER, "core:dendroidGuard", BattleHex(6, 5), 10, 100);
	ASSERT_TRUE(swords && dendroid);
	const BattleHex startHex = swords->getPosition();
	activate(swords);
	ASSERT_TRUE(gameHandler->battles->makePlayerBattleAction(BattleID(0), PlayerColor(0),
		BattleAction::makeMove(swords, BattleHex(3, 5))));
	EXPECT_TRUE(swords->hasBonusOfType(BonusType::BIND_EFFECT));
	EXPECT_EQ(swords->getPosition(), startHex);
	EXPECT_EQ(dendroid->opportunityAttacksUsed, 1);
	EXPECT_TRUE(swords->defended());
	EXPECT_FALSE(swords->holding());
}

TEST_F(NewHorizonsOpportunityAttackTest, HarpyAutomaticReturnDoesNotProvokeAndStunnedUnitCannotThreaten)
{
	startGame();
	startBattle();
	clearStacks();
	beginCombat();

	// Unupgraded Harpy strikes an enemy and returns automatically: must NOT provoke AoO.
	auto * harpy = place(BattleSide::ATTACKER, "core:harpy", BattleHex(3, 5), 20, 300);
	auto * target = place(BattleSide::DEFENDER, "core:swordsman", BattleHex(8, 5), 30, 100);
	auto * bystander = place(BattleSide::DEFENDER, "core:pikeman", BattleHex(7, 4), 20, 100);
	ASSERT_TRUE(harpy && target && bystander);
	ASSERT_FALSE(newHorizonsOpportunityAttack::creatureExempt(*harpy));
	activate(harpy);
	ASSERT_TRUE(gameHandler->battles->makePlayerBattleAction(BattleID(0), PlayerColor(0),
		BattleAction::makeMeleeAttack(harpy, target->getPosition(), BattleHex(7, 5), true)));
	EXPECT_EQ(harpy->getPosition(), BattleHex(3, 5));
	EXPECT_EQ(bystander->opportunityAttacksUsed, 0);
	EXPECT_EQ(target->opportunityAttacksUsed, 0);

	// Stunned enemy cannot threaten AoOs.
	auto * mover = place(BattleSide::ATTACKER, "core:swordsman", BattleHex(6, 8), 20, 250);
	auto * stunned = place(BattleSide::DEFENDER, "core:swordsman", BattleHex(7, 8), 20, 100);
	ASSERT_TRUE(mover && stunned);
	stunned->addNewBonus(std::make_shared<Bonus>(newHorizonsStun::marker()));
	EXPECT_FALSE(newHorizonsOpportunityAttack::canThreaten(*battle(), *stunned));
	const int64_t before = mover->getAvailableHealth();
	activate(mover);
	ASSERT_TRUE(gameHandler->battles->makePlayerBattleAction(BattleID(0), PlayerColor(0),
		BattleAction::makeMove(mover, BattleHex(4, 8))));
	EXPECT_EQ(mover->getAvailableHealth(), before);
	EXPECT_EQ(stunned->opportunityAttacksUsed, 0);
}

TEST_F(NewHorizonsOpportunityAttackTest, SkirmisherVeiledMovementForecastRefusalAndLuckyBreakRename)
{
	startGame();
	// Train Skirmisher on attacker hero.
	const int archery = SecondarySkill::decode(std::string(newHorizonsArchery::SKILL));
	ASSERT_GE(archery, 0);
	attackerSideHero->setSecSkillLevel(SecondarySkill(archery), MasteryLevel::BASIC, ChangeValueMode::ABSOLUTE);
	attackerSideHero->applyPerkSelection({std::string(newHorizonsArchery::SKILL), std::string(newHorizonsArchery::SKIRMISHER)});

	// Verify Luck perk rename Opportunist -> Lucky Break (ID preserved).
	{
		const JsonNode perksJson(JsonPath::builtin("config/newHorizonsPerks"));
		std::string foundName;
		for(const auto & [skillKey, skillNode] : perksJson["skills"].Struct())
			for(const auto & perkNode : skillNode["perks"].Vector())
				if(perkNode["id"].String() == "new-horizons:luck.opportunist")
					foundName = perkNode["name"].String();
		EXPECT_EQ(foundName, "Lucky Break");
	}

	startBattle();
	clearStacks();
	beginCombat();

	auto * marksman = place(BattleSide::ATTACKER, "core:marksman", BattleHex(6, 5), 20, 300);
	auto * swords = place(BattleSide::ATTACKER, "core:swordsman", BattleHex(6, 7), 20, 250);
	auto * enemy = place(BattleSide::DEFENDER, "core:swordsman", BattleHex(7, 5), 20, 100);
	auto * enemy2 = place(BattleSide::DEFENDER, "core:swordsman", BattleHex(7, 7), 20, 100);
	ASSERT_TRUE(marksman && swords && enemy && enemy2);

	// Skirmisher: shooter moving away does NOT provoke!
	const int64_t mBefore = marksman->getAvailableHealth();
	activate(marksman);
	ASSERT_TRUE(gameHandler->battles->makePlayerBattleAction(BattleID(0), PlayerColor(0),
		BattleAction::makeMove(marksman, BattleHex(4, 5))));
	EXPECT_EQ(marksman->getAvailableHealth(), mBefore);
	EXPECT_EQ(enemy->opportunityAttacksUsed, 0);

	// Forecast refuses an attack approach that leaves a threatened hex.
	const auto desc = battle::engagement::meleeEngagement(*battle(), *swords, *enemy, {BattleHex(6, 6), 1});
	EXPECT_FALSE(desc.supported());
	EXPECT_EQ(desc.unsupported, "an attack of opportunity on the way");
	const auto shown = battle::engagement::estimateMelee(*battle(), [&]
	{
		BattleAttackInfo info(swords, enemy, 1, false);
		info.attackerPos = BattleHex(6, 6);
		return info;
	}());
	EXPECT_TRUE(shown.notForecast);

	// Veiled Movement: does NOT exempt on open-field moves (crossesOccupiedHex == false), DOES when crossing occupied hex.
	const int shroud = SecondarySkill::decode(std::string(newHorizonsShroud::SKILL_ID));
	ASSERT_GE(shroud, 0);
	attackerSideHero->setSecSkillLevel(SecondarySkill(shroud), MasteryLevel::BASIC, ChangeValueMode::ABSOLUTE);
	attackerSideHero->applyPerkSelection({std::string(newHorizonsShroud::SKILL_ID), std::string(newHorizonsShroud::VEILED_MOVEMENT_PERK_ID)});
	EXPECT_FALSE(newHorizonsOpportunityAttack::moverExempt(*battle(), *swords, false));
	EXPECT_TRUE(newHorizonsOpportunityAttack::moverExempt(*battle(), *swords, true));
}

TEST_F(NewHorizonsOpportunityAttackTest, AWideStackWalkingThroughUnitsIsNeverRootedOnTopOfOne)
{
	startGame();
	const int shroud = SecondarySkill::decode(std::string(newHorizonsShroud::SKILL_ID));
	ASSERT_GE(shroud, 0);
	attackerSideHero->setSecSkillLevel(SecondarySkill(shroud), MasteryLevel::BASIC, ChangeValueMode::ABSOLUTE);
	startBattle();
	clearStacks();
	beginCombat();

	// The straight way to the goal leads through the bystander, and the Dendroids touch it from the
	// hex where the cavaliers' front is past the bystander and their back still on it.
	const BattleHex between(5, 5);
	const BattleHex astride(6, 5);
	const BattleHex clear(7, 5);
	const BattleHex goal(9, 5);
	auto * cavaliers = place(BattleSide::ATTACKER, "core:cavalier", BattleHex(4, 5), 30, 300);
	auto * swords = place(BattleSide::ATTACKER, "core:swordsman", between.cloneInDirection(BattleHex::BOTTOM_LEFT), 10, 200);
	auto * bystander = place(BattleSide::DEFENDER, "core:pikeman", between, 200, 100);
	auto * dendroids = place(BattleSide::DEFENDER, "core:dendroidGuard", astride.cloneInDirection(BattleHex::TOP_RIGHT), 3, 100);
	ASSERT_TRUE(cavaliers && swords && bystander && dendroids);
	bystander->addNewBonus(std::make_shared<Bonus>(newHorizonsStun::marker())); // it lets them go
	ASSERT_TRUE(cavaliers->getHexes(astride).contains(between));
	const auto reach = battle()->getReachability(cavaliers);
	ASSERT_EQ(reach.predecessors[clear.toInt()], astride);
	ASSERT_EQ(reach.predecessors[astride.toInt()], between);
	EXPECT_TRUE(newHorizonsOpportunityAttack::sharesFootprint(*battle(), *cavaliers, between));
	EXPECT_TRUE(newHorizonsOpportunityAttack::sharesFootprint(*battle(), *cavaliers, astride));
	EXPECT_FALSE(newHorizonsOpportunityAttack::sharesFootprint(*battle(), *cavaliers, clear));

	activate(cavaliers);
	ASSERT_TRUE(gameHandler->battles->makePlayerBattleAction(BattleID(0), PlayerColor(0),
		BattleAction::makeMove(cavaliers, goal)));
	EXPECT_EQ(dendroids->opportunityAttacksUsed, 1);
	EXPECT_TRUE(cavaliers->hasBonusOfType(BonusType::BIND_EFFECT));
	EXPECT_EQ(cavaliers->getPosition(), clear) << "rooted on the first hex where they stand alone";
	EXPECT_FALSE(cavaliers->getHexes().contains(between));

	// The bystander's hex still names the bystander, so its enemies can attack it.
	EXPECT_EQ(battle()->battleGetStackByPos(between, true), bystander);
	const auto before = bystander->getAvailableHealth();
	activate(swords);
	EXPECT_TRUE(gameHandler->battles->makePlayerBattleAction(BattleID(0), PlayerColor(0),
		BattleAction::makeMeleeAttack(swords, bystander, swords->getPosition())));
	EXPECT_LT(bystander->getAvailableHealth(), before);
}

TEST_F(NewHorizonsOpportunityAttackTest, ForcedDisplacementProvokesAndSerializationRoundTripsAt1211)
{
	startGame();
	startBattle();
	clearStacks();
	beginCombat();

	auto * victim = place(BattleSide::ATTACKER, "core:swordsman", BattleHex(6, 5), 30, 200);
	auto * threatener = place(BattleSide::DEFENDER, "core:swordsman", BattleHex(7, 5), 20, 100);
	ASSERT_TRUE(victim && threatener);

	const int64_t before = victim->getAvailableHealth();
	ASSERT_TRUE(gameHandler->battles->resolveForcedDisplacementSteps(
		BattleID(0), victim->unitId(), BattleHex(4, 5), BattleDisplacementCause::NON_MAGICAL));
	EXPECT_LT(victim->getAvailableHealth(), before);
	EXPECT_EQ(threatener->opportunityAttacksUsed, 1);

	// Serialization round-trip at 1211 and backward load from 1210/1209.
	CMemorySerializer wire;
	wire.oser.version = ESerializationVersion::CURRENT;
	wire.iser.version = ESerializationVersion::CURRENT;
	wire.oser & *threatener;
	CStack loaded1211;
	wire.iser & loaded1211;
	EXPECT_EQ(loaded1211.opportunityAttacksUsed, 1);

	CMemorySerializer legacy;
	legacy.oser.version = ESerializationVersion::NEW_HORIZONS_UNIFIED_ACTIVATION;
	legacy.iser.version = ESerializationVersion::NEW_HORIZONS_UNIFIED_ACTIVATION;
	legacy.oser & *threatener;
	CStack loaded1210;
	legacy.iser & loaded1210;
	EXPECT_EQ(loaded1210.opportunityAttacksUsed, 0);
}
