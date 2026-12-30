/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
// Oviposition, an Advanced ability of Handling of Hazardous Beasts (Wyverns and Wyvern Monarchs):
// Wyverns that Hold lay a clutch; at their next activation max(1, 10% of the stack) Wyverns hatch
// beside them, at most half the battle-start count over the battle. The brood is temporary,
// merges later hatchings and lays no eggs. Prolific Brood: 15% and 75%.
#include "StdInc.h"
#include "CastleSpecialtyFixture.h"
#include "../../../lib/CStack.h"
#include "../../../lib/battle/BeastAbility.h"
#include "../../../lib/battle/NewHorizonsBeasts.h"
#include "../../../server/battles/BattleActivationEffects.h"
#include "../../../server/battles/BattleBeastEffects.h"
#include "../../../client/windows/BeastStatusPresentation.h"

namespace newHorizonsOvipositionTest
{

namespace
{
const std::string BEASTS = "new-horizons:bulwarkOfTheMire";

class NewHorizonsOvipositionTest : public CastleSpecialtyTest
{
protected:
	void arena(int rank)
	{
		ASSERT_NO_FATAL_FAILURE(specialist("core:wystan", 1, false));
		ASSERT_NO_FATAL_FAILURE(emptyField());
		attackerSideHero->setSecSkillLevel(SecondarySkill(SecondarySkill::decode(BEASTS)), rank, ChangeValueMode::ABSOLUTE);
	}

	void activate(const CStack * unit)
	{
		battleActivationEffects::apply(gameHandler.get(), *battle(), unit, BattleUnitTurnReason::TURN_QUEUE);
	}

	void hold(const CStack * unit)
	{
		battleBeastEffects::onHold(*gameHandler, *battle(), *unit);
	}

	const battle::Unit * brood(const CStack * parent) const
	{
		for(const auto * unit : battle()->battleGetAllUnits(false))
			if(const auto from = hazardousBeasts::broodKey(*unit, beastAbility::Ability::OVIPOSITION_BROOD); from && *from == parent->unitId() && unit->alive())
				return unit;
		return nullptr;
	}

