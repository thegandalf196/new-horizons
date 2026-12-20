/*
 * Pure checks for the faction Tent recolour steps, part of VCMI / New Horizons.
 * Authors: listed in AUTHORS; GNU General Public License v2.0 or later.
 * See license.txt for the complete license.
 */
#include "../../lib/StdInc.h"
#include "../render/SupportTentArt.h"
#include "../render/SupportTentFrameLayers.h"
#include "../render/SupportTentIconArt.h"
#include "../battle/CreatureAnimationGroups.h"
#include "../../lib/json/JsonNode.h"

#include <cstdlib>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <utility>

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
	return faction;
}

supportTentArt::Recipe recipe()
{
	supportTentArt::Recipe result;
	result.standingRows = {2, 6, 2, {{2, 9}, {5, 9}}};
	result.deathRows = {{{2, 6, 2, {{2, 9}}}, {2, 6, 2, {{2, 9}}}}};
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
	// A dark crest on the original banner: the recoloured banner keeps the folds but shows no symbol.
	for(int y = 3; y < 5; ++y)
		for(int x = 4; x < 7; ++x)
		{
			auto * p = stock.at(x, y);
			p[0] = 120; p[1] = 20; p[2] = 20;
		}
	const auto faction = necropolis();
	const auto painted = supportTentArt::paintFrame(stock, recipe(), faction, 2, 0);
	require(painted.at(11, 3)[3] == 0, "transparent pixels stay transparent");
	require(painted.at(0, 0)[0] != 200, "body cloth outside the flag is recoloured");
	const auto * flag = painted.at(8, 4);
	require(flag[0] < 100 && flag[2] < 100, "the flag area takes the dark faction flag colour");
	const auto * crest = painted.at(5, 3);
	require(crest[0] == flag[0] && crest[1] == flag[1] && crest[2] == flag[2], "no symbol: the old crest becomes plain banner cloth");
}

void checkSpecialIndices()
{
	// Special palette indices keep their meaning: never body, shadow at the engine's alphas.
	supportTentArt::IndexedFrame frame;
	frame.width = 9;
	frame.height = 1;
	frame.index = {0, 1, 2, 3, 4, 5, 6, 7, 200};
	frame.palette[2] = {255, 100, 255};
	frame.palette[3] = {10, 20, 30}; // not the marker colour: an ordinary unused entry
	frame.palette[200] = {90, 80, 70};
	const auto body = supportTentArt::bodyPixels(frame);
	for(int x = 0; x < 8; ++x)
		require(body.at(x, 0)[3] == 0, "special indices are never body pixels");
	require(body.at(8, 0)[3] == 255 && body.at(8, 0)[0] == 90, "ordinary colours are opaque body");
	const auto shadow = supportTentArt::shadowPixels(frame);
	const std::array<int, 9> alpha{0, 64, 64, 0, 128, 0, 128, 64, 0};
	for(int x = 0; x < 9; ++x)
	{
		require(shadow.at(x, 0)[3] == alpha[x], "shadow alpha of special index " + std::to_string(x));
		require(shadow.at(x, 0)[0] == 0 && shadow.at(x, 0)[1] == 0 && shadow.at(x, 0)[2] == 0, "shadows are black");
	}

	// Painting never covers a pixel outside the stock body, for every faction recipe and pose.
	supportTentArt::Pixels stock(12, 10);
	for(int y = 0; y < 10; ++y)
		for(int x = 0; x < 12; ++x)
		{
			auto * p = stock.at(x, y);
			p[0] = p[1] = p[2] = 200;
			p[3] = (x + y) % 3 == 0 ? 0 : 255;
		}
	for(const int group : {2, 3, 4})
	{
		const auto painted = supportTentArt::paintFrame(stock, recipe(), necropolis(), group, 0);
		for(int y = 0; y < 10; ++y)
			for(int x = 0; x < 12; ++x)
				if(stock.at(x, y)[3] == 0)
					require(painted.at(x, y)[3] == 0, "no painted pixel outside the stock body");
	}
}

