/*
 * CResDataBar.h, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#pragma once

#include "../gui/CIntObject.h"
#include "../../lib/filesystem/ResourcePath.h"

class IImage;
class CAnimation;
class ResourceSet;

/// Resources bar which shows information about how many gold, crystals,... you have
/// Current date is displayed too
class CResDataBar : public CIntObject
{
	std::string buildDateString();

	std::shared_ptr<IImage> background;
	void drawBackground(Canvas & to) const;
	void drawAdventure(Canvas & to, const ResourceSet & income);
	void drawAdventureDate(Canvas & to);
	void drawAdditionalAdventureResources(Canvas & to, const ResourceSet & income);
	std::shared_ptr<CAnimation> resourceIcons;
	bool adventureLayout = false;
	bool additionalAdventureResource = false;
	Rect adventureDateArea;
	int resourceSectionWidth() const;

	std::map<GameResID, Point> resourcePositions;
	std::optional<Point> datePosition;

public:

	/// For dynamically-sized UI windows, e.g. adventure map interface
	CResDataBar(const ImagePath & imageName, const Point & position);

	/// For fixed-size UI windows, e.g. CastleInterface
	CResDataBar(const ImagePath & defname, int x, int y, int offx, int offy, int resdist, int datedist);

	static int adventureWidth(int availableWidth);
	static int adventureMapAreaWidth(int footerWidth);
	static int adventureLeftOffset(int footerWidth, int reserve);
	void setAdventureLayout(const Point & size, int reserve);
	void setAdditionalAdventureLayout(int height);
	void setHeight(int height);
	void setDatePosition(const Point & position);
	void setResourcePosition(const GameResID & resource, const Point & position);

	void setPlayerColor(PlayerColor player);
	void showPopupWindow(const Point & cursorPosition) override;
	void show(Canvas & to) override;
	void showAll(Canvas & to) override;
};

