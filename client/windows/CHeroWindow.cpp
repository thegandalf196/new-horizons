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
#include "HeroSpecialtyPresentation.h"
#include "HeroWindowLabelText.h"
#include "HeroClassLeanIndicator.h"
#include "HeroPerkSlotPresentation.h"
#include "HeroReadouts.h"
#include "NewHorizonsSylvanHybridPerkIcons.h"
#include "NewHorizonsPerkHelp.h"
#include "NewHorizonsPerkAvailability.h"
#include "HeroSkillOddsWindow.h"
#include "wiki/WikiWindow.h"

#include "CCreatureWindow.h"
#include "CHeroBackpackWindow.h"
#include "CKingdomInterface.h"
#include "CExchangeWindow.h"
#include "GUIClasses.h"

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
#include "../widgets/CGarrisonInt.h"
#include "../widgets/TextControls.h"
#include "../widgets/Buttons.h"
#include "../widgets/Slider.h"

#include "../../lib/CConfigHandler.h"
#include "../../lib/CSkillHandler.h"
#include "../../lib/GameLibrary.h"
#include "../../lib/callback/CCallback.h"
#include "../../lib/entities/artifact/ArtifactUtils.h"
#include "../../lib/entities/hero/CHeroHandler.h"
#include "../../lib/entities/hero/NewHorizonsPerkRules.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/networkPacks/ArtifactLocation.h"
#include "../../lib/pathfinder/NewHorizonsMovement.h"
#include "../../lib/pathfinder/TurnInfo.h"
#include "../../lib/texts/CGeneralTextHandler.h"
#include "../../lib/texts/MetaString.h"
#include "../../lib/LeadershipMode.h"
#include "../../lib/callback/IGameInfoCallback.h"

namespace
{
bool heroWindowShowsLeadership(const CGHeroInstance * hero)
{
	return heroReadouts::showsLeadership(hero);
}

bool useNewHorizonsHeroLayout(const CGHeroInstance * hero)
{
	// Centered body plus native 14px frame and 8px shadow on each side.
	// Never force a global resolution or hide skills/optional Commander mechanics.
	const auto viewport = ENGINE->screenDimensions();
	return hero && heroReadouts::hasNewHorizonsView(*hero) && !ENGINE->isRoeData()
		&& settings["general"]["enableUiEnhancements"].Bool()
		&& !hero->getCommander() && hero->secSkills.size() <= 8
		&& viewport.x >= 844 && viewport.y >= 668;
}

}

void CHeroSwitcher::clickPressed(const Point & cursorPosition)
{
	//TODO: do not recreate window
	if (false)
	{
		owner->updateArtifacts();
	}
	else
	{
		const CGHeroInstance * buf = hero;
		ENGINE->windows().popWindows(1);
		ENGINE->windows().createAndPushWindow<CHeroWindow>(buf);
	}
}

CHeroSwitcher::CHeroSwitcher(CHeroWindow * owner_, Point pos_, const CGHeroInstance * hero_)
	: CIntObject(LCLICK),
	owner(owner_),
	hero(hero_)
{
	OBJECT_CONSTRUCTION;
	pos += pos_;

	image = std::make_shared<CAnimImage>(AnimationPath::builtin("PortraitsSmall"), hero->getIconIndex());
	pos.w = image->pos.w;
	pos.h = image->pos.h;
}

