/*
 * NewHorizonsOptionsRows.cpp, part of VCMI / New Horizons
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#include "StdInc.h"
#include "NewHorizonsOptionsRows.h"
#include "NewHorizonsOptionsLayout.h"
#include "CSelectionBase.h"
#include "../CServerHandler.h"
#include "../GameInstance.h"
#include "../render/Colors.h"
#include "../widgets/Buttons.h"
#include "../widgets/Slider.h"
#include "../widgets/TextControls.h"
#include "../windows/InfoWindows.h"
#include "../../lib/GameLibrary.h"
#include "../../lib/StartInfo.h"
#include "../../lib/texts/CGeneralTextHandler.h"

NewHorizonsOptionsRow::NewHorizonsOptionsRow(Point origin)
	: CIntObject(0, origin)
{
}

bool NewHorizonsOptionsRow::hostsNewGame()
{
	return SEL && SEL->getStartInfo() && SEL->screenType == ESelectionScreen::newGame
		&& SEL->getStartInfo()->mode == EStartMode::NEW_GAME
		&& GAME->server().isHost();
}

bool NewHorizonsOptionsRow::canChangeStartOptions()
{
	return hostsNewGame() && GAME->server().newGameMode != NewGameMode::BATTLE;
}

void NewHorizonsOptionsRow::submit(const std::function<void(ExtraOptionsInfo &)> & change)
{
	if(!canChangeStartOptions())
		return;
	auto info = SEL->getStartInfo()->extraOptionsInfo;
	const auto before = info;
	change(info);
	if(info != before)
		GAME->server().setExtraOptionsInfo(info);
}

NewHorizonsSliderRow::NewHorizonsSliderRow(Point origin, Definition rowDefinition)
	: NewHorizonsOptionsRow(origin), definition(std::move(rowDefinition))
{
	OBJECT_CONSTRUCTION;
	pos.w = WIDTH;
	pos.h = height();
	title = std::make_shared<CLabel>(0, 0, FONT_SMALL, ETextAlignment::TOPLEFT, Colors::YELLOW,
		LIBRARY->generaltexth->translate(definition.titleTextId));
	value = std::make_shared<CLabel>(WIDTH, 0, FONT_SMALL, ETextAlignment::TOPRIGHT, Colors::WHITE);
	slider = std::make_shared<CSlider>(Point(0, newHorizonsOptionsLayout::SLIDER_Y), WIDTH, [this](int position)
	{
		submit([this, position](ExtraOptionsInfo & info) { definition.apply(info, position); });
	}, 1, definition.positions, 0, Orientation::HORIZONTAL, CSlider::BLUE);
	slider->setScrollBounds(Rect(0, 0, WIDTH, 28));
	help = std::make_shared<CMultiLineLabel>(Rect(0, newHorizonsOptionsLayout::SLIDER_HELP_Y, WIDTH, definition.helpHeight),
		FONT_TINY, ETextAlignment::TOPLEFT, Colors::WHITE);
	if(!definition.popupTextId.empty())
		addUsedEvents(SHOW_POPUP);
}

void NewHorizonsSliderRow::showPopupWindow(const Point &)
{
	CRClickPopup::createAndPush("{" + LIBRARY->generaltexth->translate(definition.titleTextId) + "}\n\n"
		+ LIBRARY->generaltexth->translate(definition.popupTextId));
}

int NewHorizonsSliderRow::height() const
{
	return newHorizonsOptionsLayout::sliderRowHeight(definition.helpHeight);
}

void NewHorizonsSliderRow::refresh(const StartInfo & start, bool editable)
{
	const int position = definition.position(start);
	if(slider->getValue() != position)
		slider->scrollTo(position, false);
	slider->block(!editable);
	slider->setInputEnabled(editable);
	const auto text = definition.valueText(start, position);
	if(value->getText() != text)
		value->setText(text);
	const auto helpText = definition.helpText(start, position, editable);
	if(help->getText() != helpText)
		help->setText(helpText);
}

NewHorizonsToggleRow::NewHorizonsToggleRow(Point origin, Definition rowDefinition)
	: NewHorizonsOptionsRow(origin), definition(std::move(rowDefinition))
{
	OBJECT_CONSTRUCTION;
	pos.w = definition.width;
	pos.h = height();
	const auto name = LIBRARY->generaltexth->translate(definition.titleTextId);
	const auto description = LIBRARY->generaltexth->translate(definition.helpTextId);
	toggle = std::make_shared<CToggleButton>(Point(0, definition.boxY), AnimationPath::builtin("lobby/checkbox"),
		CButton::tooltip(name, "{" + name + "}\n\n" + description));
	toggle->addCallback([this](bool on)
	{
		if(definition.toggled)
			return definition.toggled(on);
		submit([this, on](ExtraOptionsInfo & info) { definition.apply(info, on); });
	});
	title = std::make_shared<CLabel>(newHorizonsOptionsLayout::TOGGLE_TEXT_X, 3, FONT_SMALL, ETextAlignment::TOPLEFT, Colors::YELLOW, name);
	help = std::make_shared<CMultiLineLabel>(Rect(newHorizonsOptionsLayout::TOGGLE_TEXT_X, newHorizonsOptionsLayout::TOGGLE_HELP_Y,
		definition.width - newHorizonsOptionsLayout::TOGGLE_TEXT_X, definition.helpHeight), FONT_TINY, ETextAlignment::TOPLEFT, Colors::WHITE, description);
}

int NewHorizonsToggleRow::height() const
{
	return newHorizonsOptionsLayout::toggleRowHeight(definition.helpHeight);
}

void NewHorizonsToggleRow::refresh(const StartInfo & start, bool editable)
{
	toggle->setSelectedSilent(definition.enabled(start));
	toggle->block(!editable || (definition.locked && definition.locked(start)));
}
