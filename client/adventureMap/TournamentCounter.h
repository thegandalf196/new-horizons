/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "../gui/CIntObject.h"

class CFilledTexture;
class CInfoBar;
class CLabel;
class LRClickableAreaWText;
class TransparentFilledRectangle;

/// Score of the tournament and days until its next fight: a panel upon the info box of the adventure map,
/// or a small box in a corner of the map where the screen has no room for the panel.
/// Click or right-click shows the whole schedule.
class TournamentCounter final : public CIntObject
{
	std::shared_ptr<CFilledTexture> background;
	std::shared_ptr<TransparentFilledRectangle> frame;
	std::shared_ptr<CLabel> score;
	std::shared_ptr<CLabel> nextFight;
	std::shared_ptr<LRClickableAreaWText> help;
	std::shared_ptr<CInfoBar> infoBar; ///< the box below the panel; absent in the corner
	int areaHeight; ///< of the panel upon the info box at its lowest

	TournamentCounter(const Rect & area, const Rect & field, const ColorRGBA & fieldLine);

	void refresh();
	/// The panel ends where the info box begins, and that box grows upward for a hero.
	void fitToInfoBar();
	void placeLines();
	void showAll(Canvas & to) override;
	void show(Canvas & to) override;
	void tick(uint32_t msPassed) override;

public:
	explicit TournamentCounter(const Point & corner);
	TournamentCounter(const Rect & area, std::shared_ptr<CInfoBar> infoBar);
};
