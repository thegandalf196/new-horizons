/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "InfoBarLayout.h"
#include "../widgets/MiscWidgets.h"

class CLabel;
class HeroExperienceBar;

/// Level and progress to the next level of the hero in the info box. A left click is left to the box.
class HeroExperienceReadout : public CHoverableArea
{
	const infoBarLayout::ExperiencePositions & positions;
	std::string help;
	std::shared_ptr<CLabel> level;
	std::shared_ptr<HeroExperienceBar> bar;

	bool receiveEvent(const Point & position, int eventType) const override;

public:
	HeroExperienceReadout(const CGHeroInstance & hero, infoBarLayout::Experience place);

	void showPopupWindow(const Point & cursorPosition) override;
	void mouseMoved(const Point & cursorPosition, const Point & lastUpdateDistance) override;
};
