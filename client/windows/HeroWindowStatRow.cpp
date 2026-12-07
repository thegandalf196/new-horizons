/*
 * HeroWindowStatRow.cpp, part of VCMI / New Horizons
 * License: GNU General Public License v2.0 or later; see license.txt.
 */
#include "StdInc.h"
#include "CHeroWindow.h"
#include "HeroStatRowLayout.h"
#include "HeroWindowLabelText.h"

#include "../GameEngine.h"
#include "../gui/TextAlignment.h"
#include "../render/IFont.h"
#include "../render/IRenderHandler.h"
#include "../widgets/Images.h"
#include "../widgets/MiscWidgets.h"
#include "../widgets/TextControls.h"
#include "../../lib/GameLibrary.h"
#include "../../lib/texts/CGeneralTextHandler.h"

using heroStatRow::Cell;

namespace
{
Rect cellRect(Cell cell, bool leadership)
{
	const auto & geometry = heroStatRow::cells(leadership)[cell];
	return Rect(geometry.x, heroStatRow::TOP, geometry.width, heroStatRow::HEIGHT);
}

Rect iconRect(Cell cell, bool leadership)
{
	return Rect(heroStatRow::iconLeft(cell, leadership), heroStatRow::iconTop(), heroStatRow::cells(leadership)[cell].iconWidth,
		heroStatRow::ICON_HEIGHT);
}

std::shared_ptr<CLabel> statLabel(Cell cell, bool leadership, int y, const ColorRGBA & color, const std::string & text = "")
{
	return std::make_shared<CLabel>(heroStatRow::textCenter(cell, leadership), y, FONT_SMALL, ETextAlignment::TOPCENTER, color, text);
}

std::shared_ptr<CPicture> statPicture(const char * image, Cell cell, bool leadership)
{
	const auto rect = iconRect(cell, leadership);
	auto picture = std::make_shared<CPicture>(ImagePath::builtin(image), rect.topLeft());
	picture->scaleTo(Point(rect.w, rect.h));
	return picture;
}
}

void CHeroWindow::configureStatRow()
{
	const auto move = [this](const auto & widget, Point point)
	{
		widget->moveTo(pos.topLeft() + point);
	};
	const auto place = [&move](const auto & widget, const Rect & rect)
	{
		move(widget, rect.topLeft());
		widget->pos.w = rect.w;
		widget->pos.h = rect.h;
	};
	leadershipImage = std::make_shared<CAnimImage>(AnimationPath::builtin("NH_hero_leadership_44"), 0, iconRect(Cell::LEADERSHIP, statRowLeadership));
	capabilityIcons.push_back(leadershipImage);
	commandArea = std::make_shared<LRClickableAreaWText>(cellRect(Cell::LEADERSHIP, statRowLeadership), LIBRARY->generaltexth->translate("new-horizons.command.description"));
	leadershipLabel = statLabel(Cell::LEADERSHIP, statRowLeadership, heroStatRow::LABEL_Y, Colors::YELLOW, "Leadership");
	commandValue = statLabel(Cell::LEADERSHIP, statRowLeadership, heroStatRow::VALUE_Y, Colors::WHITE);
	leadershipGrowthValue = statLabel(Cell::LEADERSHIP, statRowLeadership, heroStatRow::VALUE_Y, Colors::GREEN);

	manaOrbImage = statPicture("heroWindow/manaOrb", Cell::MANA, statRowLeadership);
	place(spellPointsArea, cellRect(Cell::MANA, statRowLeadership));
	labels[6]->alignment = ETextAlignment::TOPCENTER;
	move(labels[6], Point(heroStatRow::textCenter(Cell::MANA, statRowLeadership), heroStatRow::LABEL_Y));
	labels[6]->pos.w = 0;
	labels[6]->pos.h = 0;
	labels[6]->setMaxWidth(0);
	labels[6]->setText("Mana");
	manaValue = statLabel(Cell::MANA, statRowLeadership, heroStatRow::VALUE_Y, Colors::WHITE);

	manaRegenImage = statPicture("heroWindow/manaRegen", Cell::REGEN, statRowLeadership);
	manaRegenArea = std::make_shared<LRClickableAreaWText>(cellRect(Cell::REGEN, statRowLeadership), "");
	manaRegenLabel = statLabel(Cell::REGEN, statRowLeadership, heroStatRow::LABEL_Y, Colors::YELLOW,
		LIBRARY->generaltexth->translate("new-horizons.hero.manaRegen.short"));
	manaRegenValue = statLabel(Cell::REGEN, statRowLeadership, heroStatRow::VALUE_Y, Colors::WHITE);

	movementDynamicImage = std::make_shared<CAnimImage>(AnimationPath::builtin("NH_hero_movement_44"), 0, iconRect(Cell::MOVEMENT, statRowLeadership));
	capabilityIcons.push_back(movementDynamicImage);
	movementArea = std::make_shared<LRClickableAreaWText>(cellRect(Cell::MOVEMENT, statRowLeadership), "Movement points");
	movementDynamicLabel = statLabel(Cell::MOVEMENT, statRowLeadership, heroStatRow::LABEL_Y, Colors::YELLOW, "Movement");
	movementValue = statLabel(Cell::MOVEMENT, statRowLeadership, heroStatRow::VALUE_Y, Colors::WHITE);
	movementGrowthValue = statLabel(Cell::MOVEMENT, statRowLeadership, heroStatRow::VALUE_Y, Colors::GREEN);

	visionImage = statPicture("heroWindow/visionTelescope", Cell::VISION, statRowLeadership);
	visionArea = std::make_shared<LRClickableAreaWText>(cellRect(Cell::VISION, statRowLeadership), "Vision radius");
	visionLabel = statLabel(Cell::VISION, statRowLeadership, heroStatRow::LABEL_Y, Colors::YELLOW, "Vision");
	visionValue = statLabel(Cell::VISION, statRowLeadership, heroStatRow::VALUE_Y, Colors::WHITE);
	if(!statRowLeadership)
		hideLeadershipCell();
}