CHeroWindow::CHeroWindow(const CGHeroInstance * hero)
	: CWindowObject(useNewHorizonsHeroLayout(hero) ? BORDERED : PLAYER_COLORED,
		ImagePath::builtin(!useNewHorizonsHeroLayout(hero) ? (ENGINE->isRoeData() ? "HeroScr3" : "HeroScr4")
			: heroWindowShowsLeadership(hero) ? "newHorizonsHeroBackground" : "newHorizonsHeroBackgroundNoLeadership"))
{

	OBJECT_CONSTRUCTION;
	curHero = hero;
	newHorizonsLayout = useNewHorizonsHeroLayout(hero);
	statRowLeadership = heroWindowShowsLeadership(hero);

	banner = std::make_shared<CAnimImage>(AnimationPath::builtin("CREST58"), GAME->interface()->playerID.getNum(), 0, 606, 8);
	name = std::make_shared<CLabel>(190, 38, EFonts::FONT_BIG, ETextAlignment::CENTER, Colors::YELLOW);
	const bool showsGrowth = hero->getPrimaryGrowthView().has_value();
	const bool showsCapabilities = hero->getArmyCommand().has_value() || hero->getSiegeCapabilities().has_value();
	const bool showsMasteries = hero->getMasteryView().has_value();
	const bool showsPerks = newHorizonsHeroes::usesPerkRules(hero->getPerkState().getRules());
	const bool showsDevelopment = showsGrowth || showsCapabilities || showsMasteries || showsPerks;
	title = std::make_shared<CLabel>(showsDevelopment ? 175 : 190, 61, EFonts::FONT_MEDIUM, ETextAlignment::CENTER, Colors::WHITE, "", showsDevelopment ? 180 : 0);
	classLean = std::make_shared<HeroClassLeanIndicator>();
	if(showsDevelopment)
	{
		growthButton = std::make_shared<CButton>(Point(273, 49), AnimationPath::builtin("NH_hero_growth_entry"),
			CButton::tooltip("Class skill odds", "View class weights for secondary-skill offers. Actual next-level probabilities depend on eligible choices."),
			[this]
			{
				ENGINE->windows().createAndPushWindow<HeroSkillOddsWindow>(*curHero);
			});
		growthButton->setHoverable(true);
		if(newHorizonsLayout)
			growthButton->setImage(AnimationPath::builtin("NH_info_button_small"));
	}

	createHeroControls(hero);
	createHeroAttributes();
	createHeroSkillSlots(hero);
	createHeroStatLabels();
	finishHeroLayout();
	addUsedEvents(KEYBOARD);
	CHeroWindow::updateArtifacts();
}

void CHeroWindow::onScreenResize()
{
	const bool refresh = newHorizonsLayout;
	if(newHorizonsLayout && !useNewHorizonsHeroLayout(curHero))
		restoreLegacyLayout();
	CWindowObject::onScreenResize();
	if(refresh)
		refreshHero(isActive());
}

void CHeroWindow::keyPressed(EShortcut key)
{
	if(key == EShortcut::ADVENTURE_OPEN_WIKI)
		ENGINE->windows().createAndPushWindow<WikiWindow>(
			WikiWindow::Style::BROWN,
			WikiEntryKey{WikiCategory::HERO, curHero->getHeroType()->getJsonKey()});
}

void CHeroWindow::updateArtifacts()
{
	refreshHero(true);
}

