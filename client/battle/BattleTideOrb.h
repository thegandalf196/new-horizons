/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "TideOrbTimeline.h"
#include "../../lib/battle/NewHorizonsElementalTides.h"
#include "../../lib/Point.h"
#include "../../lib/Rect.h"

class BattleInterface;
class Canvas;
class IImage;

/// The Elemental Tides orb in the battlefield sky: drawn behind the creatures
/// and above the hex rows at a fixed position. Its painted contents swirl
/// through pre-rendered frames; it materialises after the battlefield is up,
/// hands over to the next tide's orb at a round change, and glows on hover.
/// It owns no widget and takes input only inside its own rectangle, which lies
/// outside every hex.
class BattleTideOrb
{
public:
	using Tide = newHorizonsElementalTides::Tide;

	explicit BattleTideOrb(BattleInterface & owner);
	~BattleTideOrb();

	void tick(uint32_t msPassed);
	/// 'canvas' is the battlefield canvas in battlefield-local coordinates.
	void render(Canvas & canvas);
	/// 'fieldOrigin' is the battlefield's absolute top-left.
	bool contains(const Point & cursor, const Point & fieldOrigin) const;
	void hover(bool on);
	void showPopup() const;

private:
	struct OrbArt
	{
		std::shared_ptr<IImage> swirl; ///< frame sheet; null when only the still is available
		std::shared_ptr<IImage> still;
		bool authored = false;
		int size = 0; ///< frame size the art is currently scaled for
	};

	BattleInterface & owner;
	TideOrbTimeline timeline;
	std::array<OrbArt, 4> art;
	std::optional<Tide> shown;
	uint32_t ambientMs = 0;
	uint32_t hoverMs = 0;
	bool active = false;
	bool hovered = false;
	std::string statusText;

	std::optional<Tide> currentTide() const;
	Rect localRect() const;
	OrbArt & artFor(Tide tide);
	void drawOrb(Canvas & canvas, const TideOrbTimeline::View & view, double alphaScale);
	void drawGlow(Canvas & canvas, Tide tide, double intensity, double radiusScale) const;
	void refreshStatus();
};