void checkIconSilhouette()
{
	// Scenery the neutral backdrop fails to match is not Tent unless it touches the recipe polygon.
	supportTentArt::Pixels tent(30, 30), neutral(30, 30);
	for(int y = 0; y < 30; ++y)
		for(int x = 0; x < 30; ++x)
		{
			auto * n = neutral.at(x, y);
			n[0] = n[1] = n[2] = 100;
			n[3] = 255;
			auto * t = tent.at(x, y);
			const bool body = x >= 8 && x < 16 && y >= 8 && y < 24;
			const bool edge = (x == 16 || x == 17) && y >= 10 && y < 22;
			const bool hill = x >= 22 && x < 28 && y >= 4 && y < 14;
			t[0] = t[1] = t[2] = (body || edge || hill) ? 220 : 100;
			t[3] = 255;
		}
	const std::vector<std::array<int, 2>> polygon{{8, 8}, {16, 8}, {16, 24}, {8, 24}};
	const supportTentIconArt::FlagBox pole{26, 0, 2, 3};
	tent.at(26, 1)[0] = tent.at(26, 1)[1] = tent.at(26, 1)[2] = 30;
	const auto mask = supportTentIconArt::tentSilhouette(tent, neutral, polygon, pole);
	const auto at = [&](int x, int y) { return mask[static_cast<size_t>(y) * 30 + x] != 0; };
	require(at(12, 15), "the polygon is Tent");
	require(at(17, 15), "differing pixels within two of the polygon are Tent edge");
	require(!at(24, 8), "differing scenery far from the polygon is not Tent");
	require(at(26, 1), "differing pixels in the pole box are Tent");
	require(!at(2, 2), "matching scenery is not Tent");
}

void checkInventoryTent()
{
	// A separate symbol (the caduceus) is not part of the Tent; warm cloth becomes its own luma grey.
	supportTentArt::Pixels icon(12, 6);
	for(int y = 0; y < 6; ++y)
		for(int x = 0; x < 12; ++x)
		{
			auto * p = icon.at(x, y);
			const bool symbol = x < 3;
			const bool tent = x >= 6 && x < 10;
			p[0] = 200; p[1] = 150; p[2] = 90;
			p[3] = (symbol || tent) ? 255 : 0;
		}
	icon.at(10, 5)[3] = 255; // diagonal neighbour of the Tent
	const auto mask = supportTentIconArt::connectedBody(icon, 7, 3);
	const auto at = [&](int x, int y) { return mask[static_cast<size_t>(y) * 12 + x] != 0; };
	require(at(6, 0) && at(9, 5) && at(10, 5), "the Tent component, diagonals included");
	require(!at(1, 3) && !at(4, 3), "neither the separate symbol nor transparency");
	require(supportTentIconArt::connectedBody(icon, 4, 3) == std::vector<uint8_t>(72, 0), "a transparent seed selects nothing");
	auto grey = icon;
	supportTentIconArt::neutraliseCloth(grey, mask);
	const auto * cloth = grey.at(7, 2);
	require(cloth[0] == cloth[1] && cloth[1] == cloth[2] && cloth[0] > 140 && cloth[0] < 160, "warm cloth becomes its luma grey");
	require(grey.at(1, 2)[0] == 200 && grey.at(1, 2)[2] == 90, "the symbol keeps its colours");
}

void checkFramedCrop()
{
	// The portrait backdrop comes from the stock picture alone: scale 1 copies, enlarging and reducing blend
	// only that picture's pixels.
	supportTentArt::Pixels picture(10, 8);
	for(int y = 0; y < 8; ++y)
		for(int x = 0; x < 10; ++x)
		{
			auto * p = picture.at(x, y);
			p[0] = static_cast<uint8_t>(x * 20); p[1] = static_cast<uint8_t>(y * 30); p[2] = 7; p[3] = 255;
		}
	const auto same = supportTentIconArt::framedCrop(picture, 1.0, 3, 2, 4, 5);
	require(same.at(0, 0)[0] == 60 && same.at(0, 0)[1] == 60 && same.at(3, 4)[0] == 120 && same.at(3, 4)[1] == 180, "scale 1 copies stock pixels");
	const auto big = supportTentIconArt::framedCrop(picture, 2.0, 0, 0, 20, 16);
	for(int y = 0; y < 16; ++y)
		for(int x = 0; x < 20; ++x)
			require(big.at(x, y)[2] == 7 && big.at(x, y)[3] == 255 && big.at(x, y)[0] <= 180, "enlarging blends only stock pixels");
	const auto small = supportTentIconArt::framedCrop(picture, 0.5, 0, 0, 5, 4);
	require(small.at(0, 0)[0] == 10 && small.at(0, 0)[1] == 15, "reducing averages the stock pixels under each pixel");
}