void CHeroWindow::refreshHero(bool refreshArtifactInteraction)
{
	OBJECT_CONSTRUCTION;

	assert(curHero);
	refreshDemonicReserveVisibility();
	if(newHorizonsLayout && !useNewHorizonsHeroLayout(curHero))
		restoreLegacyLayout();
	// An inactive resize only changes presentation. The inherited refresh also
	// writes the global drag cursor and hover text, which belong to the active modal.
	if(refreshArtifactInteraction)
		CWindowWithArtifacts::updateArtifacts();

	heroWindowLabelText::setHeroName(*name, GAME->translator().translate(curHero->getNameTextID()), newHorizonsLayout);
	MetaString titleText;
	titleText.appendTextID("core.genrltxt.342");
	titleText.replaceNumber(curHero->level);
	titleText.replaceTextID(curHero->getClassNameTextID());
	const auto fullTitle = titleText.toString(&GAME->translator());
	const bool titleElided = heroWindowLabelText::setTitle(*title, fullTitle, newHorizonsLayout);
	classLean->setHero(*curHero, *title);

	const auto specialty = heroSpecialtyPresentation(*curHero);
	specArea->text = specialty.description;
	specArea->details = specialty.details;
	specImage->setAnimationPath(specialty.animation(), specialty.frame());
	specImage->setScale(Point(44, 44));
	specArea->hoverText = specialty.name;
	heroWindowLabelText::setSpecialtyName(*specName, specialty.name, newHorizonsLayout);

	tacticsButton = std::make_shared<CToggleButton>(newHorizonsLayout ? Point(544, 544) : Point(539, 483), AnimationPath::builtin("hsbtns8.def"), std::make_pair(LIBRARY->generaltexth->translate("core.heroscrn.26"), LIBRARY->generaltexth->translate("core.heroscrn.31")), 0, EShortcut::HERO_TOGGLE_TACTICS);
	tacticsButton->addHoverText(EButtonState::HIGHLIGHTED, LIBRARY->generaltexth->translate("core.heroscrn.25"));
	tacticsButton->setSelectedSilent(curHero->tacticFormationEnabled);

	MetaString dismissText;
	dismissText.appendTextID("core.heroscrn.16");
	dismissText.replaceTextID(curHero->getNameTextID());
	dismissText.replaceTextID(curHero->getClassNameTextID());

	dismissButton->addHoverText(EButtonState::NORMAL, dismissText.toString(&GAME->translator()));
	const auto shownHoverText = portraitArea->hoverText;
	portraitArea->hoverText = curHero->getObjectName().toString(&GAME->translator());
	if(titleElided)
		portraitArea->hoverText += " / " + fullTitle;
	portraitArea->hoverText = HeroChoiceMarker::describe(portraitArea->hoverText, *curHero);
	portraitArea->text = GAME->translator().translate(curHero->getBiographyTextID());
	portraitImage->setFrame(curHero->getIconIndex());
	choiceMarker->setHero(curHero);
	choiceMarker->moveTo(portraitImage->pos.topLeft());
	if(portraitArea->hoverText != shownHoverText)
	{
		// The mouse may rest on the portrait while its number changes.
		statusbar->clearIfMatching(shownHoverText);
		if(portraitArea->pos.isInside(ENGINE->getCursorPosition()))
			statusbar->write(portraitArea->hoverText);
	}

	refreshGarrisonAndArtifacts();
	refreshPrimarySkills();
	refreshSecondarySkills();
	refreshHeroReadout();
	refreshLegacyReadouts();
	refreshHeroTooltips();
	refreshActionButtons();

	morale->set(curHero);
	luck->set(curHero);

	redraw();
}

void CHeroWindow::refreshGarrisonAndArtifacts()
{
	if(!garr)
	{
		bool removableTroops = curHero->getOwner() == GAME->interface()->playerID;
		MetaString helpBoxText = MetaString::createFromTextID("core.heroscrn.32");
		helpBoxText.replaceTextID("core.genrltxt.43");
		std::string helpBox = helpBoxText.toString(&GAME->translator());

		garr = std::make_shared<CGarrisonInt>(newHorizonsLayout ? Point(12, 544) : Point(15, 485), 8, Point(), curHero, nullptr, removableTroops);
		auto split = std::make_shared<CButton>(newHorizonsLayout ? Point(544, 576) : Point(539, 519), AnimationPath::builtin("hsbtns9.def"), CButton::tooltip(LIBRARY->generaltexth->allTexts[256], helpBox), [this](){ garr->splitClick(); }, EShortcut::HERO_ARMY_SPLIT);
		garr->addSplitBtn(split);
	}
	if(!arts)
	{
		arts = std::make_shared<CArtifactsOfHeroMain>(newHorizonsLayout ? Point(65, 66) : Point(-65, -8));
		arts->clickPressedCallback = [this](const CArtPlace & artPlace, const Point & cursorPosition){clickPressedOnArtPlace(curHero, artPlace.slot, true, false, false, cursorPosition);};
		arts->showPopupCallback = [this](CArtPlace & artPlace, const Point & cursorPosition){showArtifactPopup(*arts, artPlace, cursorPosition);};
		arts->gestureCallback = [this](const CArtPlace & artPlace, const Point & cursorPosition){showQuickBackpackWindow(curHero, artPlace.slot, cursorPosition);};
		arts->setHero(curHero);
		addSet(arts);
		enableKeyboardShortcuts();
	}

	int serial = GAME->interface()->cb->getHeroSerial(curHero, false);

	listSelection.reset();
	if(serial >= 0)
		listSelection = std::make_shared<CPicture>(ImagePath::builtin("HPSYYY"), newHorizonsLayout ? 739 : 612, (newHorizonsLayout ? 28 : 33) + serial * 54);
}

