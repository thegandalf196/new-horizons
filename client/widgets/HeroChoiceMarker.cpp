/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "HeroChoiceMarker.h"
#include "HeroChoiceMarkerLayout.h"
#include "Images.h"
#include "TextControls.h"
#include "../CPlayerInterface.h"
#include "../GameEngine.h"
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

std::string helpText(size_t count)
{
	return countText(count == 1 ? "new-horizons.heroChoice.marker.help.one" : "new-horizons.heroChoice.marker.help", count);
}
}

HeroChoiceMarker::HeroChoiceMarker(const CGHeroInstance * hero, const Rect & portrait, CIntObject & hoverArea, Click click)
	: CIntObject((click == Click::OPENS_CHOICE ? LCLICK : 0) | SHOW_POPUP | HOVER | MOVE, portrait.topLeft())
	, hero(hero)
	, hoverArea(hoverArea)
{
	OBJECT_CONSTRUCTION;
	pos.w = portrait.w;
	pos.h = portrait.h;
	arrow = std::make_shared<CPicture>(ImagePath::builtin("NH_heroChoice_arrow"));
	arrow->moveBy(heroChoiceMarkerLayout::arrowPosition(pos.dimensions(), arrow->pos.dimensions()));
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
	// The mouse may rest on the arrow while its number changes; the next movement writes the new help.
	if(!shownHelp.empty())
		ENGINE->statusbar()->clearIfMatching(shownHelp);
	shownHelp.clear();
	setEnabled(count > 0);
}

Rect HeroChoiceMarker::clickArea() const
{
	return heroChoiceMarkerLayout::clickArea(pos.dimensions(), arrow->pos.dimensions(), shownChoices(hero)) + pos.topLeft();
}

bool HeroChoiceMarker::receiveEvent(const Point & position, int eventType) const
{
	return clickArea().isInside(position);
}

bool HeroChoiceMarker::isOnArrow(const Point & position) const
{
	return shownChoices(hero) > 0 && clickArea().isInside(position);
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
	CRClickPopup::createAndPush(helpText(shownChoices(hero)));
}

void HeroChoiceMarker::mouseMoved(const Point & cursorPosition, const Point & lastUpdateDistance)
{
	// Written here because the area below also writes its text when the mouse enters both at once.
	shownHelp = helpText(shownChoices(hero));
	ENGINE->statusbar()->write(shownHelp);
}

void HeroChoiceMarker::hover(bool on)
{
	if(on)
		return;
	ENGINE->statusbar()->clearIfMatching(shownHelp);
	shownHelp.clear();
	if(hoverArea.isHovered())
		hoverArea.hover(true); // The mouse went from the arrow to the face.
}
