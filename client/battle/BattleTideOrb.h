/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "../../lib/battle/NewHorizonsElementalTides.h"
#include "../../lib/Point.h"
#include "../../lib/Rect.h"

class BattleInterface;
class Canvas;
class IImage;

/// The Elemental Tides orb in the battlefield sky: drawn behind the creatures
/// and above the hex rows, it gently floats with element-themed motion,
/// cross-fades on round change, and brightens its glow while hovered.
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
	struct OrbImage
	{
		std::shared_ptr<IImage> image;
		bool authored = false;
	};

	BattleInterface & owner;
	std::array<OrbImage, 4> images;
	std::optional<Tide> shown;
	std::optional<Tide> fading;
	uint32_t fadeMs = 0;
	uint32_t ambientMs = 0;
	uint32_t hoverMs = 0;
	bool active = false;
	bool hovered = false;
	std::string statusText;

	std::optional<Tide> currentTide() const;
	Rect localRect() const;
	OrbImage & imageFor(Tide tide);
	Point bobOffset() const;
	void drawOrb(Canvas & canvas, Tide tide, uint8_t alpha);
	void drawGlow(Canvas & canvas, Tide tide, double intensity) const;
	void drawAmbientMotion(Canvas & canvas, Tide tide, double alphaScale) const;
	void refreshStatus();
};