void CHeroWindow::refreshSecondarySkills()
{
	//secondary skills support
	for(size_t g=0; g < secSkills.size(); ++g)
	{
		int offset = secSkillSlider ? secSkillSlider->getValue() * 2 : 0;
		if(newHorizonsLayout)
			refreshPerkRow(g, offset);
		if(curHero->secSkills.size() < g + offset + 1)
		{
			secSkillNames[g]->setText("");
			secSkillValues[g]->setText("");
			secSkills[g]->setSkill(SecondarySkill::NONE);
			continue;
		}
		SecondarySkill skill = curHero->secSkills[g + offset].first;
		int	level = curHero->getSecSkillLevel(skill);
		std::string skillValue = GAME->translator().translate("core.skilllev", level-1);

		heroWindowLabelText::setSkillName(*secSkillNames[g], newHorizonsPerkHelp::skillLabel(curHero, skill), newHorizonsLayout);
		secSkillValues[g]->setText(skillValue);
		secSkills[g]->setSkillForHero(*curHero, skill, level);
	}
}

void CHeroWindow::refreshPerkRow(size_t g, int offset)
{
	// Keep all reserved cells visible, but bind them to the hero's saved
	// perk selections when a row has a New Horizons skill.  This is a
	// presentation-only readback: selecting a cell never changes state.
	for(size_t ability = 0; ability < 3; ++ability)
	{
		const auto & area = provisionalAbilityAreas.at(g * 3 + ability);
		const auto & cellLabels = provisionalAbilityLabels[g];
		const auto labelIndex = ability * 3;
		const auto slot = heroPerkSlotView(*curHero, g + offset, ability);
		// Three lines of text need the whole height of the cell.
		const std::array<int, 3> lines = slot.lent ? std::array{12, 1, 23} : std::array{11, 2, 20};
		for(size_t label = 0; label < 3; ++label)
		{
			cellLabels.at(labelIndex + label)->moveTo(area->pos.topLeft() + Point(36, lines[label]));
			cellLabels.at(labelIndex + label)->color = slot.lent && label < 2 ? lentPerkLook::NAME : Colors::WHITE;
			cellLabels.at(labelIndex + label)->setText(slot.captions[label]);
			cellLabels.at(labelIndex + label)->setEnabled(!slot.captions[label].empty());
		}
		area->text = slot.text;
		area->details = slot.details;
		area->hoverText = slot.hint;
		area->setEnabled(slot.shown);
		lentPerkFrames[g][ability]->setEnabled(slot.lent);
		if(slot.icon)
			provisionalAbilityIcons[g][ability]->setAnimationPath(AnimationPath::builtin(*slot.icon), 0);
		provisionalAbilityIcons[g][ability]->setEnabled(slot.icon.has_value());
	}
}

