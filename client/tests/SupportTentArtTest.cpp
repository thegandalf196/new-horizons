/*
 * Pure checks for the faction Tent recolour steps, part of VCMI / New Horizons.
 * Authors: listed in AUTHORS; GNU General Public License v2.0 or later.
 * See license.txt for the complete license.
 */
#include "../../lib/StdInc.h"
#include "../render/SupportTentArt.h"
#include "../battle/CreatureAnimationGroups.h"
#include "../../lib/json/JsonNode.h"

#include <cstdlib>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>

namespace
{
int failures = 0;

void require(bool condition, const std::string & message)
{
	if(!condition)
	{
		std::cerr << "FAIL: " << message << '\n';
		++failures;
	}
}

supportTentArt::FactionRecipe necropolis()
{
	supportTentArt::FactionRecipe faction;
	faction.clothMid = {57, 60, 64};
	faction.clothLight = {113, 118, 122};
	faction.trim = {120, 104, 78};
	faction.flag = {37, 40, 42};
	faction.inkLow = {102, 99, 87};
	faction.inkHigh = {223, 217, 190};
	return faction;
}

supportTentArt::Recipe recipe()
{
	supportTentArt::Recipe result;
	result.standingRows = {2, 6, 2, {{2, 9}, {5, 9}}};
	result.idlePlacements = {{{3, 2, 4, 3}, {3, 2, 4, 3}, {3, 2, 4, 3}}};
	result.deathRows = {{{2, 6, 2, {{2, 9}}}, {2, 6, 2, {{2, 9}}}}};
	result.deathPlacements = {{{3, 2, 4, 3}, {3, 2, 4, 3}}};
	for(int i = 0; i < 4; ++i)
		result.edgeOnRows.push_back({2, 6, 2, {{2, 9}}});
	return result;
}

void checkTint()
{
	const auto faction = necropolis();
	// Neutral cloth follows the faction luma ramp: a mid-grey lands on the cloth colour itself.
	const auto cloth = supportTentArt::tint({145, 145, 145}, faction);
	require(std::abs(cloth[0] - 57) <= 1 && std::abs(cloth[2] - 64) <= 1, "neutral cloth uses the faction cloth ramp");
	// Red piping becomes the faction trim; saturated non-piping colours stay untouched.
	const auto piping = supportTentArt::tint({170, 40, 40}, faction);
	require(piping[0] != 170 || piping[1] != 40, "piping is recoloured");
	const supportTentArt::RGB wood{60, 120, 20};
	require(supportTentArt::tint(wood, faction) == wood, "saturated wood keeps its colour");
	auto ivory = faction;
	ivory.keepIvoryCloth = true;
	require(supportTentArt::tint({200, 200, 190}, ivory) == supportTentArt::RGB({200, 200, 190}), "ivory cloth can be kept");
}

void checkCoverage()
{
	supportTentArt::Pixels master(8, 8);
	for(int y = 2; y < 6; ++y)
		for(int x = 2; x < 6; ++x)
			master.at(x, y)[3] = 255;
	const auto cover = supportTentArt::emblemCoverage(master, 4, 4, 0);
	require(cover.size() == 16, "coverage has the requested box");
	bool full = true;
	for(double value : cover)
		full = full && value > 0.99;
	require(full, "a solid emblem covers its whole box after cropping to its bounds");
	require(supportTentArt::emblemCoverage(supportTentArt::Pixels(4, 4), 3, 3, 0) == std::vector<double>(9, 0.0),
		"an empty master covers nothing");
}

void checkFrame()
{
	supportTentArt::Pixels stock(12, 10);
	for(int y = 0; y < 10; ++y)
		for(int x = 0; x < 12; ++x)
		{
			auto * p = stock.at(x, y);
			p[0] = p[1] = p[2] = 200;
			p[3] = (x == 11) ? 0 : 255;
		}
	supportTentArt::Pixels emblem(4, 4);
	for(int y = 0; y < 4; ++y)
		for(int x = 0; x < 4; ++x)
			emblem.at(x, y)[3] = 255;
	const auto faction = necropolis();
	const auto painted = supportTentArt::paintFrame(stock, recipe(), faction, emblem, 2, 0);
	require(painted.at(11, 3)[3] == 0, "transparent pixels stay transparent");
	require(painted.at(0, 0)[0] != 200, "body cloth outside the flag is recoloured");
	const auto * flag = painted.at(8, 4);
	require(flag[0] < 100 && flag[2] < 100, "the flag area takes the dark faction flag colour");
	const auto * ink = painted.at(4, 3);
	require(ink[0] > flag[0], "the emblem is lighter than the flag cloth");
	const auto plain = supportTentArt::paintFrame(stock, recipe(), faction, std::nullopt, 2, 0);
	require(plain.at(4, 3)[0] == plain.at(8, 4)[0] || plain.at(4, 3)[0] < 100, "no emblem leaves only the flag fill");
}

void checkShippedRecipe(const char * path)
{
	std::ifstream input(path, std::ios::binary);
	require(static_cast<bool>(input), "shipped recipe is readable");
	if(!input)
		return;
	std::stringstream text;
	text << input.rdbuf();
	const auto data = text.str();
	const JsonNode config(reinterpret_cast<const std::byte *>(data.data()), data.size(), path);
	const auto parsed = supportTentArt::Recipe::fromJson(config);
	require(parsed.edgeOnRows.size() == 4, "four edge-on death poses");
	for(const char * faction : {"castle", "rampart", "tower", "inferno", "necropolis", "dungeon", "stronghold", "fortress", "conflux"})
	{
		const auto value = supportTentArt::Recipe::factionFromJson(config["factions"][faction]);
		require(!value.emblem.empty(), std::string("emblem bound for ") + faction);
		require(value.panels.empty() == (std::string(faction) != "conflux"), std::string("only Conflux has panels: ") + faction);
	}
}
void checkRequiredAnimationGroups()
{
	// A Tent variant with an empty death or holding group is not shown (it would stop the battle).
	const auto frames = [](std::size_t holding, std::size_t death)
	{
		return [holding, death](ECreatureAnimType group) -> std::size_t
		{
			if(group == ECreatureAnimType::HOLDING)
				return holding;
			return group == ECreatureAnimType::DEATH ? death : 0;
		};
	};
	require(!missingRequiredCreatureAnimationGroup(frames(6, 6)), "holding and death frames are enough");
	require(missingRequiredCreatureAnimationGroup(frames(6, 0)) == ECreatureAnimType::DEATH, "empty death group is reported");
	require(missingRequiredCreatureAnimationGroup(frames(0, 6)) == ECreatureAnimType::HOLDING, "empty holding group is reported");
	require(missingRequiredCreatureAnimationGroup(frames(0, 0)) == ECreatureAnimType::DEATH, "an empty animation reports death first");
}
}

int main(int argc, char ** argv)
{
	checkRequiredAnimationGroups();
	checkTint();
	checkCoverage();
	checkFrame();
	if(argc > 1)
		checkShippedRecipe(argv[1]);
	if(failures)
		return EXIT_FAILURE;
	std::cout << "SupportTentArt OK\n";
	return EXIT_SUCCESS;
}
