/*
 * MapFactsPanel.cpp, part of VCMI / New Horizons
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#include "StdInc.h"
#include "MapFactsPanel.h"
#include "MapPictureCache.h"
#include "ScenarioCardLayout.h"

#include "../GameEngine.h"
#include "../GameInstance.h"
#include "../render/Colors.h"
#include "../widgets/Images.h"
#include "../widgets/TextControls.h"
#include "../windows/MapPreview.h"
#include "render/CanvasImage.h"

#include "../../lib/CConfigHandler.h"
#include "../../lib/GameLibrary.h"
#include "../../lib/filesystem/ResourcePath.h"
#include "../../lib/mapping/CMapHeader.h"
#include "../../lib/mapping/CMapInfo.h"
#include "../../lib/texts/CGeneralTextHandler.h"

#include <chrono>

namespace
{
constexpr uint32_t REST_BEFORE_READING = 250; // milliseconds
constexpr int PICTURE_SIZE = 110;
constexpr int PICTURE_TOP = 22;
constexpr int PICTURE_LEFT = 8;
constexpr int PICTURE_PITCH = 116;
constexpr size_t PICTURES = 2;
constexpr int NAME_CENTER = 12;
constexpr int FACTS_CENTER = 284;
constexpr int FACTS_TOP = 30;
constexpr int FACT_PITCH = 36;
constexpr int FACT_LINE = 16;

std::string mapFactsText(const std::string & textId)
{
	return LIBRARY->generaltexth->translate(textId);
}

/// Plain colours, no images: they may outlive the lobby and the renderer.
MapPictureCache & sessionPictures()
{
	static MapPictureCache pictures;
	return pictures;
}

int64_t millisecondsSince(std::chrono::steady_clock::time_point begin)
{
	return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - begin).count();
}
}

MapFactsPanel::MapFactsPanel(const Point & position)
	: CIntObject(TIME, position)
{
	OBJECT_CONSTRUCTION;
	pos.w = scenarioCardLayout::WIDTH;
	pos.h = scenarioCardLayout::stripsHeight(scenarioCardLayout::MAP_FACTS_STRIPS);
	background = std::make_shared<CPicture>(ImagePath::builtin("newHorizonsMapFacts.png"), 0, 0);
}

void MapFactsPanel::showMap(const CMapInfo & map)
{
	showFacts(map);
	const std::string chosen = map.isRandomMap ? "" : map.fileURI;
	if(chosen != shownMap)
	{
		pictures.clear();
		levelNames.clear();
		shownMap = chosen;
		waitingMap.clear();
		restedFor = 0;
		if(!chosen.empty() && settings["lobby"]["mapPreview"].Bool())
		{
			if(const auto * levels = sessionPictures().find(MapPictureCache::fileOf(ResourcePath(chosen, EResType::MAP))))
				showPictures(*levels);
			else
				waitingMap = chosen;
		}
	}
	redraw();
}

void MapFactsPanel::showFacts(const CMapInfo & map)
{
	OBJECT_CONSTRUCTION;
	facts.clear();
	explanation.reset();
	if(map.isRandomMap)
	{
		facts.push_back(std::make_shared<CLabel>(PICTURE_LEFT, 7, FONT_SMALL, ETextAlignment::TOPLEFT, Colors::YELLOW, mapFactsText("vcmi.lobby.map.title")));
		explanation = std::make_shared<CMultiLineLabel>(Rect(PICTURE_LEFT, 24, pos.w - 2 * PICTURE_LEFT, 60), FONT_SMALL, ETextAlignment::TOPLEFT,
			Colors::WHITE, mapFactsText("vcmi.lobby.map.random"));
		return;
	}
	const auto & header = *map.mapHeader;
	const auto playable = std::ranges::count_if(header.players, [](const PlayerInfo & seat) { return seat.canAnyonePlay(); });
	int y = FACTS_TOP;
	const auto add = [this, &y](const std::string & name, const std::string & value)
	{
		facts.push_back(std::make_shared<CLabel>(FACTS_CENTER, y, FONT_SMALL, ETextAlignment::CENTER, Colors::YELLOW, name));
		facts.push_back(std::make_shared<CLabel>(FACTS_CENTER, y + FACT_LINE, FONT_SMALL, ETextAlignment::CENTER, Colors::WHITE, value));
		y += FACT_PITCH;
	};
	add(LIBRARY->generaltexth->allTexts[494], GAME->translator().translate("core.arraytxt", 142 + vstd::to_underlying(header.difficulty)));
	add(mapFactsText("vcmi.lobby.map.players"), std::to_string(playable));
	add(mapFactsText("vcmi.lobby.map.levels"), std::to_string(header.levels()));
}

void MapFactsPanel::showPictures(const std::vector<mapPreview::LevelColors> & levels)
{
	OBJECT_CONSTRUCTION;
	const std::array<std::string, PICTURES> names = {"vcmi.lobby.map.surface", "vcmi.lobby.map.underground"};
	for(size_t level = 0; level < std::min(levels.size(), PICTURES); ++level)
	{
		const int left = PICTURE_LEFT + static_cast<int>(level) * PICTURE_PITCH;
		levelNames.push_back(std::make_shared<CLabel>(left + PICTURE_SIZE / 2, NAME_CENTER, FONT_SMALL, ETextAlignment::CENTER, Colors::YELLOW, mapFactsText(names[level])));
		const auto image = mapPreview::draw(levels[level]);
		image->scaleTo(levels[level].size, EScalingAlgorithm::NEAREST); // for an enlarged interface
		pictures.push_back(std::make_shared<CPicture>(image, Point(left, PICTURE_TOP)));
	}
	redraw();
}

void MapFactsPanel::tick(uint32_t msPassed)
{
	if(waitingMap.empty())
		return;
	restedFor += msPassed;
	if(restedFor < REST_BEFORE_READING)
		return;
	const auto begin = std::chrono::steady_clock::now();
	const ResourcePath map(waitingMap, EResType::MAP);
	const auto & levels = sessionPictures().store(MapPictureCache::fileOf(map), mapPreview::readFitted(map, PICTURE_SIZE));
	const auto readIn = millisecondsSince(begin);
	showPictures(levels);
	logGlobal->debug("Small pictures of %s: read in %d ms, all in %d ms", waitingMap, readIn, millisecondsSince(begin));
	waitingMap.clear();
}
