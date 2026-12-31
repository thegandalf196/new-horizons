/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "../../client/lobby/SaveOpeningOrder.h"

namespace
{
using Names = std::vector<std::string>;

Names order(const std::vector<std::pair<std::string, std::time_t>> & saves, const std::string & gameDirectory)
{
	std::vector<saveOpening::Save> list;
	for(const auto & [name, time] : saves)
		list.push_back({ResourcePath("Saves/" + name, EResType::SAVEGAME), time});
	Names result;
	for(const auto & save : saveOpening::inOrder(list, gameDirectory))
		result.push_back(save.path.getOriginalName().substr(6));
	return result;
}
}

TEST(SaveOpeningOrder, WithoutAGameTheNewestSaveOfAllComesFirst)
{
	EXPECT_EQ(order({{"Arrogance 1/Quicksave", 20}, {"Old", 10}, {"Dead 1/Autosave-112", 30}}, ""),
		(Names{"Dead 1/Autosave-112", "Arrogance 1/Quicksave", "Old"}));
}

TEST(SaveOpeningOrder, TheGameBeingPlayedComesBeforeNewerSavesOfOthers)
{
	EXPECT_EQ(order({{"Dead 1/Autosave-112", 90}, {"Arrogance 1/Monday", 10}, {"Arrogance 1/Quicksave", 20}}, "Arrogance 1/"),
		(Names{"Arrogance 1/Quicksave", "Arrogance 1/Monday", "Dead 1/Autosave-112"}));
}

TEST(SaveOpeningOrder, AGameWithoutSavesLeavesTheNewestFirst)
{
	EXPECT_EQ(order({{"Dead 1/Autosave-112", 30}, {"Arrogance 1/Quicksave", 40}}, "New 1/"),
		(Names{"Arrogance 1/Quicksave", "Dead 1/Autosave-112"}));
}

TEST(SaveOpeningOrder, ADirectoryIsNotTakenForAnotherWithALongerName)
{
	EXPECT_EQ(order({{"Map 1/A", 10}, {"Map 10/B", 90}}, "Map 1/"), (Names{"Map 1/A", "Map 10/B"}));
}

TEST(SaveOpeningOrder, SavesOfOneMomentHaveAFixedOrder)
{
	EXPECT_EQ(order({{"Map 1/Autosave-111", 10}, {"Map 1/Autosave-112", 10}}, "MAP 1/"),
		(Names{"Map 1/Autosave-112", "Map 1/Autosave-111"}));
}
