/*
 * OpeningStanceControl.cpp, part of VCMI engine
 * License: GNU General Public License v2.0 or later; see license.txt.
 */
#include "StdInc.h"
#include "OpeningStanceControl.h"
#include "InfoWindows.h"
#include "../battle/NewHorizonsOrderPresentation.h"
#include "../CPlayerInterface.h"
#include "../GameEngine.h"
#include "../GameInstance.h"
#include "media/ISoundPlayer.h"
#include "../render/Colors.h"
#include "../widgets/Images.h"
#include "../widgets/TextControls.h"
#include "render/Canvas.h"
#include "../../lib/CSoundBase.h"
#include "../../lib/callback/CCallback.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/texts/MetaString.h"

namespace
{
constexpr int cellSize = 30;
constexpr int cellStride = 32;
constexpr int rowStride = 31;
constexpr int pictureSize = 26;
constexpr Point captionSize(60, 32);
const ColorRGBA cellShade(45, 31, 20);
const ColorRGBA cellLight(174, 139, 82);
}

OpeningStanceControl::Cell::Cell(OpeningStanceControl & owner_, HeroCommand stance_, const Point & position)
	: CIntObject(LCLICK | SHOW_POPUP | HOVER, position), owner(owner_), stance(stance_)
{
	pos.w = cellSize;
	pos.h = cellSize;
	setRedrawParent(true);
	OBJECT_CONSTRUCTION;
	constexpr int inset = (cellSize - pictureSize) / 2;
	picture = std::make_shared<CAnimImage>(newHorizonsOrderPresentation::icon(stance), 0, 0, inset, inset);
	picture->setScale(Point(pictureSize, pictureSize));
}

void OpeningStanceControl::Cell::refresh()
{
	auto text = MetaString::createFromTextID(owner.chosen == stance
		? "new-horizons.combat.orders.opening.chosen" : "new-horizons.combat.orders.opening.hover");
	text.replaceRawString(newHorizonsOrderPresentation::name(stance));
	const bool shown = isHovered();
	if(shown)
		ENGINE->statusbar()->clearIfMatching(hoverText);
	hoverText = text.toString(&GAME->translator());
	if(shown)
		ENGINE->statusbar()->write(hoverText);
}

void OpeningStanceControl::Cell::clickPressed(const Point & cursorPosition)
{
	if(!owner.hero || owner.hero->getOwner() != GAME->interface()->playerID || owner.hero->openingStance == stance)
		return;
	ENGINE->sound().playSound(soundBase::button);
	// The frame moves when the authority has accepted the choice: show() reads it from the hero.
	GAME->interface()->cb->setOpeningStance(owner.hero, stance);
}

void OpeningStanceControl::Cell::showPopupWindow(const Point & cursorPosition)
{
	if(owner.hero)
		CRClickPopup::createAndPush(newHorizonsOrderPresentation::help(stance,
			heroCommands::standingStanceValues(owner.hero->getHeroOrderRules(), *owner.hero, stance),
			newHorizonsOrderPresentation::text("opening.help")));
}

void OpeningStanceControl::Cell::hover(bool on)
{
	if(on)
		ENGINE->statusbar()->write(hoverText);
	else
		ENGINE->statusbar()->clearIfMatching(hoverText);
}

void OpeningStanceControl::Cell::showAll(Canvas & to)
{
	const bool selected = owner.chosen == stance;
	const Rect r = pos;
	to.drawColorBlended(Rect(r.x + 1, r.y + 1, r.w - 2, r.h - 2), ColorRGBA(0, 0, 0, selected ? 40 : 96));
	to.drawBorder(r, cellShade);
	to.drawLine(Point(r.x, r.y + r.h - 1), Point(r.x + r.w - 1, r.y + r.h - 1), cellLight, cellLight);
	to.drawLine(Point(r.x + r.w - 1, r.y), Point(r.x + r.w - 1, r.y + r.h - 1), cellLight, cellLight);
	CIntObject::showAll(to);
	if(selected)
	{
		to.drawBorder(r, Colors::METALLIC_GOLD);
		to.drawBorder(Rect(r.x + 1, r.y + 1, r.w - 2, r.h - 2), Colors::YELLOW);
	}
	else // The pictures are small, so the frame alone would not tell which one is chosen.
		to.drawColorBlended(Rect(r.x + 1, r.y + 1, r.w - 2, r.h - 2), ColorRGBA(0, 0, 0, 96));
}

OpeningStanceControl::OpeningStanceControl(const Point & position, bool withCaption)
	: CIntObject(0, position)
{
	pos.w = cellStride + cellSize;
	pos.h = cellStride + cellSize;
	setRedrawParent(true);
	OBJECT_CONSTRUCTION;
	if(withCaption)
		caption = std::make_shared<CMultiLineLabel>(Rect(Point(-captionSize.x - 4, (pos.h - captionSize.y) / 2), captionSize),
			FONT_SMALL, ETextAlignment::CENTER, Colors::YELLOW, newHorizonsOrderPresentation::text("opening.caption"));
	const auto & stances = newHorizonsOrderPresentation::shownStances;
	for(size_t i = 0; i < stances.size(); ++i)
		cells.push_back(std::make_shared<Cell>(*this, stances[i],
			Point(cellStride * static_cast<int>(i % 2), cellStride * static_cast<int>(i / 2))));
	if(!withCaption)
		showAsOneRow();
}

void OpeningStanceControl::showAsOneRow()
{
	caption.reset();
	pos.w = rowStride * (static_cast<int>(cells.size()) - 1) + cellSize;
	pos.h = cellSize;
	for(size_t i = 0; i < cells.size(); ++i)
		cells[i]->moveTo(pos.topLeft() + Point(rowStride * static_cast<int>(i), 0));
}

void OpeningStanceControl::setHero(const CGHeroInstance * newHero)
{
	hero = newHero;
	const bool available = hero && heroCommands::standingStanceValues(
		hero->getHeroOrderRules(), *hero, heroCommands::DEFAULT_OPENING_STANCE);
	chosen = available ? hero->openingStance : HeroCommand::NONE;
	for(const auto & cell : cells)
		cell->refresh();
	if(available)
		enable();
	else
		disable();
}

void OpeningStanceControl::show(Canvas & to)
{
	CIntObject::show(to);
	if(!hero || hero->openingStance == chosen)
		return;
	chosen = hero->openingStance;
	for(const auto & cell : cells)
		cell->refresh();
	redraw();
}
