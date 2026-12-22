/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "HeroChoiceMarker.h"
#include "Images.h"
#include "TextControls.h"
#include "../CPlayerInterface.h"
#include "../GameInstance.h"
#include "../render/Colors.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/texts/MetaString.h"

HeroChoiceMarker::HeroChoiceMarker(const CGHeroInstance * hero, const Rect & portrait)
	: CIntObject(LCLICK, portrait.topLeft())
	, hero(hero)
{
	OBJECT_CONSTRUCTION;
	// The box that shows a unit's number on the battlefield.
	box = std::make_shared<CPicture>(ImagePath::builtin("combatUnitNumberWindowDefault"));
	number = std::make_shared<CLabel>(box->pos.w / 2, box->pos.h / 2, FONT_TINY, ETextAlignment::CENTER, Colors::WHITE);
	pos.w = box->pos.w;
	pos.h = box->pos.h;
	moveBy(Point(portrait.w - pos.w, portrait.h - pos.h));
	update();
}

void HeroChoiceMarker::setHero(const CGHeroInstance * newHero)
{
	hero = newHero;
	update();
}

static size_t shownChoices(const CGHeroInstance * hero)
{
	const bool own = hero && GAME->interface() && hero->getOwner() == GAME->interface()->playerID;
	return own ? hero->getChoices().count() : 0;
}

void HeroChoiceMarker::update()
{
	const size_t count = shownChoices(hero);
	number->setText(std::to_string(count));
	setEnabled(count > 0);
}

std::string HeroChoiceMarker::describe(const std::string & portraitText, const CGHeroInstance & hero)
{
	const size_t count = shownChoices(&hero);
	if(!count)
		return portraitText;
	auto text = MetaString::createFromTextID("new-horizons.heroChoice.marker");
	text.replaceNumber(static_cast<int64_t>(count));
	return portraitText + " / " + text.toString(&GAME->translator());
}

void HeroChoiceMarker::clickPressed(const Point & cursorPosition)
{
	GAME->interface()->openHeroChoice(hero);
}
