/*
 * ExchangeHeroPanel.cpp, part of VCMI / New Horizons
 * License: GNU General Public License v2.0 or later; see license.txt.
 */
#include "StdInc.h"
#include "ExchangeHeroPanel.h"

#include "ExchangeWindowLayout.h"
#include "HeroCapabilityText.h"
#include "HeroClassLeanIndicator.h"
#include "HeroExperienceBar.h"
#include "HeroPerkSlotPresentation.h"
#include "HeroReadouts.h"
#include "HeroSpecialtyPresentation.h"
#include "HeroWindowLabelText.h"
#include "NewHorizonsPerkBrowser.h"
#include "NewHorizonsPerkHelp.h"
#include "SpellPointPresentation.h"

#include "../GameEngine.h"
#include "../GameInstance.h"
#include "../render/IFont.h"
#include "../render/IRenderHandler.h"
#include "../widgets/CComponentHolder.h"
#include "../widgets/GraphicalPrimitiveCanvas.h"
#include "../widgets/Images.h"
#include "../widgets/MiscWidgets.h"
#include "../widgets/TextControls.h"

#include "../../lib/GameLibrary.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/texts/CGeneralTextHandler.h"
#include "../../lib/texts/MetaString.h"


namespace
{
int exchangeLabelWidth(CLabel & label)
{
	return static_cast<int>(ENGINE->renderHandler().loadFont(label.font)->getStringWidth(label.getText()));
}
}

ExchangeHeroPanel::ExchangeHeroPanel(const CGHeroInstance * hero, int side, bool leadership)
	: CIntObject(0, Point(exchangeLayout::panelLeft(side), 0))
	, hero(hero)
	, side(side)
	, leadership(leadership)
{
	using namespace exchangeLayout;
	OBJECT_CONSTRUCTION;
	pos.w = PANEL_WIDTH;
	pos.h = HEIGHT;
	createHeader();
	createSecondLine();
	createStatRow();
	createSkills();
}

int ExchangeHeroPanel::blockX(int x, int w) const
{
	using namespace exchangeLayout;
	return side == 0 ? x : PANEL_WIDTH - x - w;
}

void ExchangeHeroPanel::setPortraitCallback(std::function<void()> callback)
{
	using namespace exchangeLayout;
	portrait->addClickCallback(std::move(callback));
}

void ExchangeHeroPanel::createHeader()
{
	using namespace exchangeLayout;
	// Portrait on the outer edge, name and class towards the primaries.
	portrait = std::make_shared<CHeroArea>(blockX(4, 58), HEADER_TOP + 6, hero);
	const int nameCenter = blockX(62, NAME_BLOCK_WIDTH - 62) + (NAME_BLOCK_WIDTH - 62) / 2;
	name = std::make_shared<CLabel>(nameCenter, 32, FONT_BIG, ETextAlignment::CENTER, Colors::YELLOW, "", 140);
	title = std::make_shared<CLabel>(nameCenter, 57, FONT_MEDIUM, ETextAlignment::CENTER, Colors::WHITE, "", 140);
	classLean = std::make_shared<HeroClassLeanIndicator>();

	const int primariesLeft = blockX(PRIMARY_LEFT, 4 * PRIMARY_WIDTH);
	for(int i = 0; i < 4; ++i)
	{
		const int left = primariesLeft + i * PRIMARY_WIDTH;
		const int center = left + PRIMARY_WIDTH / 2;
		decorations.push_back(std::make_shared<CLabel>(center, 21, FONT_SMALL, ETextAlignment::CENTER, Colors::YELLOW,
			LIBRARY->generaltexth->translate("core.jktext." + std::to_string(i + 1)), PRIMARY_WIDTH - 2));
		// PSKIL42 keeps Knowledge in frame 5; frame 3 is the spell-point orb.
		decorations.push_back(std::make_shared<CAnimImage>(AnimationPath::builtin("PSKIL42"), i == 3 ? 5 : i, 0, center - 21, 30));
		primaryValues[i] = std::make_shared<CLabel>(center, 80, FONT_SMALL, ETextAlignment::CENTER, Colors::WHITE);
		primaryGrowth[i] = std::make_shared<CLabel>(center, 80, FONT_SMALL, ETextAlignment::CENTER, Colors::GREEN);
		primaryAreas[i] = std::make_shared<LRClickableAreaWTextComp>(Rect(left, HEADER_TOP, PRIMARY_WIDTH, HEADER_HEIGHT), ComponentType::PRIM_SKILL);
		primaryAreas[i]->component.subType = PrimarySkill(i);
		MetaString hoverText;
		hoverText.appendTextID("core.heroscrn.1");
		hoverText.replaceTextID("core.priskill", i);
		primaryAreas[i]->hoverText = hoverText.toString(&GAME->translator());
	}
}

