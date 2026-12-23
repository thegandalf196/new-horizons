/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "HeroChoiceMarker.h"
#include "Images.h"
#include "TextControls.h"
#include "../CPlayerInterface.h"
#include "../GameInstance.h"
#include "../render/Colors.h"
#include "../windows/InfoWindows.h"
#include "../../lib/GameLibrary.h"
#include "../../lib/entities/hero/CHeroHandler.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/mapObjects/army/CCommanderInstance.h"
#include "../../lib/texts/MetaString.h"

namespace
{
/// The arrow is narrow beside its stem, so the digits may stand close to it.
constexpr int DIGIT_GAP = -1;
constexpr int DIGITS_WIDTH = 15; ///< two digits with their outline

const std::array<Point, 4> & outlineOffsets()
{
	static const std::array<Point, 4> offsets = {Point(-1, 0), Point(1, 0), Point(0, -1), Point(0, 1)};
	return offsets;
}

/// A commander's levels are offered one at a time, so its later ones are not in the hero's queue.
size_t commanderLevelsBeyondQueue(const CGHeroInstance & hero)
{
	const auto * commander = hero.getCommander();
	if(!commander)
		return 0;
	size_t levels = 0;
	while(commander->level + levels < LIBRARY->heroh->maxSupportedLevel()
		&& commander->getTotalExperience() >= LIBRARY->heroh->reqExp(static_cast<ui32>(commander->level + 1 + levels)))
		++levels;
	const auto & current = hero.getChoices().current;
	const bool firstIsQueued = current && current->kind == HeroChoiceKind::COMMANDER;
	return levels - (firstIsQueued && levels > 0 ? 1 : 0);
}

size_t shownChoices(const CGHeroInstance * hero)
{
	const bool own = hero && GAME->interface() && hero->getOwner() == GAME->interface()->playerID;
	return own ? hero->getChoices().count() + commanderLevelsBeyondQueue(*hero) : 0;
}

std::string countText(const std::string & textID, size_t count)
{
	auto text = MetaString::createFromTextID(textID);
	text.replaceNumber(static_cast<int64_t>(count));
	return text.toString(&GAME->translator());
}
}

HeroChoiceMarker::HeroChoiceMarker(const CGHeroInstance * hero, const Rect & portrait, Click click)
	: CIntObject(click == Click::OPENS_CHOICE ? LCLICK | SHOW_POPUP : SHOW_POPUP, portrait.topLeft())
	, hero(hero)
{
	OBJECT_CONSTRUCTION;
	pos.w = portrait.w;
	pos.h = portrait.h;
	arrow = std::make_shared<CPicture>(ImagePath::builtin("NH_heroChoice_arrow"));
	arrow->moveBy(Point(pos.w - arrow->pos.w - 1, pos.h - arrow->pos.h - 1));
	const Point digits(pos.w - arrow->pos.w - 2 - DIGIT_GAP, pos.h - arrow->pos.h / 2 - 1);
	for(const auto & offset : outlineOffsets())
		number.push_back(std::make_shared<CLabel>(digits.x + offset.x, digits.y + offset.y, FONT_SMALL, ETextAlignment::CENTERRIGHT, Colors::BLACK));
	number.push_back(std::make_shared<CLabel>(digits.x, digits.y, FONT_SMALL, ETextAlignment::CENTERRIGHT, Colors::WHITE));
	update();
}

void HeroChoiceMarker::setHero(const CGHeroInstance * newHero)
{
	hero = newHero;
	update();
}

void HeroChoiceMarker::update()
{
	const size_t count = shownChoices(hero);
	for(const auto & label : number)
		label->setText(std::to_string(count));
	setEnabled(count > 0);
}

Rect HeroChoiceMarker::markedArea() const
{
	return Rect(arrow->pos.x - DIGITS_WIDTH, arrow->pos.y, arrow->pos.w + DIGITS_WIDTH, arrow->pos.h);
}

bool HeroChoiceMarker::receiveEvent(const Point & position, int eventType) const
{
	return eventType == SHOW_POPUP ? markedArea().isInside(position) : pos.isInside(position);
}

bool HeroChoiceMarker::isMarkedPortrait(const Point & position) const
{
	return shownChoices(hero) > 0 && pos.isInside(position);
}

std::string HeroChoiceMarker::describe(const std::string & portraitText, const CGHeroInstance & hero)
{
	const size_t count = shownChoices(&hero);
	return count ? portraitText + " / " + countText("new-horizons.heroChoice.marker", count) : portraitText;
}

void HeroChoiceMarker::clickPressed(const Point & cursorPosition)
{
	GAME->interface()->openHeroChoice(hero);
}

void HeroChoiceMarker::showPopupWindow(const Point & cursorPosition)
{
	const size_t count = shownChoices(hero);
	CRClickPopup::createAndPush(countText(count == 1 ? "new-horizons.heroChoice.marker.help.one" : "new-horizons.heroChoice.marker.help", count));
}