	bool adjacent(const battle::Unit * one, const battle::Unit * other) const
	{
		for(const auto & hex : other->getSurroundingHexes())
			if(one->coversPos(hex))
				return true;
		return false;
	}
};
}

TEST_F(NewHorizonsOvipositionTest, HoldingWyvernsHatchATemporaryBroodBesideThemAtTheirNextActivation)
{
	ASSERT_NO_FATAL_FAILURE(arena(2));
	auto * wyverns = place(BattleSide::ATTACKER, "core:wyvern", BattleHex(5, 5), 20, 100);
	auto * enemy = place(BattleSide::DEFENDER, "core:pikeman", BattleHex(14, 9), 10, 10);
	ASSERT_TRUE(wyverns && enemy);
	ASSERT_TRUE(beastAbility::has(*wyverns, beastAbility::Ability::OVIPOSITION));
	ASSERT_NO_FATAL_FAILURE(beginCombat());
	ASSERT_EQ(battle()->battleActiveUnit(), wyverns);
	ASSERT_TRUE(submit(BattleAction::makeDefend(wyverns)));
	EXPECT_TRUE(hazardousBeasts::clutchPending(*wyverns)) << "Holding lays the clutch";
	EXPECT_EQ(brood(wyverns), nullptr) << "nothing hatches before the next activation";

	ASSERT_NO_FATAL_FAILURE(activate(wyverns));
	const auto * hatched = brood(wyverns);
	ASSERT_NE(hatched, nullptr);
	EXPECT_EQ(hatched->getCount(), 2) << "10% of 20";
	EXPECT_EQ(hatched->creatureId(), wyverns->creatureId());
	EXPECT_EQ(hatched->unitSide(), wyverns->unitSide());
	EXPECT_TRUE(adjacent(hatched, wyverns)) << "in a free hex next to the parents";
	EXPECT_TRUE(hatched->acquireState()->summoned) << "temporary, it leaves with the battle";
	EXPECT_FALSE(hazardousBeasts::laysEggs(*hatched)) << "the brood lays no eggs";
	EXPECT_FALSE(hazardousBeasts::clutchPending(*wyverns));
	EXPECT_EQ(hazardousBeasts::hatched(*wyverns), 2);
	EXPECT_EQ(wyverns->getCount(), 20);
}

TEST_F(NewHorizonsOvipositionTest, LaterClutchesJoinTheBroodUpToHalfTheStartingCount)
{
	ASSERT_NO_FATAL_FAILURE(arena(2));
	auto * wyverns = place(BattleSide::ATTACKER, "core:wyvern", BattleHex(5, 5), 20, 100);
	auto * enemy = place(BattleSide::DEFENDER, "core:pikeman", BattleHex(14, 9), 10, 10);
	ASSERT_TRUE(wyverns && enemy);
	ASSERT_NO_FATAL_FAILURE(beginCombat());
	const auto ability = wyverns->getBonus(Selector::typeSubtype(BonusType::BEAST_ABILITY,
		beastAbility::subtypeFor(beastAbility::Ability::OVIPOSITION)));
	ASSERT_TRUE(ability);
	EXPECT_EQ(beastStatusPresentation::abilityState(*wyverns, *ability), "Hatched 0 of 10 this battle.");
	ASSERT_NO_FATAL_FAILURE(hold(wyverns));
	const auto pending = beastStatusPresentation::rows(*wyverns);
	ASSERT_EQ(pending.size(), 1u);
	EXPECT_EQ(pending.front().text.rfind("{Clutch}\n2 eggs hatch", 0), 0u) << pending.front().text;
	ASSERT_NO_FATAL_FAILURE(activate(wyverns));
	EXPECT_EQ(beastStatusPresentation::abilityState(*wyverns, *ability), "Hatched 2 of 10 this battle.");
	for(int cycle = 1; cycle < 8; ++cycle)
	{
		ASSERT_NO_FATAL_FAILURE(hold(wyverns));
		ASSERT_NO_FATAL_FAILURE(activate(wyverns));
	}
	const auto * hatched = brood(wyverns);
	ASSERT_NE(hatched, nullptr);
	EXPECT_EQ(hatched->getCount(), 10) << "one brood stack, at most half of 20";
	EXPECT_EQ(hazardousBeasts::hatched(*wyverns), 10);
	EXPECT_EQ(hazardousBeasts::hatchCount(*wyverns), 0);
	ASSERT_NO_FATAL_FAILURE(hold(wyverns));
	EXPECT_FALSE(hazardousBeasts::clutchPending(*wyverns)) << "no clutch once the limit is reached";
	int broods = 0;
	for(const auto * unit : battle()->battleGetAllUnits(false))
		broods += hazardousBeasts::broodKey(*unit, beastAbility::Ability::OVIPOSITION_BROOD).has_value() ? 1 : 0;
	EXPECT_EQ(broods, 1);
}

TEST_F(NewHorizonsOvipositionTest, OvipositionNeedsAdvancedAndProlificBroodHatchesMore)
{
	ASSERT_NO_FATAL_FAILURE(arena(1));
	auto * wyverns = place(BattleSide::ATTACKER, "core:wyvernMonarch", BattleHex(5, 5), 100, 100);
	ASSERT_TRUE(wyverns);
	EXPECT_FALSE(hazardousBeasts::laysEggs(*wyverns));
	EXPECT_EQ(hazardousBeasts::hatchCount(*wyverns), 0);
	ASSERT_NO_FATAL_FAILURE(selectPerk(attackerSideHero, BEASTS, BEASTS + ".healthySpecimens", MasteryLevel::BASIC));
	EXPECT_EQ(hazardousBeasts::hatchCount(*wyverns), 0) << "Healthy Specimens alone grants nothing";
	ASSERT_NO_FATAL_FAILURE(selectPerk(attackerSideHero, BEASTS, BEASTS + ".prolificBrood", MasteryLevel::ADVANCED));
	EXPECT_EQ(beastAbility::potency(*wyverns, beastAbility::Ability::OVIPOSITION), 150);
	EXPECT_EQ(hazardousBeasts::hatchCount(*wyverns), 15) << "15% of 100";
}

TEST_F(NewHorizonsOvipositionTest, ALoneWyvernCannotBreedAndItsCardSaysSo)
{
	ASSERT_NO_FATAL_FAILURE(arena(2));
	auto * lone = place(BattleSide::ATTACKER, "core:wyvern", BattleHex(5, 5), 1, 100);
	auto * pair = place(BattleSide::ATTACKER, "core:wyvern", BattleHex(5, 9), 2, 100);
	ASSERT_TRUE(lone && pair);
	const auto state = [](const CStack * stack)
	{
		const auto ability = stack->getBonus(Selector::typeSubtype(BonusType::BEAST_ABILITY,
			beastAbility::subtypeFor(beastAbility::Ability::OVIPOSITION)));
		return ability ? beastStatusPresentation::abilityState(*stack, *ability) : std::string();
	};
	const std::string tooFew = "Too few to breed: needs at least 2 Wyverns at the start of battle.";
	EXPECT_EQ(hazardousBeasts::hatchLimit(*lone), 0);
	EXPECT_EQ(state(lone), tooFew);
	EXPECT_EQ(state(pair), "Hatched 0 of 1 this battle.");
	ASSERT_NO_FATAL_FAILURE(hold(lone));
	EXPECT_FALSE(hazardousBeasts::clutchPending(*lone)) << "no minimum hatch (owner decision)";

	// Three quarters of one still rounds down to none.
	ASSERT_NO_FATAL_FAILURE(selectPerk(attackerSideHero, BEASTS, BEASTS + ".healthySpecimens", MasteryLevel::BASIC));
	ASSERT_NO_FATAL_FAILURE(selectPerk(attackerSideHero, BEASTS, BEASTS + ".prolificBrood", MasteryLevel::ADVANCED));
	EXPECT_EQ(hazardousBeasts::hatchLimit(*lone), 0);
	EXPECT_EQ(state(lone), tooFew);
}
}