void CHeroWindow::refreshOutfitButton()
{
	if(!outfitButton)
		return;
	const bool second = curHero->getOutfits().secondWorn;
	auto invitation = MetaString::createFromTextID("new-horizons.outfit.button");
	invitation.replaceRawString(HeroOutfits::name(!second));

	const auto * player = GAME->interface();
	const auto meetings = ENGINE->windows().findWindows<CExchangeWindow>();
	const bool meeting = std::ranges::any_of(meetings, [this](const auto & window) { return window->holdsGarrison(curHero); });
	const bool blocked = !player->makingTurn || player->battleInt || meeting || curHero->getOwner() != player->playerID || getPickedArtifact();

	// Take the old invitation off the status bar before the text changes, then show the new one.
	const bool hovered = outfitButton->isHovered() && !outfitButton->isBlocked();
	if(hovered)
		outfitButton->hover(false);
	outfitButton->setTextOverlay(HeroOutfits::name(second), FONT_MEDIUM, blocked ? ColorRGBA(100, 80, 60) : Colors::YELLOW);
	outfitButton->addHoverText(EButtonState::NORMAL, invitation.toString(&GAME->translator()));
	outfitButton->block(blocked);
	if(hovered && !blocked)
		outfitButton->hover(true);
	outfitButton->redraw();
}

void CHeroWindow::refreshActionButtons()
{
	//if we have exchange window with this curHero open
	bool noDismiss=false;

	for(auto cew : ENGINE->windows().findWindows<CExchangeWindow>())
	{
		if (cew->holdsGarrison(curHero))
			noDismiss = true;
	}

	//if player only have one hero and no towns
	if(!GAME->interface()->cb->howManyTowns() && GAME->interface()->cb->howManyHeroes() == 1)
		noDismiss = true;

	if(curHero->isMissionCritical() || GAME->interface()->cb->getTournament())
		noDismiss = true;

	dismissButton->block(noDismiss);
	refreshOutfitButton();

	const bool hasBattlecraftTactics = curHero->hasActivePerk("new-horizons:battlecraft", "new-horizons:battlecraft.tactics");
	if(curHero->valOfBonuses(BonusType::BEFORE_BATTLE_REPOSITION) == 0 && !hasBattlecraftTactics)
	{
		tacticsButton->block(true);
	}
	else
	{
		tacticsButton->block(false);
		tacticsButton->addCallback([this](bool on){ GAME->interface()->cb->setTactics(curHero, on); });
	}

	formations->resetCallback();
	//setting formations
	formations->setSelected(curHero->formation == EArmyFormation::TIGHT ? 1 : 0);
	formations->addCallback([this](int value){ GAME->interface()->cb->setFormation(curHero, static_cast<EArmyFormation>(value));});
}

void CHeroWindow::dismissCurrent()
{
	GAME->interface()->showYesNoDialog(LIBRARY->generaltexth->allTexts[22], [this]()
		{
			arts->putBackPickedArtifact();
			close();
			GAME->interface()->cb->dismissHero(curHero);
			arts->setHero(nullptr);
		}, nullptr);
}

void CHeroWindow::createBackpackWindow()
{
	ENGINE->windows().createAndPushWindow<CHeroBackpackWindow>(curHero, artSets);
}

void CHeroWindow::commanderWindow()
{
	const auto pickedArtInst = getPickedArtifact();
	const auto hero = getHeroPickedArtifact();

	if(pickedArtInst)
	{
		const auto freeSlot = ArtifactUtils::getArtAnyPosition(curHero->getCommander(), pickedArtInst->getTypeId());
		if(vstd::contains(ArtifactUtils::commanderSlots(), freeSlot)) // We don't want to put it in commander's backpack!
		{
			ArtifactLocation dst(curHero->id, freeSlot);
			dst.creature = SlotID::COMMANDER_SLOT_PLACEHOLDER;
			GAME->interface()->cb->swapArtifacts(ArtifactLocation(hero->id, ArtifactPosition::TRANSITION_POS), dst);
		}
	}
	else
	{
		ENGINE->windows().createAndPushWindow<CStackWindow>(curHero->getCommander(), false);
	}
}

void CHeroWindow::updateGarrisons()
{
	garr->recreateSlots();
	if(newHorizonsLayout)
		refreshCommandPresentation(); // Covered windows must not change the shared artifact cursor.
	else
		morale->set(curHero);
}

bool CHeroWindow::holdsGarrison(const CArmedInstance * army)
{
	return army == curHero;
}
