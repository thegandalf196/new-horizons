/*
 * HeroWindowStatRow.cpp, part of VCMI / New Horizons
 * License: GNU General Public License v2.0 or later; see license.txt.
 */
#include "StdInc.h"
#include "CHeroWindow.h"
#include "HeroStatRowLayout.h"
#include "HeroWindowLabelText.h"
#include "SpellPointPresentation.h"
#include "HeroCapabilityText.h"

#include "../GameEngine.h"
#include "../GameInstance.h"
#include "../gui/TextAlignment.h"
#include "../render/IFont.h"
#include "../render/IRenderHandler.h"
#include "../widgets/Images.h"
#include "../widgets/MiscWidgets.h"
#include "../widgets/CComponent.h"
#include "../widgets/TextControls.h"
#include "../../lib/GameLibrary.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/texts/CGeneralTextHandler.h"
#include "../../lib/texts/MetaString.h"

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

void CHeroWindow::createHeroAttributes()
{
	for(int v = 0; v < GameConstants::PRIMARY_SKILLS; ++v)
	{
		auto area = std::make_shared<LRClickableAreaWTextComp>(Rect(30 + 70 * v, 109, 42, 64), ComponentType::PRIM_SKILL);
		area->text = GAME->translator().translate("core.arraytxt", 2+v);
		area->component.subType = PrimarySkill(v);
		MetaString hoverText;
		hoverText.appendTextID("core.heroscrn.1");
		hoverText.replaceTextID("core.priskill", v);
		area->hoverText = hoverText.toString(&GAME->translator());
		primSkillAreas.push_back(area);

		auto value = std::make_shared<CLabel>(53 + 70 * v, 166, FONT_SMALL, ETextAlignment::CENTER);
		primSkillValues.push_back(value);
	}

	primSkillImages.push_back(std::make_shared<CAnimImage>(AnimationPath::builtin("PSKIL42"), 0, 0, 32, 111));
	primSkillImages.push_back(std::make_shared<CAnimImage>(AnimationPath::builtin("PSKIL42"), 1, 0, 102, 111));
	primSkillImages.push_back(std::make_shared<CAnimImage>(AnimationPath::builtin("PSKIL42"), 2, 0, 172, 111));
	primSkillImages.push_back(std::make_shared<CAnimImage>(AnimationPath::builtin("PSKIL42"), 3, 0, 162, 230));
	primSkillImages.push_back(std::make_shared<CAnimImage>(AnimationPath::builtin("PSKIL42"), 4, 0, 20, 230));
	primSkillImages.push_back(std::make_shared<CAnimImage>(AnimationPath::builtin("PSKIL42"), 5, 0, 242, 111));

	specImage = std::make_shared<CAnimImage>(AnimationPath::builtin("UN44"), 0, 0, 18, 180);
	specArea = std::make_shared<LRClickableAreaWText>(Rect(18, 180, 136, 42), LIBRARY->generaltexth->translate("core.heroscrn.27"));
	specName = std::make_shared<CLabel>(69, 205, FONT_SMALL, ETextAlignment::TOPLEFT, Colors::WHITE, "", 104);

	expArea = std::make_shared<LRClickableAreaWText>(Rect(18, 228, 136, 42), LIBRARY->generaltexth->translate("core.heroscrn.9"));
	morale = std::make_shared<MoraleLuckBox>(true, Rect(175, 179, 53, 45));
	luck = std::make_shared<MoraleLuckBox>(false, Rect(233, 179, 53, 45));
	spellPointsArea = std::make_shared<LRClickableAreaWText>(Rect(162,228, 136, 42), LIBRARY->generaltexth->translate("core.heroscrn.22"));

	expValue = std::make_shared<CLabel>(68, 252);
	manaValue = std::make_shared<CLabel>(211, 252);
}

