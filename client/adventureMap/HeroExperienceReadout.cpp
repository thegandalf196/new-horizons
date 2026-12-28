/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "HeroExperienceReadout.h"

#include "../GameEngine.h"
#include "../GameInstance.h"
#include "../widgets/TextControls.h"
#include "../windows/HeroExperienceBar.h"
#include "../windows/HeroReadouts.h"
#include "../windows/InfoWindows.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/texts/CGeneralTextHandler.h"

HeroExperienceReadout::HeroExperienceReadout(const CGHeroInstance & hero, infoBarLayout::Experience place)
	: positions(place == infoBarLayout::Experience::OWN_ROW ? infoBarLayout::OWN_ROW : infoBarLayout::IN_STOCK_BOX)
{
	OBJECT_CONSTRUCTION;
	pos.w = positions.bar.right();
	pos.h = positions.barHelp.bottom();
	addUsedEvents(SHOW_POPUP | MOVE);

	const auto readout = heroReadouts::experience(hero);
	const std::string number = std::to_string(hero.level);
	const std::string levelText = GAME->translator().translate("vcmi.wiki.hero.column.level") + " " + number;
	help = levelText + "\n" + readout.help;
	hoverText = levelText + ", " + GAME->translator().translate("core.jktext.6") + " " + readout.value;

	const Rect & field = positions.level;
	const int middle = field.y + field.h / 2;
	if(positions.levelAlone)
		level = std::make_shared<CLabel>(field.right(), middle, FONT_SMALL, ETextAlignment::CENTERRIGHT, Colors::WHITE, number);
	else
		level = std::make_shared<CLabel>(field.x, middle, FONT_SMALL, ETextAlignment::CENTERLEFT, Colors::WHITE, levelText, field.w);
	bar = std::make_shared<HeroExperienceBar>(positions.bar.topLeft(), positions.bar.dimensions());
	bar->setProgress(readout.progress);
}

bool HeroExperienceReadout::receiveEvent(const Point & position, int eventType) const
{
	const Point relative = position - pos.topLeft();
	return positions.barHelp.isInside(relative) || positions.level.isInside(relative);
}

void HeroExperienceReadout::showPopupWindow(const Point & cursorPosition)
{
	CRClickPopup::createAndPush(help);
}

void HeroExperienceReadout::mouseMoved(const Point & cursorPosition, const Point & lastUpdateDistance)
{
	// Written here because the box also writes its text when the mouse enters both at once.
	ENGINE->statusbar()->write(hoverText);
}
