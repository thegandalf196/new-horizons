/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "../gui/CIntObject.h"

class CFilledTexture;
class CLabel;
class LRClickableAreaWText;
class TransparentFilledRectangle;

/// Score of the tournament and days until its next fight, in a corner of the adventure map.
/// Click or right-click shows the whole schedule.
class TournamentCounter final : public CIntObject
{
	std::shared_ptr<CFilledTexture> background;
	std::shared_ptr<TransparentFilledRectangle> frame;
	std::shared_ptr<CLabel> score;
	std::shared_ptr<CLabel> nextFight;
	std::shared_ptr<LRClickableAreaWText> help;

	void refresh();
	void showAll(Canvas & to) override;
	void show(Canvas & to) override;
	void tick(uint32_t msPassed) override;

public:
	explicit TournamentCounter(const Point & position);
};
