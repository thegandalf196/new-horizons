/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
// Cannibalism, a Basic ability of Handling of Hazardous Beasts (Gnolls and Gnoll Marauders):
// organic creatures dying next to the Gnolls feed them 15% of their maximum Health, digested
// at the Gnolls' next activation up to their battle-start count. Frenzied Appetite: 22.5%.
#include "StdInc.h"
#include "CastleSpecialtyFixture.h"
#include "../../../lib/CStack.h"
#include "../../../lib/battle/BeastAbility.h"
#include "../../../lib/battle/CUnitState.h"
#include "../../../lib/battle/NewHorizonsBeasts.h"
#include "../../../lib/battle/UnitShieldState.h"
#include "../../../lib/battle/resistance/DamageClassification.h"
#include "../../../server/battles/BattleActivationEffects.h"

namespace
{
const std::string BEASTS = "new-horizons:bulwarkOfTheMire";

class NewHorizonsCannibalismTest : public CastleSpecialtyTest
{
protected:
	void arena(int rank)
	{
		ASSERT_NO_FATAL_FAILURE(specialist("core:wystan", 1, false));
		ASSERT_NO_FATAL_FAILURE(emptyField());
		attackerSideHero->setSecSkillLevel(SecondarySkill(SecondarySkill::decode(BEASTS)), rank, ChangeValueMode::ABSOLUTE);
	}

	/// Kills `creatures` whole creatures of a stack whose top creature is unhurt.
	void kill(CStack * victim, int creatures)
	{
		BattleStackAttacked hit;
		hit.attackerID = victim->unitId();
		hit.stackAttacked = victim->unitId();
		hit.damageAmount = static_cast<int64_t>(creatures) * victim->getMaxHealth();
		const battle::DamageContext context{battle::DamageClass::UNCLASSIFIED, battle::DamageOrigin::OTHER};
		CStack::prepareAttacked(hit, gameHandler->getRandomGenerator(), victim->acquireState(),
			battle::DamageKind::UNCLASSIFIED, false, false, battle::DamageProvenance::OTHER, nullptr, &context);
		StacksInjured injury;
		injury.battleID = battle()->getBattle()->getBattleID();
		injury.stacks.push_back(hit);
		gameHandler->sendAndApply(injury);
	}

	void activate(const CStack * unit)
	{
		battleActivationEffects::apply(gameHandler.get(), *battle(), unit, BattleUnitTurnReason::TURN_QUEUE);
	}

	bool logged(const std::string & text) const
	{
		return std::any_of(server.battleLogLines.begin(), server.battleLogLines.end(),
			[&text](const std::string & line) { return line.find(text) != std::string::npos; });
	}
};
}

TEST_F(NewHorizonsCannibalismTest, AdjacentFriendAndFoeDeathsFeedTheGnollsAtTheirNextActivation)
{
	ASSERT_NO_FATAL_FAILURE(arena(1));
	auto * gnolls = place(BattleSide::ATTACKER, "core:gnoll", BattleHex(5, 5), 30, 100);
	auto * friends = place(BattleSide::ATTACKER, "core:pikeman", BattleHex(5, 4), 50, 90);
	auto * foes = place(BattleSide::DEFENDER, "core:pikeman", BattleHex(6, 5), 50, 80);
	auto * far = place(BattleSide::DEFENDER, "core:pikeman", BattleHex(12, 9), 50, 70);
	ASSERT_TRUE(gnolls && friends && foes && far);
	ASSERT_TRUE(beastAbility::has(*gnolls, beastAbility::Ability::CANNIBALISM));
	ASSERT_NO_FATAL_FAILURE(beginCombat());
	ASSERT_NO_FATAL_FAILURE(kill(gnolls, 10));
	EXPECT_EQ(hazardousBeasts::feast(*gnolls), 0) << "the Gnolls do not eat their own";
	const int64_t pikemanHealth = friends->getMaxHealth();
	ASSERT_NO_FATAL_FAILURE(kill(friends, 4));
	ASSERT_NO_FATAL_FAILURE(kill(foes, 6));
	ASSERT_NO_FATAL_FAILURE(kill(far, 20));
	EXPECT_EQ(hazardousBeasts::feast(*gnolls), 10 * pikemanHealth * 150) << "15% of each fallen neighbour";

	const auto before = gnolls->getAvailableHealth();
	ASSERT_NO_FATAL_FAILURE(activate(gnolls));
	EXPECT_EQ(gnolls->getAvailableHealth() - before, 10 * pikemanHealth * 150 / 1000);
	EXPECT_EQ(hazardousBeasts::feast(*gnolls), 0) << "digested once";
	EXPECT_TRUE(logged("Cannibalism: "));
	const auto after = gnolls->getAvailableHealth();
	ASSERT_NO_FATAL_FAILURE(activate(gnolls));
	EXPECT_EQ(gnolls->getAvailableHealth(), after);
}

