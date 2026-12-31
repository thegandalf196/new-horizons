/*
 * MapFactsPanel.h, part of VCMI / New Horizons
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#pragma once

#include "../gui/CIntObject.h"

class CLabel;
class CMapInfo;
class CMultiLineLabel;
class CPicture;

namespace mapPreview
{
struct LevelColors;
}

/// What the first step of a new game shows of the chosen map: small pictures of the surface and the
/// underground, map difficulty, players and levels. A random map has no picture before the match.
///
/// A picture needs the whole map file, so it is read only when the player has rested on a map, and
/// only once until the game is closed.
class MapFactsPanel : public CIntObject
{
	std::shared_ptr<CPicture> background;
	std::vector<std::shared_ptr<CLabel>> facts;
	std::vector<std::shared_ptr<CLabel>> levelNames;
	std::vector<std::shared_ptr<CPicture>> pictures;
	std::shared_ptr<CMultiLineLabel> explanation;

	std::string shownMap;
	std::string waitingMap;
	uint32_t restedFor = 0;

	void showFacts(const CMapInfo & map);
	void showPictures(const std::vector<mapPreview::LevelColors> & levels);
	void tick(uint32_t msPassed) override;

public:
	explicit MapFactsPanel(const Point & position);

	void showMap(const CMapInfo & map);
};
