/*
 * CMinimap.h, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#pragma once

#include "../gui/CIntObject.h"

class ColorRGBA;
using FowTilesType = std::set<int3>;

class Canvas;
class CMinimap;
class IImage;

class CMinimapInstance : public CIntObject
{
	std::unique_ptr<Canvas> minimap;
	int level;
	std::vector<bool> remembered; ///< tiles shown darkened, by row. Empty when the match does not tell them apart

	/// colour of the land or owner, before remembered land is darkened
	ColorRGBA getLandColor(const int3 & pos, bool minimapShowHeroes) const;

	//get color of selected tile on minimap
	//minimapShowHeroes is passed in rather than read here: it is a settings lookup,
	//and redrawMinimap() calls this once per tile of the entire map
	ColorRGBA getTileColor(const int3 & pos, bool minimapShowHeroes) const;

public:
	void redrawMinimap();
	CMinimapInstance(const Point & position, const Point & dimensions, int level);
	~CMinimapInstance();

	void showAll(Canvas & to) override;
	void refreshTile(const int3 & pos, bool minimapShowHeroes);
	/// Redraws the tiles that came into sight or went out of it. Returns whether there were any.
	bool refreshSight(bool minimapShowHeroes);
};

/// Minimap which is displayed at the right upper corner of adventure map
class CMinimap : public CIntObject
{
	std::shared_ptr<CPicture> aiShield; //the graphic displayed during AI turn
	std::shared_ptr<CMinimapInstance> minimap;
	std::shared_ptr<IImage> heroIcon;

	Rect screenArea;
	int level;
	uint64_t sightRevision = 0; ///< what is seen now, as the minimap shows it
	uint64_t memoryRevision = 0; ///< what the player remembers, as the minimap shows it

	void gesturePanning(const Point & initialPosition, const Point & currentPosition, const Point & lastUpdateDistance) override;
	void clickPressed(const Point & cursorPosition) override;
	void showPopupWindow(const Point & cursorPosition) override;
	void hover(bool on) override;
	void mouseDragged(const Point & cursorPosition, const Point & lastUpdateDistance) override;
	std::vector<ObjectInstanceID> getVisibleHeroes();
	/// Brings the picture up to date with what is seen and remembered now. Returns whether it changed.
	bool followSight();

	/// relocates center of adventure map screen to currently hovered tile
	void moveAdvMapSelection(const Point & positionGlobal);

protected:
	/// computes coordinates of tile below cursor pos
	int3 pixelToTile(const Point & cursorPos) const;

	/// computes position of tile within minimap instance
	Point tileToPixels(const int3 & position) const;

public:
	explicit CMinimap(const Rect & position);

	void onMapViewMoved(const Rect & visibleArea, int mapLevel);
	void update();
	void setAIRadar(bool on);

	void showAll(Canvas & to) override;
	void tick(uint32_t msPassed) override;

	void updateTiles(const FowTilesType & positions);
};