void ExchangeHeroPanel::createSecondLine()
{
	using namespace exchangeLayout;
	const int specialtyLeft = blockX(0, SPECIALTY_WIDTH);
	specialtyImage = std::make_shared<CAnimImage>(AnimationPath::builtin("UN44"), 0, 0, specialtyLeft + 2, LINE2_TOP);
	decorations.push_back(std::make_shared<CLabel>(specialtyLeft + 91, LINE2_TOP + 4, FONT_SMALL, ETextAlignment::TOPCENTER,
		Colors::YELLOW, LIBRARY->generaltexth->translate("core.jktext.5"), 88));
	specialtyName = std::make_shared<CLabel>(specialtyLeft + 91, LINE2_TOP + 22, FONT_SMALL, ETextAlignment::TOPCENTER, Colors::WHITE, "", 88);
	specialtyArea = std::make_shared<LRClickableAreaWText>(Rect(specialtyLeft, LINE2_TOP, SPECIALTY_WIDTH, LINE_HEIGHT),
		LIBRARY->generaltexth->translate("core.heroscrn.27"));

	const int experienceLeft = blockX(EXPERIENCE_LEFT, EXPERIENCE_WIDTH);
	decorations.push_back(std::make_shared<CAnimImage>(AnimationPath::builtin("PSKIL42"), 4, 0, experienceLeft + 2, LINE2_TOP + 2));
	decorations.push_back(std::make_shared<CLabel>(experienceLeft + 50, LINE2_TOP + 4, FONT_SMALL, ETextAlignment::TOPLEFT,
		Colors::YELLOW, LIBRARY->generaltexth->translate("core.jktext.6"), 100));
	experienceValue = std::make_shared<CLabel>(experienceLeft + EXPERIENCE_WIDTH - 8, LINE2_TOP + 4, FONT_SMALL, ETextAlignment::TOPRIGHT, Colors::WHITE, "", 120);
	experienceBar = std::make_shared<HeroExperienceBar>(Point(experienceLeft + 50, LINE2_TOP + 26), Point(220, 12));
	experienceArea = std::make_shared<LRClickableAreaWText>(Rect(experienceLeft, LINE2_TOP, EXPERIENCE_WIDTH, LINE_HEIGHT),
		LIBRARY->generaltexth->translate("core.heroscrn.9"));

	// Morale and Luck keep their reading order; the pair sits on the panel's inner edge.
	const int cellsLeft = blockX(CELL_LEFT, 2 * CELL_WIDTH);
	morale = std::make_shared<MoraleLuckBox>(true, Rect(cellsLeft, LINE2_TOP, CELL_WIDTH, LINE_HEIGHT), true);
	luck = std::make_shared<MoraleLuckBox>(false, Rect(cellsLeft + CELL_WIDTH, LINE2_TOP, CELL_WIDTH, LINE_HEIGHT), true);
}

