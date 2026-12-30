/*
 * CHeroWindow.cpp, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#include "StdInc.h"
#include "CHeroWindow.h"
#include "ChampionClassPresentation.h"
#include "HeroClassOddsWindow.h"
#include "HeroExperienceBar.h"
#include "HeroPerkSlotPresentation.h"
#include "HeroWindowLabelText.h"
#include "HeroStatRowLayout.h"
#include "NewHorizonsPerkBrowser.h"
#include "OpeningStanceControl.h"
#include "NewHorizonsPerkHelp.h"
#include "HeroTemporaryEffectsWindow.h"
#include "wiki/WikiWindow.h"
#include "../CPlayerInterface.h"
#include "../GameEngine.h"
#include "../GameInstance.h"
#include "../gui/TextAlignment.h"
#include "../gui/Shortcut.h"
#include "../gui/WindowHandler.h"
#include "../widgets/GraphicalPrimitiveCanvas.h"
#include "../widgets/HeroChoiceMarker.h"
#include "../widgets/Images.h"
#include "../widgets/MiscWidgets.h"
#include "../widgets/CComponent.h"
#include "../widgets/CComponentHolder.h"
#include "../widgets/CGarrisonInt.h"
#include "../widgets/TextControls.h"
#include "../widgets/Buttons.h"
#include "../widgets/Slider.h"
#include "../../lib/CConfigHandler.h"
#include "../../lib/GameLibrary.h"
#include "../../lib/callback/CCallback.h"
#include "../../lib/entities/hero/CHeroHandler.h"
#include "../../lib/entities/hero/ChampionClasses.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/texts/CGeneralTextHandler.h"
#include "../../lib/texts/MetaString.h"

namespace
{
/// The centre and the width of the line with the level and the class, right of the portrait.
constexpr Point CLASS_LINE(152, 57);
constexpr int CLASS_LINE_WIDTH = 140;
}

void CHeroWindow::configureNewHorizonsLayout()
{
	const auto move = [this](const auto & widget, Point point)
	{
		widget->moveTo(pos.topLeft() + point);
	};
	banner->disable();
	move(name, Point(139, 32));
	name->setMaxWidth(heroWindowLabelText::HERO_NAME_WIDTH);
	move(title, CLASS_LINE);
	title->setMaxWidth(CLASS_LINE_WIDTH);
	move(portraitImage, Point(16, 18));
	move(portraitArea, Point(16, 18));
	move(portraitWikiArea, Point(16, 18));
	move(quitButton, Point(740, 570));
	move(backpackButton, Point(444, 480));
	move(questlogButton, Point(502, 480));
	move(dismissButton, Point(618, 480));
	if(outfitButton)
		move(outfitButton, Point(676, 480));
	statusbar = CGStatusBar::create(std::make_shared<CPicture>(background->getSurface(), Rect(0, 608, 800, 16), 0, 608));

	for(size_t i = 0; i < primSkillAreas.size(); ++i)
	{
		const int x = heroHeaderRow::primaryLeft(i);
		const int center = heroHeaderRow::primaryCenter(i);
		move(primSkillAreas[i], Point(x, heroHeaderRow::TOP));
		primSkillAreas[i]->pos.w = heroHeaderRow::PRIMARY_WIDTH;
		primSkillAreas[i]->pos.h = heroHeaderRow::HEIGHT;
		move(primSkillValues[i], Point(center - 1, 80));
		move(primSkillImages[i == 3 ? 5 : i], Point(center - 21, 30));
		move(labels[i], Point(center, 21));
		labels[i]->setMaxWidth(heroHeaderRow::PRIMARY_WIDTH - 2);
		labels[i]->setText(labels[i]->getText());
	}
	primSkillImages[3]->disable();
	move(primSkillImages[4], Point(156, 90));
	move(specImage, Point(14, 88));
	move(specArea, Point(12, 88));
	specArea->pos.w = 136;
	specArea->pos.h = 44;
	move(expArea, Point(154, 88));
	expArea->pos.w = 278;
	expArea->pos.h = 44;

	// Three compact native glyphs share the leather band ending at 728.
	// The blue hero-list strip starts at 734 and is never a status cell.
	morale->small = true;
	luck->small = true;
	morale->centeredReadout = true;
	luck->centeredReadout = true;
	move(morale, Point(heroHeaderRow::cellCenter(heroHeaderRow::MORALE) - 15, 30));
	morale->pos.w = 30;
	morale->pos.h = 58;
	move(luck, Point(heroHeaderRow::cellCenter(heroHeaderRow::LUCK) - 15, 30));
	luck->pos.w = 30;
	luck->pos.h = 58;

	// Specialty
	labels[4]->alignment = ETextAlignment::TOPCENTER;
	move(labels[4], Point(103, 92));
	labels[4]->pos.w = 0;
	labels[4]->pos.h = 0;
	labels[4]->setMaxWidth(88);
	labels[4]->setText(LIBRARY->generaltexth->translate("core.jktext.5"));
	specName = std::make_shared<CLabel>(103, 110, FONT_SMALL, ETextAlignment::TOPCENTER, Colors::WHITE, "", 88);
	move(specName, Point(103, 110));

	// Experience
	labels[5]->alignment = ETextAlignment::TOPLEFT;
	move(labels[5], Point(204, 92));
	labels[5]->pos.w = 100;
	labels[5]->pos.h = 0;
	labels[5]->setMaxWidth(100);
	labels[5]->setText(LIBRARY->generaltexth->translate("core.jktext.6"));
	expValue = std::make_shared<CLabel>(424, 92, FONT_SMALL, ETextAlignment::TOPRIGHT, Colors::WHITE, "", 120);
	move(expValue, Point(424, 92));
	xpProgressBar = std::make_shared<HeroExperienceBar>(Point(204, 114), Point(220, 12));
	move(xpProgressBar, Point(204, 114));

	// One row: Leadership, Mana, Regen, Movement, Vision
	configureStatRow();

	// Morale, Luck, Siege and Supply
	const auto capabilityCell = [&](heroHeaderRow::Cell cell, const std::string & icon, const std::string & label,
		std::shared_ptr<LRClickableAreaWText> & area, std::shared_ptr<CLabel> & value)
	{
		const int left = heroHeaderRow::cellLeft(cell);
		const int center = heroHeaderRow::cellCenter(cell);
		area = std::make_shared<LRClickableAreaWText>(Rect(left, heroHeaderRow::TOP, heroHeaderRow::CELL_WIDTH, heroHeaderRow::HEIGHT),
			label + " rating available to this hero");
		move(area, Point(left, heroHeaderRow::TOP));
		auto image = std::make_shared<CAnimImage>(AnimationPath::builtin(icon), 0, Rect(center - 15, 36, 30, 30));
		move(image, Point(center - 15, 36));
		capabilityIcons.push_back(image);
		auto heading = std::make_shared<CLabel>(center, 21, FONT_SMALL, ETextAlignment::CENTER, Colors::YELLOW, label, 50);
		move(heading, Point(center, 21));
		labels.push_back(heading);
		value = std::make_shared<CLabel>(center, 80, FONT_SMALL, ETextAlignment::CENTER, Colors::WHITE, "", 44);
		move(value, Point(center, 80));
	};
	capabilityCell(heroHeaderRow::SIEGE, "NH_capability_siege_32", "Siege", legacySiegeArea, legacySiegeValue);
	capabilityCell(heroHeaderRow::SUPPLY, "NH_capability_supply_32", "Supply", supplyArea, supplyValue);
	for(const auto & [cell, text] : {std::pair(heroHeaderRow::MORALE, "Morale"), std::pair(heroHeaderRow::LUCK, "Luck")})
	{
		const int center = heroHeaderRow::cellCenter(cell);
		auto heading = std::make_shared<CLabel>(center, 21, FONT_SMALL, ETextAlignment::CENTER, Colors::YELLOW, text, 50);
		move(heading, Point(center, 21));
		labels.push_back(heading);
	}

	const auto skillsHeading = std::make_shared<CLabel>(16, heroStatRow::SKILLS_TOP + 1, FONT_SMALL, ETextAlignment::TOPLEFT,
		Colors::YELLOW, "Skills / learned perks", 376);
	move(skillsHeading, Point(16, heroStatRow::SKILLS_TOP + 1));
	labels.push_back(skillsHeading);
	for(size_t i = 0; i < secSkills.size(); ++i)
	{
		const int y = heroStatRow::SKILLS_TOP + 18 + static_cast<int>(i) * 38;
		move(secSkills[i], Point(14, y + 2));
		move(secSkillValues[i], Point(52, y + 2));
		secSkillNames[i] = heroWindowLabelText::makeSkillName(*this, Point(52, y + 18), 82, true);
		move(secSkillNames[i], Point(52, y + 18));
		secSkillValues[i]->setMaxWidth(82);
		for(int ability = 0; ability < 3; ++ability)
		{
			const int x = 138 + ability * 98;
			auto area = std::make_shared<LRClickableAreaWText>(Rect(x, y, 98, 36), "");
			move(area, Point(x, y));
			area->disable();
			provisionalAbilityAreas.push_back(area);
			auto lentFrame = std::make_shared<TransparentFilledRectangle>(Rect(x, y, 98, 36), lentPerkLook::FILL, lentPerkLook::FRAME);
			move(lentFrame, Point(x, y));
			lentFrame->disable();
			lentPerkFrames[i].push_back(lentFrame);
			auto icon = std::make_shared<CAnimImage>(AnimationPath::builtin("NH_perk_neutral"), 0, Rect(x + 4, y + 4, 28, 28));
			icon->setScale(Point(28, 28));
			move(icon, Point(x + 4, y + 4));
			icon->disable();
			provisionalAbilityIcons[i].push_back(icon);
			const std::array cellLabels = {
				std::make_shared<CLabel>(x + 36, y + 11, FONT_TINY, ETextAlignment::TOPLEFT, Colors::WHITE, "", 62),
				std::make_shared<CLabel>(x + 36, y + 2, FONT_TINY, ETextAlignment::TOPLEFT, Colors::WHITE, "", 62),
				std::make_shared<CLabel>(x + 36, y + 20, FONT_TINY, ETextAlignment::TOPLEFT, Colors::WHITE, "", 62)
			};
			for(size_t c = 0; c < cellLabels.size(); ++c)
			{
				const Point offsets[3] = { Point(x + 36, y + 11), Point(x + 36, y + 2), Point(x + 36, y + 20) };
				move(cellLabels[c], offsets[c]);
				labels.push_back(cellLabels[c]);
				provisionalAbilityLabels[i].push_back(cellLabels[c]);
			}
		}
	}
}

bool CHeroWindow::refreshClassLine(const std::string & fullTitle)
{
	championIcon.reset();
	championLevel.reset();
	const auto * champion = curHero->getChampionClass();
	if(!newHorizonsLayout || !champion)
	{
		if(newHorizonsLayout)
			title->moveTo(pos.topLeft() + CLASS_LINE);
		const bool elided = heroWindowLabelText::setTitle(*title, fullTitle, newHorizonsLayout);
		className->setHero(*curHero, *title);
		return elided;
	}

	// The picture, and to its right the level above the class; together centred in the name panel.
	OBJECT_CONSTRUCTION;
	constexpr int ICON = static_cast<int>(championClassPresentation::IconSize::SMALL);
	constexpr int TEXT_OFFSET = ICON + 7;
	constexpr int LINE_DISTANCE = 17;
	const bool elided = heroWindowLabelText::setFittingText(*title, championClassPresentation::name(*champion),
		CLASS_LINE_WIDTH - TEXT_OFFSET, {FONT_MEDIUM, FONT_SMALL});
	MetaString levelText;
	levelText.appendTextID("new-horizons.championClass.battle.level");
	levelText.replaceTokenNumber("%LEVEL%", curHero->level);
	const std::string level = levelText.toString(&GAME->translator());

	const int classWidth = static_cast<int>(ENGINE->renderHandler().loadFont(title->font)->getStringWidth(title->getText()));
	const int levelWidth = static_cast<int>(ENGINE->renderHandler().loadFont(FONT_MEDIUM)->getStringWidth(level));
	const int left = CLASS_LINE.x - (TEXT_OFFSET + std::max(classWidth, levelWidth)) / 2;
	const Point levelCentre(left + TEXT_OFFSET + levelWidth / 2, CLASS_LINE.y - 2);
	championIcon = championClassPresentation::icon(*champion, Point(left, CLASS_LINE.y - 10), championClassPresentation::IconSize::SMALL);
	championLevel = std::make_shared<CLabel>(levelCentre.x, levelCentre.y, FONT_MEDIUM, ETextAlignment::CENTER, Colors::WHITE, level);
	title->moveTo(pos.topLeft() + Point(left + TEXT_OFFSET + classWidth / 2, levelCentre.y + LINE_DISTANCE));
	className->setHero(*curHero, *title);
	className->pos = className->pos.include(championIcon->pos);
	return elided;
}

void CHeroWindow::restoreLegacyLayout()
{
	OBJECT_CONSTRUCTION;
	newHorizonsLayout = false;
	if(temporaryEffectsButton)
		temporaryEffectsButton->disable();
	setBackgroundPresentation(ImagePath::builtin(ENGINE->isRoeData() ? "HeroScr3" : "HeroScr4"), PLAYER_COLORED);
	const auto move = [this](const auto & widget, Point point)
	{
		widget->moveTo(pos.topLeft() + point);
	};
	// Reuse the artifact and garrison owners. In particular, do not destroy an
	// artifact holder to resize: its destructor can return a picked artifact.
	if(arts)
		move(arts, Point(-65, -8));
	if(garr)
	{
		move(garr, Point(15, 485));
		for(const auto & split : garr->splitButtons)
			move(split, Point(539, 519));
	}
	banner->enable();
	move(banner, Point(606, 8));
	move(name, Point(190, 38));
	name->setMaxWidth(0);
	move(title, Point(190, 61));
	title->setMaxWidth(180);
	move(portraitImage, Point(19, 19));
	move(portraitArea, Point(18, 18));
	move(portraitWikiArea, Point(18, 18));
	move(quitButton, Point(609, 516));
	move(backpackButton, Point(424, 429));
	move(questlogButton, Point(314, 429));
	move(dismissButton, Point(534, 429));
	if(outfitButton)
		move(outfitButton, Point(479, 429));
	if(!settings["general"]["enableUiEnhancements"].Bool())
	{
		backpackButton->disable();
		if(outfitButton)
			outfitButton->disable();
		move(dismissButton, Point(454, 429));
		dismissLabel = std::make_shared<CTextBox>(LIBRARY->generaltexth->translate("core.jktext.8"), Rect(370, 430, 65, 35), 0, FONT_SMALL, ETextAlignment::TOPLEFT, Colors::WHITE);
		questlogLabel = std::make_shared<CTextBox>(LIBRARY->generaltexth->translate("core.jktext.9"), Rect(510, 430, 65, 35), 0, FONT_SMALL, ETextAlignment::TOPLEFT, Colors::WHITE);
	}
	if(curHero->getCommander() && !commanderButton)
	{
		commanderButton = std::make_shared<CButton>(Point(317, 18), AnimationPath::builtin("heroCommander"), CButton::tooltipLocalized("vcmi.heroWindow.openCommander"), [this](){ commanderWindow(); }, EShortcut::HERO_COMMANDER);
		commanderButton->setOverlay(std::make_shared<CPicture>(ImagePath::builtin("heroWindow/commanderButtonIcon")));
	}
	// Both entries are created as CToggleButton above; CToggleBase exposes state,
	// not widget positioning. Recover the concrete button before moving it.
	move(std::static_pointer_cast<CToggleButton>(formations->buttons.at(0)), Point(481, 483));
	move(std::static_pointer_cast<CToggleButton>(formations->buttons.at(1)), Point(481, 519));
	openingStance->showAsOneRow();
	move(openingStance, Point(317, 18));
	for(size_t i = 0; i < heroList.size(); ++i)
		move(heroList[i], Point(612, 87 + static_cast<int>(i) * 54));
	statusbar = CGStatusBar::create(std::make_shared<CPicture>(background->getSurface(), Rect(7, 559, 660, 19), 7, 559));
	// Constructor-time activation only dispatches the base implementation.
	// Register the completed replacement, but never steal an overlying modal's bar.
	if(isActive())
		statusbar->activate();
	for(size_t i = 0; i < primSkillAreas.size(); ++i)
	{
		const int x = 30 + static_cast<int>(i) * 70;
		move(primSkillAreas[i], Point(x, 109));
		primSkillAreas[i]->pos.w = 42;
		primSkillAreas[i]->pos.h = 64;
		move(primSkillValues[i], Point(x + 23, 166));
		move(primSkillImages[i == 3 ? 5 : i], Point(x + 2, 111));
		move(labels[i], Point(x + 23, 99));
	}
	move(primSkillImages[3], Point(162, 230));
	move(primSkillImages[4], Point(20, 230));
	move(specImage, Point(18, 180));
	move(specArea, Point(18, 180));
	move(expArea, Point(18, 228));
	move(spellPointsArea, Point(162, 228));
	morale->small = false;
	luck->small = false;
	morale->centeredReadout = false;
	luck->centeredReadout = false;
	morale->pos.w = luck->pos.w = 53;
	morale->pos.h = luck->pos.h = 45;
	move(morale, Point(175, 179));
	move(luck, Point(233, 179));
	move(labels[4], Point(69, 183));
	move(labels[5], Point(69, 232));
	move(labels[6], Point(213, 232));
	specName = std::make_shared<CLabel>(69, 205, FONT_SMALL, ETextAlignment::TOPLEFT, Colors::WHITE, "", 104);
	move(specName, Point(69, 205));
	expValue = std::make_shared<CLabel>(68, 252);
	move(expValue, Point(68, 252));
	manaValue = std::make_shared<CLabel>(211, 252);
	move(manaValue, Point(211, 252));
	for(size_t i = 0; i < 7; ++i)
	{
		labels[i]->alignment = i < 4 ? ETextAlignment::CENTER : ETextAlignment::TOPLEFT;
		labels[i]->setMaxWidth(0);
		labels[i]->setText(LIBRARY->generaltexth->translate("core.jktext." + std::to_string(i + 1)));
	}
	for(size_t i = 7; i < labels.size(); ++i)
		labels[i]->disable();
	for(const auto & area : provisionalAbilityAreas)
		area->disable();
	for(const auto & icons : provisionalAbilityIcons)
		for(const auto & icon : icons)
			icon->disable();
	for(const auto & frames : lentPerkFrames)
		for(const auto & frame : frames)
			frame->disable();
	for(const auto & icon : capabilityIcons)
		icon->disable();
	if(movementArea)
		movementArea->disable();
	if(commandArea)
		commandArea->disable();
	if(commandValue)
		commandValue->disable();
	if(leadershipLabel)
		leadershipLabel->disable();
	if(leadershipImage)
		leadershipImage->disable();
	if(manaOrbImage)
		manaOrbImage->disable();
	if(manaRegenImage)
		manaRegenImage->disable();
	if(manaRegenLabel)
		manaRegenLabel->disable();
	if(manaRegenValue)
		manaRegenValue->disable();
	if(manaRegenArea)
		manaRegenArea->disable();
	if(visionImage)
		visionImage->disable();
	if(visionLabel)
		visionLabel->disable();
	if(visionValue)
		visionValue->disable();
	if(visionArea)
		visionArea->disable();
	hideMovementReadout();
	if(xpProgressBar)
		xpProgressBar->disable();
	if(legacySiegeArea)
		legacySiegeArea->disable();
	if(legacySiegeValue)
		legacySiegeValue->disable();
	primSkillImages[3]->enable();
	move(learnedPerksSummary, Point(342, 404));
	learnedPerksSummary->enable();
	move(legacyLeadershipLabel, Point(438, 408));
	move(legacySiegeLabel, Point(534, 408));
	move(legacyLeadershipImage, Point(410, 404));
	move(legacySiegeImage, Point(506, 404));
	move(legacyBoneCollectorImage, Point(314, 404));
	if(curHero->secSkills.size() > 8)
	{
		const int lines = (curHero->secSkills.size() + 1) / 2;
		secSkillSlider = std::make_shared<CSlider>(Point(284, 276), 189, [this](int){ updateArtifacts(); }, 4, lines, 0, Orientation::VERTICAL, CSlider::BROWN);
		secSkillSlider->setPanningStep(48);
		secSkillSlider->setScrollBounds(Rect(-266, 0, secSkillSlider->pos.x - pos.x + secSkillSlider->pos.w, secSkillSlider->pos.h));
	}
	for(size_t i = 0; i < secSkills.size(); ++i)
	{
		const bool right = i % 2 != 0;
		const int y = 276 + 48 * (i / 2);
		move(secSkills[i], Point(right ? 162 : 18, y));
		move(secSkillValues[i], Point(right ? 212 : 68, y + 4));
		secSkillNames[i] = heroWindowLabelText::makeSkillName(*this,
			Point(right ? 212 : 68, y + 24), right && secSkillSlider ? 71 : 87, false);
		secSkillValues[i]->setMaxWidth(right && secSkillSlider ? 71 : 87);
	}
}

void CHeroWindow::hideMovementReadout()
{
	if(movementDynamicImage)
		movementDynamicImage->disable();
	if(movementDynamicLabel)
		movementDynamicLabel->disable();
	if(movementValue)
		movementValue->disable();
	if(movementGrowthValue)
		movementGrowthValue->disable();
}

void CHeroWindow::createHeroControls(const CGHeroInstance * hero)
{
	statusbar = CGStatusBar::create(std::make_shared<CPicture>(background->getSurface(), Rect(7, 559, 660, 19), 7, 559));

	quitButton = std::make_shared<CButton>(Point(609, 516), AnimationPath::builtin("hsbtns.def"), CButton::tooltip(LIBRARY->generaltexth->translate("core.heroscrn.17")), [this](){ close(); }, EShortcut::GLOBAL_RETURN);

	if(settings["general"]["enableUiEnhancements"].Bool())
	{
		questlogButton = std::make_shared<CButton>(Point(314, 429), AnimationPath::builtin("hsbtns4.def"), CButton::tooltip(LIBRARY->generaltexth->translate("core.heroscrn.0")), [](){ GAME->interface()->showQuestLog(); }, EShortcut::ADVENTURE_QUEST_LOG);
		backpackButton = std::make_shared<CButton>(Point(424, 429), AnimationPath::builtin("heroBackpack"), CButton::tooltipLocalized("vcmi.heroWindow.openBackpack"), [this](){ createBackpackWindow(); }, EShortcut::HERO_BACKPACK);
		backpackButton->setOverlay(std::make_shared<CPicture>(ImagePath::builtin("heroWindow/backpackButtonIcon")));
		dismissButton = std::make_shared<CButton>(Point(534, 429), AnimationPath::builtin("hsbtns2.def"), CButton::tooltip(LIBRARY->generaltexth->translate("core.heroscrn.28")), [this](){ dismissCurrent(); }, EShortcut::HERO_DISMISS);
		outfitButton = std::make_shared<CButton>(Point(479, 429), AnimationPath::builtin("heroBackpack"),
			std::make_pair(std::string(), LIBRARY->generaltexth->translate("new-horizons.outfit.help")),
			[this](){ GAME->interface()->cb->switchHeroOutfit(curHero->id); }, EShortcut::HERO_SWITCH_OUTFIT);
	}
	else
	{
		dismissLabel = std::make_shared<CTextBox>(LIBRARY->generaltexth->translate("core.jktext.8"), Rect(370, 430, 65, 35), 0, FONT_SMALL, ETextAlignment::TOPLEFT, Colors::WHITE);
		questlogLabel = std::make_shared<CTextBox>(LIBRARY->generaltexth->translate("core.jktext.9"), Rect(510, 430, 65, 35), 0, FONT_SMALL, ETextAlignment::TOPLEFT, Colors::WHITE);
		dismissButton = std::make_shared<CButton>(Point(454, 429), AnimationPath::builtin("hsbtns2.def"), CButton::tooltip(LIBRARY->generaltexth->translate("core.heroscrn.28")), [this](){ dismissCurrent(); }, EShortcut::HERO_DISMISS);
		questlogButton = std::make_shared<CButton>(Point(314, 429), AnimationPath::builtin("hsbtns4.def"), CButton::tooltip(LIBRARY->generaltexth->translate("core.heroscrn.0")), [](){ GAME->interface()->showQuestLog(); }, EShortcut::ADVENTURE_QUEST_LOG);
	}
	questlogButton->block(!GAME->interface()->hasJournalEntries());
	if(newHorizonsLayout)
	{
		temporaryEffectsButton = std::make_shared<CButton>(Point(560, 480), AnimationPath::builtin("heroBackpack"),
			CButton::tooltip("Temporary effects", "Show this hero's active temporary bonuses, penalties and their expiry."),
			[this]() { ENGINE->windows().createAndPushWindow<HeroTemporaryEffectsWindow>(*curHero); });
		temporaryEffectsButton->setOverlay(std::make_shared<CPicture>(ImagePath::builtin("NH_hero_temporary_effects_icon")));
	}

	formations = std::make_shared<CToggleGroup>(0);
	formations->addToggle(0, std::make_shared<CToggleButton>(newHorizonsLayout ? Point(484, 544) : Point(481, 483), AnimationPath::builtin("hsbtns6.def"), std::make_pair(LIBRARY->generaltexth->translate("core.heroscrn.23"), LIBRARY->generaltexth->translate("core.heroscrn.29")), 0, EShortcut::HERO_TIGHT_FORMATION));
	formations->addToggle(1, std::make_shared<CToggleButton>(newHorizonsLayout ? Point(484, 576) : Point(481, 519), AnimationPath::builtin("hsbtns7.def"), std::make_pair(LIBRARY->generaltexth->translate("core.heroscrn.24"), LIBRARY->generaltexth->translate("core.heroscrn.30")), 0, EShortcut::HERO_LOOSE_FORMATION));
	// Without the New Horizons layout it stands in the place of the commander, whom these rules do not have.
	openingStance = std::make_shared<OpeningStanceControl>(newHorizonsLayout ? Point(664, 545) : Point(317, 18), newHorizonsLayout);
	if(newHorizonsLayout)
	{
		demonicReserveButton = std::make_shared<CButton>(Point(604, 544), AnimationPath::builtin("battleUnitAction"),
			CButton::tooltip("Demonic Reserve", "Select an Inferno army stack to store it, or clear the selection to withdraw reserve troops."),
			[this](){ demonicReserveClicked(); });
		demonicReserveButton->setOverlay(std::make_shared<CPicture>(ImagePath::builtin("NH_demonicGating_basic_small")));
	}

	if(hero->getCommander())
	{
		commanderButton = std::make_shared<CButton>(Point(317, 18), AnimationPath::builtin("heroCommander"), CButton::tooltipLocalized("vcmi.heroWindow.openCommander"), [&](){ commanderWindow(); }, EShortcut::HERO_COMMANDER);
		commanderButton->setOverlay(std::make_shared<CPicture>(ImagePath::builtin("heroWindow/commanderButtonIcon")));
	}

	//right list of heroes
	for(int i=0; i < std::min(GAME->interface()->cb->howManyHeroes(false), 8); i++)
		heroList.push_back(std::make_shared<CHeroSwitcher>(this, Point(newHorizonsLayout ? 739 : 612, (newHorizonsLayout ? 82 : 87) + i * 54), GAME->interface()->cb->getHeroBySerial(i, false)));

	//areas
	portraitArea = std::make_shared<LRClickableAreaWText>(Rect(18, 18, 58, 64));
	portraitImage = std::make_shared<CAnimImage>(AnimationPath::builtin("PortraitsLarge"), 0, 0, 19, 19);

	portraitWikiArea = std::make_shared<LRClickableArea>(Rect(18, 18, 58, 64), [this]()
	{
		ENGINE->windows().createAndPushWindow<WikiWindow>(
			WikiWindow::Style::BROWN,
			WikiEntryKey{WikiCategory::HERO, curHero->getHeroType()->getJsonKey()});
	});
	choiceMarker = std::make_shared<HeroChoiceMarker>(hero, Rect(19, 19, 58, 64), *portraitArea);
}

void CHeroWindow::createHeroSkillSlots(const CGHeroInstance * hero)
{
	if(hero->secSkills.size() > 8)
	{
		auto divisionRoundUp = [](int x, int y){ return (x + (y - 1)) / y; };
		int lines = divisionRoundUp(hero->secSkills.size(), 2);
		secSkillSlider = std::make_shared<CSlider>(Point(284, 276), 189, [this](int val){ CHeroWindow::updateArtifacts(); }, 4, lines, 0, Orientation::VERTICAL, CSlider::BROWN);
		secSkillSlider->setPanningStep(48);
		secSkillSlider->setScrollBounds(Rect(-266, 0, secSkillSlider->pos.x - pos.x + secSkillSlider->pos.w, secSkillSlider->pos.h));
	}

	for(int i = 0; i < (newHorizonsLayout ? 8u : std::min<size_t>(hero->secSkills.size(), 8u)); ++i)
	{
		bool isSmallBox = (secSkillSlider && i%2 == 1);
		Rect r(i%2 == 0  ?  18  :  162,  276 + 48 * (i/2), isSmallBox ? 120 : 136,  42);
		secSkills.emplace_back(std::make_shared<CSecSkillPlace>(r.topLeft(),
			newHorizonsLayout ? CSecSkillPlace::ImageSize::SMALL : CSecSkillPlace::ImageSize::MEDIUM));

		int x = (i % 2) ? 212 : 68;
		int y = 280 + 48 * (i/2);
		int width = isSmallBox ? 71 : 87;

		secSkillValues.push_back(std::make_shared<CLabel>(x, y, FONT_SMALL, ETextAlignment::TOPLEFT, Colors::WHITE, "", width));
		secSkillNames.push_back(std::make_shared<CLabel>(x, y+20, FONT_SMALL, ETextAlignment::TOPLEFT, Colors::WHITE, "", width));
		secSkills.back()->setClickPressedCallback([this, i](CComponentHolder & skillArea, const Point & cursorPosition)
		{
			if(!curHero)
				return;

			const size_t offset = secSkillSlider ? static_cast<size_t>(secSkillSlider->getValue()) * 2 : 0;
			if(openNewHorizonsPerkBrowser(*curHero, i + offset))
				return;

			// Preserve the standard learned-skill info dialog for legacy Skills
			// and for heroes without a saved New Horizons perk catalogue.
			if(!skillArea.text.empty())
				static_cast<LRClickableAreaWTextComp &>(skillArea).LRClickableAreaWTextComp::clickPressed(cursorPosition);
		});
	}
}