void checkIconBanner()
{
	// The icon's own stock banner becomes plain faction cloth: the dark crest leaves no symbol, the pole stays.
	supportTentArt::Pixels icon(10, 8);
	for(int y = 1; y < 6; ++y)
		for(int x = 2; x < 9; ++x)
		{
			auto * p = icon.at(x, y);
			const bool pole = x == 2, crest = x == 5 && y == 3;
			p[0] = p[1] = p[2] = static_cast<uint8_t>(pole ? 90 : crest ? 60 : 250);
			p[3] = 255;
		}
	auto banner = icon;
	const auto faction = necropolis();
	supportTentIconArt::paintIconFlag(banner, {2, 1, 7, 5}, faction, &icon);
	require(banner.at(2, 3)[0] == 90, "the pole column keeps its stock pixels");
	require(banner.at(5, 3)[0] == banner.at(6, 3)[0] && banner.at(5, 3)[2] == banner.at(6, 3)[2], "no crest remains on the banner");
	require(banner.at(6, 2)[0] < 100, "the banner takes the dark faction colour");
	require(banner.at(6, 5)[0] == 250, "the bottom row of the box is not banner");
	auto plain = icon;
	supportTentIconArt::paintIconFlag(plain, {2, 1, 7, 5}, faction, nullptr);
	require(plain.at(3, 2)[0] == 37 && plain.at(2, 2)[0] == 90, "without a stock banner: a flat flag inside the box");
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
		const auto & framing = config["icons"]["portraitBackdropFraming"][faction].Vector();
		require(framing.size() == 3 && framing[0].Float() > 0 && framing[1].Float() >= 0 && framing[2].Float() >= 0
			&& framing[1].Float() + 58 <= 100 * framing[0].Float() + 0.5 && framing[2].Float() + 64 <= 130 * framing[0].Float() + 0.5,
			std::string("portrait backdrop framing inside the scaled creature background: ") + faction);
	}
	for(const char * faction : {"castle", "rampart", "tower", "inferno", "necropolis", "dungeon", "stronghold", "fortress", "conflux"})
	{
		const auto value = supportTentArt::Recipe::factionFromJson(config["factions"][faction]);
		require(config["factions"][faction]["emblem"].isNull() && config["factions"][faction]["inkHigh"].isNull(),
			std::string("no banner symbol for ") + faction);
		require(value.panels.empty() == (std::string(faction) != "conflux"), std::string("only Conflux has panels: ") + faction);
		// Every pose of every faction keeps transparent and shadow pixels outside the painted body.
		// Large enough for every recipe flag row (they reach x 212, y 220). The standing poses share one row
		// set, so one standing pose and the six death poses cover every distinct flag layout.
		supportTentArt::Pixels stock(224, 224);
		for(int y = 0; y < stock.height; ++y)
			for(int x = 0; x < stock.width; ++x)
			{
				auto * p = stock.at(x, y);
				p[0] = static_cast<uint8_t>(120 + (x * 7 + y) % 120);
				p[1] = static_cast<uint8_t>(p[0] - 10);
				p[2] = static_cast<uint8_t>(p[0] - 25);
				p[3] = (x * 3 + y * 5) % 7 == 0 ? 0 : 255;
			}
		for(const auto & [group, frames] : {std::pair{2, 1}, std::pair{5, 6}})
			for(int frame = 0; frame < frames; ++frame)
			{
				const auto painted = supportTentArt::paintFrame(stock, parsed, value, group, frame);
				bool outside = false;
				for(int y = 0; y < stock.height && !outside; ++y)
					for(int x = 0; x < stock.width; ++x)
						if(stock.at(x, y)[3] == 0 && painted.at(x, y)[3] != 0)
						{
							outside = true;
							break;
						}
				require(!outside, std::string("painted pixel outside the body: ") + faction + " " + std::to_string(group) + "/" + std::to_string(frame));
			}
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
	checkFrame();
	checkSpecialIndices();
	checkIconSilhouette();
	checkInventoryTent();
	checkFramedCrop();
	checkIconBanner();
	if(argc > 1)
		checkShippedRecipe(argv[1]);
	if(failures)
		return EXIT_FAILURE;
	std::cout << "SupportTentArt OK\n";
	return EXIT_SUCCESS;
}