void ExchangeHeroPanel::createStatRow()
{
	using namespace exchangeLayout;
	const int rowLeft = blockX(0, heroStatRow::WIDTH) - heroStatRow::LEFT;
	const auto cellRect = [&](heroStatRow::Cell cell)
	{
		const auto & geometry = heroStatRow::cells(leadership)[cell];
		return Rect(rowLeft + geometry.x, STAT_TOP, geometry.width, STAT_HEIGHT);
	};
	const auto iconRect = [&](heroStatRow::Cell cell)
	{
		return Rect(rowLeft + heroStatRow::iconLeft(cell, leadership), heroStatRow::iconTop() + STAT_SHIFT_Y,
			heroStatRow::cells(leadership)[cell].iconWidth, heroStatRow::ICON_HEIGHT);
	};
	const auto label = [&](heroStatRow::Cell cell, int y, const ColorRGBA & color, const std::string & text)
	{
		return std::make_shared<CLabel>(rowLeft + heroStatRow::textCenter(cell, leadership), y + STAT_SHIFT_Y,
			FONT_SMALL, ETextAlignment::TOPCENTER, color, text);
	};
	const auto picture = [&](const char * image, heroStatRow::Cell cell) -> std::shared_ptr<CIntObject>
	{
		const auto rect = iconRect(cell);
		auto result = std::make_shared<CPicture>(ImagePath::builtin(image), rect.topLeft());
		result->scaleTo(Point(rect.w, rect.h));
		return result;
	};
	const std::array<std::string, heroStatRow::COUNT> names = {"Leadership", "Mana",
		LIBRARY->generaltexth->translate("new-horizons.hero.manaRegen.short"), "Movement", "Vision"};
	for(size_t index = 0; index < heroStatRow::COUNT; ++index)
	{
		const auto cell = static_cast<heroStatRow::Cell>(index);
		if(cell == heroStatRow::LEADERSHIP && !leadership)
			continue; // No Leadership matches omit the cell entirely.
		auto & stat = statRow[index];
		if(cell == heroStatRow::LEADERSHIP)
			stat.icon = std::make_shared<CAnimImage>(AnimationPath::builtin("NH_hero_leadership_44"), 0, iconRect(cell));
		else if(cell == heroStatRow::MOVEMENT)
			stat.icon = std::make_shared<CAnimImage>(AnimationPath::builtin("NH_hero_movement_44"), 0, iconRect(cell));
		else
			stat.icon = picture(cell == heroStatRow::MANA ? "heroWindow/manaOrb"
				: cell == heroStatRow::REGEN ? "heroWindow/manaRegen" : "heroWindow/visionTelescope", cell);
		stat.label = label(cell, heroStatRow::LABEL_Y, Colors::YELLOW, names[index]);
		stat.value = label(cell, heroStatRow::VALUE_Y, Colors::WHITE, "");
		stat.growth = label(cell, heroStatRow::VALUE_Y, Colors::GREEN, "");
		stat.area = std::make_shared<LRClickableAreaWText>(cellRect(cell), names[index]);
		heroWindowLabelText::setFittingText(*stat.label, names[index], heroStatRow::textWidth(cell, leadership), {FONT_SMALL, FONT_TINY});
	}

	// Siege and Supply under Morale and Luck.
	const int cellsLeft = blockX(CELL_LEFT, 2 * CELL_WIDTH);
	for(auto * cell : {&siege, &supply})
	{
		const int left = cellsLeft + (cell == &siege ? 0 : CELL_WIDTH);
		cell->icon = std::make_shared<CAnimImage>(AnimationPath::builtin(cell == &siege ? "NH_capability_siege_32" : "NH_capability_supply_32"),
			0, Rect(left + 2, STAT_TOP + 4, 30, 30));
		cell->value = std::make_shared<CLabel>(left + 40, STAT_TOP + STAT_HEIGHT / 2, FONT_SMALL, ETextAlignment::CENTER, Colors::WHITE);
		cell->area = std::make_shared<LRClickableAreaWText>(Rect(left, STAT_TOP, CELL_WIDTH, STAT_HEIGHT),
			std::string(cell == &siege ? "Siege" : "Supply") + " rating available to this hero");
	}
}

