/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "../OriginalDataRequirement.h"
#include "../../lib/GameConstants.h"
#include "../../lib/entities/hero/NewHorizonsCommandPlacement.h"
#include <array>
#include <limits>
#include <stdexcept>
#include <set>

namespace newHorizonsCommandPlacementTest
{

using namespace newHorizonsHeroes;
using Category = newHorizonsCreatures::CreatureCategory;

namespace
{
constexpr std::array<std::optional<int64_t>, 6> commandValues{
	std::nullopt, 1, 2, 4, 5, std::numeric_limits<int64_t>::max()};
}

TEST(NewHorizonsCommandPlacement, EveryValidSlotIsOpenRegardlessOfCommandTierOrAssimilation)
{
	VCMI_TEST_REQUIRE_ORIGINAL_DATA();
	for(const auto command : commandValues)
		for(const auto category : std::array<std::optional<Category>, 4>{std::nullopt, Category::CORE,
			Category::ELITE, Category::CHAMPION})
			for(const bool assimilation : {false, true})
			{
				const CommandCreatureTraits traits{category, assimilation};
				for(int slot = 0; slot < GameConstants::ARMY_SIZE; ++slot)
					EXPECT_EQ(commandPlacementEligibility(command, SlotID(slot), traits), CommandPlacementError::NONE);
				for(const auto invalid : {SlotID(-1), SlotID(GameConstants::ARMY_SIZE), SlotID::SUMMONED_SLOT_PLACEHOLDER})
					EXPECT_EQ(commandPlacementEligibility(command, invalid, traits), CommandPlacementError::INVALID_SLOT);
			}
}

TEST(NewHorizonsCommandPlacement, HonorsDistinctPreferencesThenUsesTheLowestRemainingSlot)
{
	VCMI_TEST_REQUIRE_ORIGINAL_DATA();
	const std::vector<CommandPlacementStack> input = {
		{CreatureID(1), 100, {Category::CORE, false}, SlotID(6)},
		{CreatureID(2), 100, {Category::CORE, false}, SlotID(3)},
		{CreatureID(3), 100, {Category::CORE, false}, SlotID(4)},
		{CreatureID(4), 100, {Category::ELITE, false}, SlotID(0)},
		{CreatureID(5), 100, {Category::ELITE, false}, SlotID(1)},
		{CreatureID(6), 100, {Category::ELITE, false}, SlotID(2)},
		{CreatureID(7), 100, {Category::CHAMPION, false}, SlotID()}};
	constexpr std::array<int, 7> expected{6, 3, 4, 0, 1, 2, 5};
	for(const auto command : commandValues)
	{
		const auto plan = planCommandPlacement(command, input);
		ASSERT_TRUE(plan);
		ASSERT_EQ(plan->size(), input.size());
		std::set<int> used;
		for(size_t i = 0; i < plan->size(); ++i)
		{
			const auto & assignment = plan->at(i);
			ASSERT_EQ(assignment.inputIndex, i);
			EXPECT_EQ(assignment.slot, SlotID(expected.at(i)));
			EXPECT_TRUE(used.insert(assignment.slot.getNum()).second);
			EXPECT_EQ(commandPlacementEligibility(command, assignment.slot, input[i].traits), CommandPlacementError::NONE);
		}
	}
	EXPECT_EQ(input.front().preferredSlot, SlotID(6));
}

TEST(NewHorizonsCommandPlacement, SevenStackConfluxArrangementAndRepeatedStacksPreserveIdentity)
{
	VCMI_TEST_REQUIRE_ORIGINAL_DATA();
	std::vector<CommandPlacementStack> input;
	input.push_back({CreatureID(1), 10, {Category::CORE, false}, SlotID()});
	input.push_back({CreatureID(2), 10, {Category::CORE, false}, SlotID()});
	for(int i = 0; i < 4; ++i)
		input.push_back({CreatureID(3 + i), 10, {Category::ELITE, true}, SlotID()});
	input.push_back({CreatureID(7), 10, {Category::CHAMPION, false}, SlotID()});
	for(const auto command : commandValues)
	{
		const auto plan = planCommandPlacement(command, input);
		ASSERT_TRUE(plan);
		ASSERT_EQ(plan->size(), input.size());
		for(size_t i = 0; i < plan->size(); ++i)
		{
			EXPECT_EQ(plan->at(i).inputIndex, i);
			EXPECT_EQ(plan->at(i).slot, SlotID(static_cast<int>(i)));
		}
	}
	input.push_back(input.front());
	for(const auto command : commandValues)
		EXPECT_FALSE(planCommandPlacement(command, input));

	const auto maximum = std::numeric_limits<TQuantity>::max();
	std::vector<CommandPlacementStack> repeated = {
		{CreatureID(1), maximum, {Category::ELITE, true}, SlotID(6)},
		{CreatureID(1), 100000, {Category::ELITE, true}, SlotID(6)},
		{CreatureID(1), 100000, {Category::ELITE, true}, SlotID(7)}};
	for(const int size : {3, 4})
	{
		if(size == 4)
			repeated.push_back(repeated.front());
		const auto plan = planCommandPlacement(1, repeated);
		ASSERT_TRUE(plan);
		ASSERT_EQ(plan->size(), repeated.size());
		for(size_t i = 0; i < plan->size(); ++i)
		{
			EXPECT_EQ(plan->at(i).inputIndex, i);
			EXPECT_EQ(plan->at(i).slot, SlotID(i == 0 ? 6 : static_cast<int>(i) - 1));
		}
		EXPECT_EQ(repeated.front().count, maximum);
		EXPECT_EQ(repeated.at(1).count, 100000);
		EXPECT_EQ(repeated.at(2).preferredSlot, SlotID(7));
	}
}

TEST(NewHorizonsCommandPlacement, PlanningRequiresPositiveCommandAndBoundedQuantities)
{
	const int64_t maximum = std::numeric_limits<TQuantity>::max();
	std::vector<CommandPlacementStack> input = {
		{CreatureID(1), 1, {}, SlotID(0)}, {CreatureID(2), maximum, {}, SlotID(1)}};
	EXPECT_THROW(planCommandPlacement(0, input), std::invalid_argument);
	EXPECT_THROW(planCommandPlacement(-1, input), std::invalid_argument);
	for(const auto command : commandValues)
	{
		input.back().count = maximum;
		ASSERT_TRUE(planCommandPlacement(command, input));
		for(const int64_t invalid : std::array<int64_t, 3>{-1, 0, maximum + 1})
		{
			input.back().count = invalid;
			EXPECT_FALSE(planCommandPlacement(command, input));
		}
	}
	input.back().count = 1;
	input.back().creature = CreatureID::NONE;
	EXPECT_FALSE(planCommandPlacement(1, input));
	input.clear();
	const auto empty = planCommandPlacement(std::nullopt, input);
	ASSERT_TRUE(empty);
	EXPECT_TRUE(empty->empty());
}
}