TEST_F(NewHorizonsCannibalismTest, TheUndeadFeedNobodyAndTheBattleStartCountCaps)
{
	ASSERT_NO_FATAL_FAILURE(arena(1));
	auto * gnolls = place(BattleSide::ATTACKER, "core:gnoll", BattleHex(5, 5), 4, 100);
	auto * skeletons = place(BattleSide::DEFENDER, "core:skeleton", BattleHex(6, 5), 50, 80);
	auto * ogres = place(BattleSide::DEFENDER, "core:ogre", BattleHex(5, 6), 100, 70);
	ASSERT_TRUE(gnolls && skeletons && ogres);
	ASSERT_NO_FATAL_FAILURE(beginCombat());
	ASSERT_NO_FATAL_FAILURE(kill(skeletons, 30));
	EXPECT_EQ(hazardousBeasts::feast(*gnolls), 0) << "the undead are not organic";
	ASSERT_NO_FATAL_FAILURE(kill(gnolls, 2));
	ASSERT_NO_FATAL_FAILURE(kill(ogres, 50));
	ASSERT_GT(hazardousBeasts::feast(*gnolls) / 1000, 2 * gnolls->getMaxHealth());
	ASSERT_NO_FATAL_FAILURE(activate(gnolls));
	EXPECT_EQ(gnolls->getCount(), 4) << "no more Gnolls than the battle began with";
	EXPECT_EQ(gnolls->getAvailableHealth(), 4 * gnolls->getMaxHealth());
	EXPECT_EQ(hazardousBeasts::feast(*gnolls), 0) << "the rest is lost";
}

TEST_F(NewHorizonsCannibalismTest, CannibalismNeedsTheSkillAndFrenziedAppetiteEatsHalfAgainAsMuch)
{
	ASSERT_NO_FATAL_FAILURE(arena(0));
	auto * gnolls = place(BattleSide::ATTACKER, "core:gnoll", BattleHex(5, 5), 30, 100);
	auto * foes = place(BattleSide::DEFENDER, "core:pikeman", BattleHex(6, 5), 50, 80);
	ASSERT_TRUE(gnolls && foes);
	EXPECT_FALSE(beastAbility::has(*gnolls, beastAbility::Ability::CANNIBALISM));
	EXPECT_EQ(hazardousBeasts::feastShare(*gnolls, *foes, 10), 0);
	ASSERT_NO_FATAL_FAILURE(selectPerk(attackerSideHero, BEASTS, BEASTS + ".healthySpecimens", MasteryLevel::BASIC));
	ASSERT_NO_FATAL_FAILURE(selectPerk(attackerSideHero, BEASTS, BEASTS + ".frenziedAppetite", MasteryLevel::ADVANCED));
	EXPECT_EQ(beastAbility::potency(*gnolls, beastAbility::Ability::CANNIBALISM), 150);
	EXPECT_EQ(hazardousBeasts::feastShare(*gnolls, *foes, 10), 10 * static_cast<int64_t>(foes->getMaxHealth()) * 225);
}

TEST_F(NewHorizonsCannibalismTest, APolymorphedGnollStackDigestsItsFeastOnlyOnce)
{
	ASSERT_NO_FATAL_FAILURE(arena(1));
	auto * gnolls = place(BattleSide::ATTACKER, "core:gnoll", BattleHex(5, 5), 30, 100);
	auto * foes = place(BattleSide::DEFENDER, "core:pikeman", BattleHex(6, 5), 50, 80);
	ASSERT_TRUE(gnolls && foes);
	ASSERT_NO_FATAL_FAILURE(beginCombat());
	ASSERT_NO_FATAL_FAILURE(kill(gnolls, 10));
	ASSERT_NO_FATAL_FAILURE(kill(foes, 6));
	ASSERT_GT(hazardousBeasts::feast(*gnolls), 0);

	// A battle form changes the stack's creature, which the feast record must not depend on.
	auto state = gnolls->acquireState();
	state->beginBattleForm(creatureByName("core:gnollMarauder"), 2);
	BattleUnitsChanged change;
	change.battleID = battle()->getBattle()->getBattleID();
	change.changedStacks.emplace_back(gnolls->unitId(), UnitChanges::EOperation::UPDATE);
	change.changedStacks.back().data = state->save();
	gameHandler->sendAndApply(change);
	ASSERT_TRUE(gnolls->creatureId() != creatureByName("core:gnoll"));
	ASSERT_TRUE(beastAbility::has(*gnolls, beastAbility::Ability::CANNIBALISM));

	ASSERT_NO_FATAL_FAILURE(activate(gnolls));
	EXPECT_EQ(hazardousBeasts::feast(*gnolls), 0) << "the feast is spent";
	const auto after = gnolls->getAvailableHealth();
	ASSERT_NO_FATAL_FAILURE(activate(gnolls));
	EXPECT_EQ(gnolls->getAvailableHealth(), after) << "and not digested again";
}