void ExchangeHeroPanel::createSkills()
{
	using namespace exchangeLayout;
	const int left = blockX(0, SKILLS_WIDTH);
	decorations.push_back(std::make_shared<CLabel>(left + 4, BODY_TOP + 1, FONT_SMALL, ETextAlignment::TOPLEFT,
		Colors::YELLOW, "Skills / learned perks", SKILLS_WIDTH - 8));
	for(size_t row = 0; row < skills.size(); ++row)
	{
		const int y = SKILL_ROW_TOP + static_cast<int>(row) * SKILL_ROW_HEIGHT;
		auto & skill = skills[row];
		skill.skill = std::make_shared<CSecSkillPlace>(Point(left + 2, y + 2), CSecSkillPlace::ImageSize::SMALL);
		skill.skill->setClickPressedCallback([this, row](CComponentHolder & skillArea, const Point & cursorPosition)
		{
			// As in the hero window: Skills with perks open their perk browser.
			if(openNewHorizonsPerkBrowser(*hero, row))
				return;
			if(!skillArea.text.empty())
				static_cast<LRClickableAreaWTextComp &>(skillArea).LRClickableAreaWTextComp::clickPressed(cursorPosition);
		});
		skill.rank = std::make_shared<CLabel>(left + 38, y + 2, FONT_SMALL, ETextAlignment::TOPLEFT, Colors::WHITE, "", SKILL_NAME_WIDTH - 40);
		skill.name = heroWindowLabelText::makeSkillName(*this, Point(left + 38, y + 18), SKILL_NAME_WIDTH - 40, true);
		for(size_t ability = 0; ability < 3; ++ability)
		{
			const int x = left + SKILL_NAME_WIDTH + 2 + static_cast<int>(ability) * (PERK_SLOT_WIDTH + 2);
			skill.lentPerkFrames[ability] = std::make_shared<TransparentFilledRectangle>(Rect(x, y + 2, PERK_SLOT_WIDTH, PERK_SLOT_WIDTH),
				lentPerkLook::FILL, lentPerkLook::FRAME);
			skill.perkIcons[ability] = std::make_shared<CAnimImage>(AnimationPath::builtin("NH_perk_neutral"), 0, Rect(x + 2, y + 4, 28, 28));
			skill.perkIcons[ability]->setScale(Point(28, 28));
			skill.perkAreas[ability] = std::make_shared<LRClickableAreaWText>(Rect(x, y + 2, PERK_SLOT_WIDTH, PERK_SLOT_WIDTH), "");
		}
	}
}

void ExchangeHeroPanel::centerValueAndGrowth(StatCell & cell, int center, int y)
{
	using namespace exchangeLayout;
	// The value and its green growth read as one centred group.
	const int baseWidth = exchangeLabelWidth(*cell.value);
	const int growthWidth = cell.growth->getText().empty() ? 0 : exchangeLabelWidth(*cell.growth);
	const int gap = growthWidth ? 4 : 0;
	const int left = center - (baseWidth + gap + growthWidth) / 2;
	cell.value->moveTo(pos.topLeft() + Point(left + baseWidth / 2, y));
	cell.growth->moveTo(pos.topLeft() + Point(left + baseWidth + gap + growthWidth / 2, y));
}

void ExchangeHeroPanel::refresh()
{
	using namespace exchangeLayout;
	name->setText(GAME->translator().translate(hero->getNameTextID()));
	MetaString titleText;
	titleText.appendTextID("core.genrltxt.342");
	titleText.replaceNumber(hero->level);
	titleText.replaceTextID(hero->getClassNameTextID());
	heroWindowLabelText::setTitle(*title, titleText.toString(&GAME->translator()), true);
	classLean->setHero(*hero, *title);

	const int primariesLeft = blockX(PRIMARY_LEFT, 4 * PRIMARY_WIDTH);
	for(int i = 0; i < 4; ++i)
	{
		const auto readout = heroReadouts::primary(*hero, i, true);
		primaryAreas[i]->component.value = hero->getPrimSkillLevel(static_cast<PrimarySkill>(i));
		primaryAreas[i]->text = readout.help;
		primaryValues[i]->setText(readout.value);
		primaryGrowth[i]->setText(readout.growth);
		StatCell column{nullptr, nullptr, primaryValues[i], primaryGrowth[i], nullptr};
		centerValueAndGrowth(column, primariesLeft + i * PRIMARY_WIDTH + PRIMARY_WIDTH / 2, 80);
	}

	const auto specialty = heroSpecialtyPresentation(*hero);
	specialtyImage->setAnimationPath(specialty.animation(), specialty.frame());
	specialtyImage->setScale(Point(44, 44));
	specialtyArea->text = specialty.description;
	specialtyArea->details = specialty.details;
	specialtyArea->hoverText = specialty.name;
	heroWindowLabelText::setSpecialtyName(*specialtyName, specialty.name, true);

	const auto experience = heroReadouts::experience(*hero);
	experienceValue->setText(experience.value);
	experienceBar->setProgress(experience.progress);
	experienceArea->text = experience.help;

	morale->set(hero);
	luck->set(hero);
	const auto capabilities = hero->getSiegeCapabilities();
	siege.value->setText(capabilities ? std::to_string(capabilities->siegeRating) : "--");
	siege.area->text = heroCapabilityText::siege(*hero, capabilities);
	supply.value->setText(capabilities ? std::to_string(capabilities->supplyRating) : "--");
	supply.area->text = heroCapabilityText::supply(*hero, capabilities);

	refreshStatRow();
	refreshSkills();
	redraw();
}