void CHeroWindow::createHeroStatLabels()
{
	// various texts
	labels.push_back(std::make_shared<CLabel>(52, 99, FONT_SMALL, ETextAlignment::CENTER, Colors::YELLOW, LIBRARY->generaltexth->translate("core.jktext.1")));
	labels.push_back(std::make_shared<CLabel>(123, 99, FONT_SMALL, ETextAlignment::CENTER, Colors::YELLOW, LIBRARY->generaltexth->translate("core.jktext.2")));
	labels.push_back(std::make_shared<CLabel>(193, 99, FONT_SMALL, ETextAlignment::CENTER, Colors::YELLOW, LIBRARY->generaltexth->translate("core.jktext.3")));
	labels.push_back(std::make_shared<CLabel>(262, 99, FONT_SMALL, ETextAlignment::CENTER, Colors::YELLOW, LIBRARY->generaltexth->translate("core.jktext.4")));

	labels.push_back(std::make_shared<CLabel>(69, 183, FONT_SMALL, ETextAlignment::TOPLEFT, Colors::YELLOW, LIBRARY->generaltexth->translate("core.jktext.5")));
	labels.push_back(std::make_shared<CLabel>(69, 232, FONT_SMALL, ETextAlignment::TOPLEFT, Colors::YELLOW, LIBRARY->generaltexth->translate("core.jktext.6")));
	labels.push_back(std::make_shared<CLabel>(213, 232, FONT_SMALL, ETextAlignment::TOPLEFT, Colors::YELLOW, LIBRARY->generaltexth->translate("core.jktext.7")));
}

void CHeroWindow::refreshPrimarySkills()
{
	//primary skills support
	const auto growth = curHero->getPrimaryGrowthView();
	for(size_t g=0; g<primSkillAreas.size(); ++g)
	{
		int value = curHero->getPrimSkillLevel(static_cast<PrimarySkill>(g));
		primSkillAreas[g]->component.value = value;
		primSkillValues[g]->setText(std::to_string(value));
		if(growth)
		{
			const auto attribute = static_cast<PrimarySkill>(g);
			if(attribute == PrimarySkill::ATTACK || attribute == PrimarySkill::DEFENSE)
				primSkillAreas[g]->text = "This hero rating affects command strength. It is not added directly to creature Attack or Defense.";
			else if(attribute == PrimarySkill::SPELL_POWER)
				primSkillAreas[g]->text = "Spell Power uses a scaling divisor of " + std::to_string(growth->powerDivisor) + ". Consult spell descriptions and costs in the spellbook.";
			else if(attribute == PrimarySkill::KNOWLEDGE)
				primSkillAreas[g]->text = "Knowledge supplies base mana directly. Skills and artifacts modify the final mana limit shown on this hero screen.";
			if(newHorizonsLayout)
			{
				growthValues[g]->setText("+" + std::to_string(growth->profile.growth[g] + growth->fixedSpecialtyGrowth[g]));
				primSkillAreas[g]->text += " Saved class growth per level: +" + std::to_string(growth->profile.growth[g])
					+ "; specialty growth: +" + std::to_string(growth->fixedSpecialtyGrowth[g])
					+ ". Before caps and extra Skill rolls. Open Hero development for actual last-level gains.";
			}
		}
	}
}

void CHeroWindow::refreshHeroReadout()
{
	if(newHorizonsLayout)
	{
		refreshMiddlePaneReadout();
		alignAttributeReadouts();
		const auto siege = curHero->getSiegeCapabilities();
		legacySiegeValue->setText(siege ? std::to_string(siege->siegeRating) : "--");
		legacySiegeArea->text = heroCapabilityText::siege(*curHero, siege);
		supplyValue->setText(siege ? std::to_string(siege->supplyRating) : "--");
		supplyArea->text = heroCapabilityText::supply(*curHero, siege);
	}
	else
	{
		std::ostringstream expstr;
		expstr << curHero->exp;
		expValue->setText(expstr.str());

		manaValue->setText(spellPointPresentation::readout(curHero->getManaAvailable(),
			curHero->manaLimit(), curHero->getBufferSpellPoints()));
	}
}
