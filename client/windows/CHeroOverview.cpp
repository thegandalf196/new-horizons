/*
 * CHeroOverview.cpp, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#include "StdInc.h"
#include "CHeroOverview.h"

#include "../CPlayerInterface.h"
#include "../GameEngine.h"
#include "../GameInstance.h"
#include "render/Canvas.h"
#include "render/Colors.h"
#include "render/IImage.h"
#include "render/RenderHandler.h"
#include "../widgets/CComponentHolder.h"
#include "../widgets/Slider.h"
#include "../widgets/Images.h"
#include "../widgets/TextControls.h"
#include "../widgets/GraphicalPrimitiveCanvas.h"
#include "../widgets/MiscWidgets.h"
#include "events/InputHandler.h"

#include "../../lib/IGameSettings.h"
#include "../../lib/entities/artifact/ArtifactPopupText.h"
#include "../../lib/entities/artifact/CArtifact.h"
#include "../../lib/entities/hero/CHeroHandler.h"
#include "../../lib/entities/hero/CHeroClass.h"
#include "../../lib/spells/CSpellHandler.h"
#include "../../lib/texts/CGeneralTextHandler.h"
#include "../../lib/CCreatureHandler.h"
#include "../../lib/CSkillHandler.h"
#include "../../lib/GameLibrary.h"


CHeroOverview::CHeroOverview(const HeroTypeID & h)
	: CHeroOverview(h, heroStartingPreview(h))
{
}

CHeroOverview::CHeroOverview(const HeroTypeID & h, HeroStartingPreview preview)
	: CWindowObject(BORDERED | RCLICK_POPUP), hero { h }, starting(std::move(preview))
{
	OBJECT_CONSTRUCTION;

	heroIdx = hero.getNum();

	pos = Rect(0, 0, 600, 485);

	genBackground();
	genControls();

	center();
}

void CHeroOverview::genBackground()
{
	backgroundTexture = std::make_shared<CFilledTexture>(ImagePath::builtin("DIBOXBCK"), pos);
	updateShadow();
}

void CHeroOverview::genControls()
{
	Rect r = Rect();

	labelTitle = std::make_shared<CLabel>(pos.w / 2 + 8, 21, FONT_MEDIUM, ETextAlignment::CENTER, Colors::YELLOW,
		LIBRARY->generaltexth->allTexts[77] + (starting.defaultProfile ? " (default starting profile)" : ""));

	// hero image
	r = Rect(borderOffset, borderOffset + yOffset, 58, 64);
	backgroundRectangles.push_back(std::make_shared<TransparentFilledRectangle>(r.resize(1), rectangleColor, borderColor));
	imageHero = std::make_shared<CAnimImage>(AnimationPath::builtin("PortraitsLarge"), (*LIBRARY->heroh)[heroIdx]->imageIndex, 0, r.x, r.y);

	// hero name
	r = Rect(64 + borderOffset, borderOffset + yOffset, 220, 64);
	backgroundRectangles.push_back(std::make_shared<TransparentFilledRectangle>(r.resize(1), rectangleColor, borderColor));
	labelHeroName = std::make_shared<CLabel>(r.x + 110, r.y + 20, FONT_MEDIUM, ETextAlignment::CENTER, Colors::YELLOW, (*LIBRARY->heroh)[heroIdx]->getNameTranslated());
	labelHeroClass = std::make_shared<CLabel>(r.x + 110, r.y + 45, FONT_MEDIUM, ETextAlignment::CENTER, Colors::WHITE, (*LIBRARY->heroh)[heroIdx]->heroClass->getNameTranslated());

	// vertical line
	backgroundLines.push_back(std::make_shared<SimpleLine>(Point(295, borderOffset + yOffset - 1), Point(295, borderOffset + yOffset - 2 + 439), borderColor));

	// skills header
	r = Rect(borderOffset, 2 * borderOffset + yOffset + 64, 284, 20);
	backgroundRectangles.push_back(std::make_shared<TransparentFilledRectangle>(r.resize(1), rectangleColor, borderColor));
	for(int i = 0; i < 4; i++)
		labelSkillHeader.push_back(std::make_shared<CLabel>((r.w / 4) * i + 42, r.y + 10, FONT_SMALL, ETextAlignment::CENTER, Colors::WHITE, GAME->translator().translate("core.jktext", 1 + i)));

	// skill
	const int tmp[] = {0, 1, 2, 5};
	for(int i = 0; i < 4; i++)
	{
		r = Rect((284 / 4) * i + 21, 3 * borderOffset + yOffset + 85, 42, 42);
		backgroundRectangles.push_back(std::make_shared<TransparentFilledRectangle>(r.resize(1), rectangleColor, borderColor));
		imageSkill.push_back(std::make_shared<CAnimImage>(AnimationPath::builtin("PSKIL42"), tmp[i], 0, r.x, r.y));
	}

	// skills footer
	r = Rect(borderOffset, 4 * borderOffset + yOffset + 128, 284, 20);
	backgroundRectangles.push_back(std::make_shared<TransparentFilledRectangle>(r.resize(1), rectangleColor, borderColor));
	for(int i = 0; i < 4; i++)
	{
		r = Rect((284 / 4) * i + 42, r.y, r.w, r.h);
		labelSkillFooter.push_back(std::make_shared<CLabel>(r.x, r.y + 10, FONT_SMALL, ETextAlignment::CENTER, Colors::WHITE, std::to_string(starting.values.primary[i])));
	}

	// hero biography
	r = Rect(borderOffset, 5 * borderOffset + yOffset + 148, 284, 130);
	backgroundRectangles.push_back(std::make_shared<TransparentFilledRectangle>(r.resize(1), rectangleColor, borderColor));
	labelHeroBiography = std::make_shared<CTextBox>(starting.biography.translated, r.resize(-borderOffset), CSlider::EStyle::BROWN, FONT_SMALL, ETextAlignment::TOPLEFT, Colors::WHITE);
	if(labelHeroBiography->slider && !ENGINE->input().inputModeUsesGestures())
		labelHeroBiography->slider->clearScrollBounds();

	// speciality name
	r = Rect(2 * borderOffset + 44, 6 * borderOffset + yOffset + 278, 235, 44);
	backgroundRectangles.push_back(std::make_shared<TransparentFilledRectangle>(r.resize(1), rectangleColor, borderColor));
	labelHeroSpeciality = std::make_shared<CLabel>(r.x + borderOffset, r.y + borderOffset, FONT_SMALL, ETextAlignment::TOPLEFT, Colors::YELLOW, LIBRARY->generaltexth->allTexts[78]);
	labelSpecialityName = std::make_shared<CLabel>(r.x + borderOffset, r.y + borderOffset + 20, FONT_SMALL, ETextAlignment::TOPLEFT, Colors::WHITE, starting.specialty.name);

	// speciality image
	r = Rect(borderOffset, 6 * borderOffset + yOffset + 278, 44, 44);
	backgroundRectangles.push_back(std::make_shared<TransparentFilledRectangle>(r.resize(1), rectangleColor, borderColor));
	imageSpeciality = std::make_shared<CAnimImage>(starting.specialty.animation(), starting.specialty.frame(), r);

	// speciality description
	r = Rect(borderOffset, 7 * borderOffset + yOffset + 322, 284, 85);
	backgroundRectangles.push_back(std::make_shared<TransparentFilledRectangle>(r.resize(1), rectangleColor, borderColor));
	labelSpecialityDescription = std::make_shared<CTextBox>(starting.specialty.description, r.resize(-borderOffset), CSlider::EStyle::BROWN, FONT_SMALL, ETextAlignment::TOPLEFT, Colors::WHITE);
	if(labelSpecialityDescription->slider && !ENGINE->input().inputModeUsesGestures())
		labelSpecialityDescription->slider->clearScrollBounds();

	// army title
	r = Rect(302, borderOffset + yOffset, 292, 30);
	backgroundRectangles.push_back(std::make_shared<TransparentFilledRectangle>(r.resize(1), rectangleColor, borderColor));
	labelArmyTitle = std::make_shared<CLabel>(r.x + borderOffset, r.y + borderOffset + 2, FONT_SMALL, ETextAlignment::TOPLEFT, Colors::YELLOW, LIBRARY->generaltexth->translate("vcmi.heroOverview.startingArmy"));

	// army numbers
	r = Rect(302, 3 * borderOffset + yOffset + 62, 292, 32);
	backgroundRectangles.push_back(std::make_shared<TransparentFilledRectangle>(r.resize(1), rectangleColor, borderColor));

	const auto & stacksCountChances = starting.stackChances;

	// army
	int space = (260 - 7 * 32) / 6;
	for(int i = 0; i < 7; i++)
	{
		r = Rect(318 + i * (32 + space), 2 * borderOffset + yOffset + 30, 32, 32);
		backgroundRectangles.push_back(std::make_shared<TransparentFilledRectangle>(r.resize(1), rectangleColor, borderColor));
	}
	int i = 0;
	int iStack = 0;
	for(auto & army : starting.values.army)
	{
		if(army.creature.hasValue() && army.creature.toCreature()->warMachine == ArtifactID::NONE)
		{
			imageArmy.push_back(std::make_shared<CAnimImage>(AnimationPath::builtin("CPRSMALL"), (*LIBRARY->creh)[army.creature]->getIconIndex(), 0, 302 + i * (32 + space) + 16, 2 * borderOffset + yOffset + 30));
			labelArmyCount.push_back(std::make_shared<CLabel>(302 + i * (32 + space) + 32, 3 * borderOffset + yOffset + 72, FONT_SMALL, ETextAlignment::CENTER, Colors::WHITE, (army.minAmount == army.maxAmount) ? std::to_string(army.minAmount) : std::to_string(army.minAmount) + "-" + std::to_string(army.maxAmount)));
			if(starting.showsStackChances() && iStack<stacksCountChances.size())
				labelArmyCount.push_back(std::make_shared<CLabel>(302 + i * (32 + space) + 32, 3 * borderOffset + yOffset + 86, FONT_SMALL, ETextAlignment::CENTER, grayedColor, std::to_string(stacksCountChances[iStack]) + "%"));
			i++;
		}
		iStack++;
	}

	genStartingWarMachines();

	// secskill title
	r = Rect(302, 6 * borderOffset + yOffset + 156, (292 / 2) - 2 * borderOffset, 30);
	backgroundRectangles.push_back(std::make_shared<TransparentFilledRectangle>(r.resize(1), rectangleColor, borderColor));
	labelSecSkillTitle = std::make_shared<CLabel>(r.x + borderOffset, r.y + borderOffset + 2, FONT_SMALL, ETextAlignment::TOPLEFT, Colors::YELLOW, LIBRARY->generaltexth->translate("vcmi.heroOverview.secondarySkills"));

	// vertical line
	backgroundLines.push_back(std::make_shared<SimpleLine>(Point(302 + (292 / 2), 6 * borderOffset + yOffset + 156 - 1), Point(302 + (292 / 2), 6 * borderOffset + yOffset + 156 - 2 + 254), borderColor));

	// spell title
	r = Rect(302 + (292 / 2) + 2 * borderOffset, 6 * borderOffset + yOffset + 156, (292 / 2) - 2 * borderOffset, 30);
	backgroundRectangles.push_back(std::make_shared<TransparentFilledRectangle>(r.resize(1), rectangleColor, borderColor));
	labelSpellTitle = std::make_shared<CLabel>(r.x + borderOffset, r.y + borderOffset + 2, FONT_SMALL, ETextAlignment::TOPLEFT, Colors::YELLOW, LIBRARY->generaltexth->translate("vcmi.heroOverview.spells"));

	// secskill
	for(int i = 0; i < 6; i++)
	{
		r = Rect(302, 7 * borderOffset + yOffset + 186 + i * (32 + borderOffset), 32, 32);
		backgroundRectangles.push_back(std::make_shared<TransparentFilledRectangle>(r.resize(1), rectangleColor, borderColor));
		r = Rect(r.x + 32 + borderOffset, r.y, (292 / 2) - 32 - 3 * borderOffset, r.h);
		backgroundRectangles.push_back(std::make_shared<TransparentFilledRectangle>(r.resize(1), rectangleColor, borderColor));
	}
	i = 0;
	for(auto & skill : starting.values.skills)
	{
		secSkills.push_back(std::make_shared<CSecSkillPlace>(Point(302, 7 * borderOffset + yOffset + 186 + i * (32 + borderOffset)),
															 CSecSkillPlace::ImageSize::SMALL, skill.first, skill.second));
		secSkills.back()->text = startingSkillDescription(starting, skill.first, skill.second);
		labelSecSkillsNames.push_back(std::make_shared<CLabel>(334 + 2 * borderOffset, 8 * borderOffset + yOffset + 186 + i * (32 + borderOffset) - 5, FONT_SMALL, ETextAlignment::TOPLEFT, Colors::WHITE,
			GAME->translator().translate("core.skilllev", skill.second - 1)
			+ (startingSkillPerkNames(starting, skill.first).empty() ? "" : " / " + startingSkillPerkNames(starting, skill.first)), 90));
		labelSecSkillsNames.push_back(std::make_shared<CLabel>(334 + 2 * borderOffset, 8 * borderOffset + yOffset + 186 + i * (32 + borderOffset) + 10, FONT_SMALL, ETextAlignment::TOPLEFT, Colors::WHITE,
			startingSkillName(starting, skill.first), 90));
		const auto perkNames = startingSkillPerkNames(starting, skill.first);
		const auto help = startingSkillDescription(starting, skill.first, skill.second)
			+ (perkNames.empty() ? "" : "\n" + perkNames);
		startingSkillHelp.push_back(std::make_shared<LRClickableAreaWText>(
			Rect(302, 7 * borderOffset + yOffset + 186 + i * (32 + borderOffset), 140, 32), help, help));
		i++;
	}

	// spell
	for(int i = 0; i < 6; i++)
	{
		r = Rect(302 + (292 / 2) + 2 * borderOffset, 7 * borderOffset + yOffset + 186 + i * (32 + borderOffset), 32, 32);
		backgroundRectangles.push_back(std::make_shared<TransparentFilledRectangle>(r.resize(1), rectangleColor, borderColor));
		r = Rect(r.x + 32 + borderOffset, r.y, (292 / 2) - 32 - 3 * borderOffset, r.h);
		backgroundRectangles.push_back(std::make_shared<TransparentFilledRectangle>(r.resize(1), rectangleColor, borderColor));
	}
	// Book presence is independent of whether any spells were inscribed.
	if(starting.values.spellBook)
		imageSpells.push_back(std::make_shared<CAnimImage>(AnimationPath::builtin("ARTIFACT"), 0, Rect(302 + (292 / 2) + 2 * borderOffset, 7 * borderOffset + yOffset + 186, 32, 32), 0));
	// Preserve the existing reserved book row and all spell-row positions.
	i = 1;
	for(auto & spell : starting.values.spells)
	{

		imageSpells.push_back(std::make_shared<CAnimImage>(AnimationPath::builtin("SPELLBON"), (*LIBRARY->spellh)[spell]->getIconIndex(), Rect(302 + (292 / 2) + 2 * borderOffset, 7 * borderOffset + yOffset + 186 + i * (32 + borderOffset), 32, 32), 0));
		Rect labelPos(302 + (292 / 2) + 2 * borderOffset + 32 + borderOffset + 5, 7 * borderOffset + yOffset + 186 + i * (32 + borderOffset), (292 / 2) - 32 - 3 * borderOffset - 10, 32);
		labelSpellsNames.push_back(std::make_shared<CMultiLineLabel>(labelPos, FONT_SMALL, ETextAlignment::CENTERLEFT, Colors::WHITE, (*LIBRARY->spellh)[spell]->getNameTranslated()));
		i++;
	}
}

void CHeroOverview::genStartingWarMachines()
{
	// war machine title
	Rect r = Rect(302, 4 * borderOffset + yOffset + 94, 292, 30);
	backgroundRectangles.push_back(std::make_shared<TransparentFilledRectangle>(r.resize(1), rectangleColor, borderColor));
	labelWarMachineTitle = std::make_shared<CLabel>(r.x + borderOffset, r.y + borderOffset + 2, FONT_SMALL, ETextAlignment::TOPLEFT, Colors::YELLOW, LIBRARY->generaltexth->translate("vcmi.heroOverview.warMachine"));

	// war machine
	const int space = (260 - 4 * 32) / 3;
	for(int i = 0; i < 4; i++)
	{
		r = Rect(318 + i * (32 + space), 5 * borderOffset + yOffset + 124, 32, 32);
		backgroundRectangles.push_back(std::make_shared<TransparentFilledRectangle>(r.resize(1), rectangleColor, borderColor));
	}
	int i = 0;
	int iStack = 0;
	const auto & stacksCountChances = starting.stackChances;
	for(auto & army : starting.values.army)
	{
		if(i == 0)
		{
			imageWarMachine.push_back(std::make_shared<CAnimImage>(AnimationPath::builtin("CPRSMALL"), (*LIBRARY->creh)[army.creature.CATAPULT]->getIconIndex(), 0, 302 + i * (32 + space) + 16, 5 * borderOffset + yOffset + 124));
			if(starting.showsStackChances())
				labelArmyCount.push_back(std::make_shared<CLabel>(302 + i * (32 + space) + 51, 5 * borderOffset + yOffset + 144, FONT_SMALL, ETextAlignment::TOPLEFT, grayedColor, "100%"));
			i++;
		}
		if(army.creature.hasValue() && army.creature.toCreature()->warMachine != ArtifactID::NONE)
		{
			const auto presentation = startingWarMachinePresentation(starting, *army.creature.toCreature());
			const Point position(302 + i * (32 + space) + 16, 5 * borderOffset + yOffset + 124);
			imageWarMachine.push_back(std::make_shared<CAnimImage>(presentation.animation, presentation.frame, 0, position.x, position.y));
			if(presentation.artifact)
				startingEquipmentHelp.push_back(std::make_shared<LRClickableAreaWText>(Rect(position, Point(32, 32)),
					presentation.name, artifactPopupText::describe(*presentation.artifact)));
			if(starting.showsStackChances() && iStack<stacksCountChances.size())
				labelArmyCount.push_back(std::make_shared<CLabel>(302 + i * (32 + space) + 51, 5 * borderOffset + yOffset + 144, FONT_SMALL, ETextAlignment::TOPLEFT, grayedColor, std::to_string(stacksCountChances[iStack]) + "%"));
			i++;
		}
		iStack++;
	}
}