void CHeroWindow::hideLeadershipCell()
{
	// No Leadership: no rating, growth or help area (no dead click target).
	for(const auto & widget : std::initializer_list<std::shared_ptr<CIntObject>>{leadershipImage, commandArea,
		leadershipLabel, commandValue, leadershipGrowthValue})
		if(widget)
			widget->disable();
}

void CHeroWindow::fitStatRow()
{
	// Long labels or values ("Sea Movement", four-digit pools) use the tiny
	// font instead of spilling across the cell dividers.
	const bool leadership = statRowLeadership;
	const auto fit = [leadership](const std::shared_ptr<CLabel> & label, Cell cell)
	{
		if(label)
			heroWindowLabelText::setFittingText(*label, label->getText(), heroStatRow::textWidth(cell, leadership), {FONT_SMALL, FONT_TINY});
	};
	if(leadership)
		fit(leadershipLabel, Cell::LEADERSHIP);
	fit(labels[6], Cell::MANA);
	fit(manaValue, Cell::MANA);
	fit(manaRegenLabel, Cell::REGEN);
	fit(manaRegenValue, Cell::REGEN);
	fit(movementDynamicLabel, Cell::MOVEMENT);
	fit(visionLabel, Cell::VISION);
	fit(visionValue, Cell::VISION);
	// The value and its green growth share one line and one font.
	const auto fitGrowth = [leadership](const std::shared_ptr<CLabel> & value,
		const std::shared_ptr<CLabel> & growth, Cell cell)
	{
		if(!value || !growth)
			return;
		const auto width = [](EFonts font, const std::shared_ptr<CLabel> & label)
		{
			return static_cast<int>(ENGINE->renderHandler().loadFont(font)->getStringWidth(label->getText()));
		};
		const int gap = growth->getText().empty() ? 0 : 4;
		const int small = width(FONT_SMALL, value) + gap + width(FONT_SMALL, growth);
		const auto font = small <= heroStatRow::textWidth(cell, leadership) ? FONT_SMALL : FONT_TINY;
		for(const auto & label : {value, growth})
			if(label->font != font)
			{
				label->font = font;
				label->setText(label->getText());
			}
	};
	if(leadership)
		fitGrowth(commandValue, leadershipGrowthValue, Cell::LEADERSHIP);
	fitGrowth(movementValue, movementGrowthValue, Cell::MOVEMENT);
}