void ExchangeHeroPanel::refreshStatRow()
{
	using namespace exchangeLayout;
	const int rowLeft = blockX(0, heroStatRow::WIDTH) - heroStatRow::LEFT;
	const auto show = [&](heroStatRow::Cell cell, const heroReadouts::Cell & readout)
	{
		auto & stat = statRow[cell];
		if(!stat.value)
			return;
		stat.value->setText(readout.value);
		stat.growth->setText(readout.growth);
		stat.area->text = readout.help;
		// Long values ("Sea Movement", four-digit pools) use the tiny font in their cell.
		const int width = heroStatRow::textWidth(cell, leadership);
		const auto font = exchangeLabelWidth(*stat.value) + (readout.growth.empty() ? 0 : 4 + exchangeLabelWidth(*stat.growth)) <= width ? FONT_SMALL : FONT_TINY;
		for(const auto & label : {stat.value, stat.growth})
		{
			label->font = font;
			label->setText(label->getText());
		}
		centerValueAndGrowth(stat, rowLeft + heroStatRow::textCenter(cell, leadership), heroStatRow::VALUE_Y + STAT_SHIFT_Y);
	};
	if(leadership)
		show(heroStatRow::LEADERSHIP, heroReadouts::leadership(*hero));
	heroReadouts::Cell mana;
	mana.value = spellPointPresentation::readout(hero->getManaAvailable(), hero->manaLimit(), hero->getBufferSpellPoints());
	mana.help = spellPointPresentation::tooltip(hero->getManaAvailable(), hero->manaLimit(), hero->getBufferSpellPoints());
	show(heroStatRow::MANA, mana);
	show(heroStatRow::REGEN, heroReadouts::manaRegeneration(*hero));
	const auto movement = heroReadouts::movement(*hero);
	std::static_pointer_cast<CAnimImage>(statRow[heroStatRow::MOVEMENT].icon)->setAnimationPath(AnimationPath::builtin(movement.icon), 0);
	heroWindowLabelText::setFittingText(*statRow[heroStatRow::MOVEMENT].label, movement.label,
		heroStatRow::textWidth(heroStatRow::MOVEMENT, leadership), {FONT_SMALL, FONT_TINY});
	show(heroStatRow::MOVEMENT, movement);
	show(heroStatRow::VISION, heroReadouts::vision(*hero));
}

void ExchangeHeroPanel::refreshSkills()
{
	using namespace exchangeLayout;
	for(size_t row = 0; row < skills.size(); ++row)
	{
		auto & skill = skills[row];
		if(row < hero->secSkills.size())
		{
			const auto id = hero->secSkills[row].first;
			const int level = hero->getSecSkillLevel(id);
			skill.skill->setSkillForHero(*hero, id, level);
			skill.rank->setText(GAME->translator().translate("core.skilllev", level - 1));
			heroWindowLabelText::setSkillName(*skill.name, newHorizonsPerkHelp::skillLabel(hero, id), true);
		}
		else
		{
			skill.skill->setSkill(SecondarySkill::NONE);
			skill.rank->setText("");
			skill.name->setText("");
		}
		for(size_t ability = 0; ability < 3; ++ability)
		{
			const auto slot = heroPerkSlotView(*hero, row, ability);
			if(slot.icon)
				skill.perkIcons[ability]->setAnimationPath(AnimationPath::builtin(*slot.icon), 0);
			skill.perkIcons[ability]->setEnabled(slot.icon.has_value());
			skill.lentPerkFrames[ability]->setEnabled(slot.lent);
			skill.perkAreas[ability]->text = slot.text;
			skill.perkAreas[ability]->details = slot.details;
			skill.perkAreas[ability]->hoverText = slot.hint;
			skill.perkAreas[ability]->setEnabled(slot.shown);
		}
	}
}
