/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
// Survival of the Fittest, an Expert perk of Handling of Hazardous Beasts: after a victory a
// fifth of each Fortress creature type's fallen, rounded down per type, return to that type's
// stacks, the largest remaining loss first; it adds to Mending and never exceeds the losses.
#include "StdInc.h"
#include "CastleSpecialtyFixture.h"
#include "../../../lib/battle/BeastAbility.h"
#include "../../../lib/entities/hero/NewHorizonsFortressAdventureSpecialties.h"
#include "../../../server/battles/BattleResultProcessor.h"

namespace
{
class NewHorizonsSurvivalOfTheFittestTest : public CastleSpecialtyTest
{
protected:
	void fittest(const char * hero)
	{
		ASSERT_NO_FATAL_FAILURE(specialist(hero, 1, false));
		attackerSideHero->addNewBonus(std::make_shared<Bonus>(BonusDuration::PERMANENT, BonusType::BEAST_ABILITY,
			BonusSource::SECONDARY_SKILL, 100, BonusSourceID(),
			beastAbility::subtypeFor(beastAbility::Ability::SURVIVAL_OF_THE_FITTEST)));
	}

	CStack * troop(SlotID slot)
	{
		for(auto * stack : battle()->getStacksIf([](const CStack *) { return true; }))
			if(stack->unitSide() == BattleSide::ATTACKER && stack->unitSlot() == slot)
				return const_cast<CStack *>(stack);
		return nullptr;
	}

	static int count(const CasualtiesAfterBattle & casualties, SlotID slot)
	{
		for(const auto & [location, amount] : casualties.newStackCounts)
			if(location.slot == slot)
				return amount;
		return -1;
	}
};
}

TEST_F(NewHorizonsSurvivalOfTheFittestTest, AFifthOfEachTypesFallenReturnsRoundedDownPerTypeLargestLossFirst)
{
	ASSERT_NO_FATAL_FAILURE(fittest("core:wystan"));
	const auto gnoll = creatureByName("core:gnoll");
	const auto lizard = creatureByName("core:lizardman");
	const auto pikeman = creatureByName("core:pikeman");
	using newHorizonsHeroes::FallenStack;
	// Gnolls: 7 + 11 fallen = 18, so 3 return, to the 11-loss stack first.
	const std::vector<FallenStack> stacks{{gnoll, 10, 3, 0}, {gnoll, 20, 9, 0}, {lizard, 4, 0, 0}, {pikeman, 50, 0, 0}};
	EXPECT_EQ(newHorizonsHeroes::survivalOfTheFittestRestored(attackerSideHero, stacks), (std::vector<int>{0, 3, 0, 0}))
		<< "4 Lizardmen fallen round down to none; Pikemen are not Fortress creatures";
	// Mending's share counts first; the two never give back more than was lost.
	const std::vector<FallenStack> mended{{gnoll, 10, 0, 9}, {gnoll, 10, 0, 0}};
	EXPECT_EQ(newHorizonsHeroes::survivalOfTheFittestRestored(attackerSideHero, mended), (std::vector<int>{0, 4}));
	const std::vector<FallenStack> nearlyAll{{gnoll, 10, 0, 9}};
	EXPECT_EQ(newHorizonsHeroes::survivalOfTheFittestRestored(attackerSideHero, nearlyAll), (std::vector<int>{1}));
	EXPECT_EQ(newHorizonsHeroes::survivalOfTheFittestRestored(nullptr, stacks), (std::vector<int>(4, 0)));
}

TEST_F(NewHorizonsSurvivalOfTheFittestTest, AVictoryRestoresAWipedStackAndADefeatNothing)
{
	ASSERT_NO_FATAL_FAILURE(fittest("core:wystan"));
	attackerSideHero->clearSlots();
	const auto gnoll = creatureByName("core:gnoll");
	ASSERT_TRUE(attackerSideHero->setCreature(SlotID(0), gnoll, 10));
	ASSERT_TRUE(attackerSideHero->setCreature(SlotID(1), gnoll, 40));
	ASSERT_NO_FATAL_FAILURE(startBattle());
	auto * wiped = troop(SlotID(0));
	auto * hurt = troop(SlotID(1));
	ASSERT_TRUE(wiped && hurt);
	int64_t all = wiped->getAvailableHealth();
	wiped->damage(all);
	injure(hurt, 30LL * hurt->getMaxHealth());
	ASSERT_FALSE(wiped->alive());
	CasualtiesAfterBattle defeat(*battle(), BattleSide::ATTACKER, false);
	CasualtiesAfterBattle victory(*battle(), BattleSide::ATTACKER, true);
	EXPECT_EQ(count(defeat, SlotID(0)), 0);
	EXPECT_EQ(count(defeat, SlotID(1)), 30);
	// 20 fallen: 4 return, first to either stack with 10 lost - both lost 10, the first in order.
	EXPECT_EQ(count(victory, SlotID(0)), 4) << "the wiped stack lives on";
	EXPECT_EQ(count(victory, SlotID(1)), 30);
}
