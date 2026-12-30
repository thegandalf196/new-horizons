/*
 * BattleWindow.cpp, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#include "StdInc.h"
#include "BattleWindow.h"
#include "SylvanAmbushWaitButton.h"
#include "PassiveFactionSkillPresentation.h"
#include "BattleTargetSelectionPanel.h"

#include "BattleActionsController.h"
#include "BattleConsole.h"
#include "BattleFieldController.h"
#include "BattleInterface.h"
#include "CreatureContinuationUI.h"
#include "BattleStacksController.h"
#include "HeroInfoWindow.h"
#include "QuickSpellPanel.h"
#include "BattleHeroActionWindow.h"
#include "StackInfoBasicPanel.h"
#include "StackQueue.h"
#include "UnitActionPanel.h"

#include "../CPlayerInterface.h"
#include "../GameEngine.h"
#include "../GameInstance.h"
#include "../adventureMap/CInGameConsole.h"
#include "../adventureMap/TurnTimerWidget.h"
#include "../gui/CursorHandler.h"
#include "../gui/Shortcut.h"
#include "../gui/WindowHandler.h"
#include "render/CAnimation.h"
#include "render/Canvas.h"
#include "render/IFont.h"
#include "render/IRenderHandler.h"
#include "../widgets/Buttons.h"
#include "../widgets/GraphicalPrimitiveCanvas.h"
#include "../widgets/Images.h"
#include "../widgets/TextControls.h"
#include "../render/Colors.h"
#include "../windows/CCreatureWindow.h"
#include "../windows/CMarketWindow.h"
#include "../windows/CMessage.h"
#include "../windows/CSpellWindow.h"
#include "../windows/InfoWindows.h"
#include "../windows/settings/SettingsMainWindow.h"

#include "../../lib/CConfigHandler.h"
#include "../../lib/CSkillHandler.h"
#include "../../lib/CStack.h"
#include "../../lib/GameLibrary.h"
#include "../../lib/StartInfo.h"
#include "../../lib/battle/BattleInfo.h"
#include "../../lib/battle/CUnitState.h"
#include "../../lib/battle/NewHorizonsBloodrage.h"
#include "../../lib/bonuses/BonusEnum.h"
#include "../../lib/battle/CPlayerBattleCallback.h"
#include "../../lib/callback/CCallback.h"
#include "../../lib/entities/artifact/CArtHandler.h"
#include "../../lib/filesystem/ResourcePath.h"
#include "../../lib/gameState/InfoAboutArmy.h"
#include "../../lib/mapping/CMapHeader.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/spells/CSpell.h"
#include "../../lib/spells/NewHorizonsMagic.h"
#include "../../lib/battle/NewHorizonsBattlecraft.h"
#include "../../lib/mapObjects/CGTownInstance.h"
#include "../../lib/texts/CGeneralTextHandler.h"

namespace
{
constexpr int ordersControlPitch = 51;

/// With Orders, the console and its arrows move one button pitch left. The stock bar
/// still paints the console frame and its double divider at their old places, where
/// they peeked out above and below the Orders button; use the generated bar that
/// moves them too and gives Orders a native button slot.
void useOrdersBattleBar(JsonNode & config)
{
	const auto player = GAME->interface() ? GAME->interface()->playerID : PlayerColor(1);
	for(auto & item : config["items"].Vector())
	{
		if(item["name"].String() != "menuBattle")
			continue;
		item["image"].String() = "NH_battleBarOrders-" + (player.isValidPlayer() ? player : PlayerColor(1)).toString() + ".png";
		item["playerColored"].Bool() = false; // the generated bar is already in the player's colour
	}
}
// StackInfoBasicPanel's tallest child is the CCRPOP background at y=37 with
// height 286. Keep the outside hero/status/stack column inside short screens.
constexpr int outsideStackInfoPanelExtent = 37 + 286;
constexpr int outsideTimerGap = 9;
}

namespace
{
class RealityWarpPreviewWindow final : public CWindowObject
{
	std::vector<std::shared_ptr<CIntObject>> widgets;
public:
	RealityWarpPreviewWindow(const std::string & text, std::function<void()> confirm,
		std::function<void()> cancel) : CWindowObject(BORDERED)
	{
		pos = Rect(0, 0, 640, 420);
		center();
		OBJECT_CONSTRUCTION;
		widgets.push_back(std::make_shared<CFilledTexture>(ImagePath::builtin("DiBoxBck"), Rect(0, 0, 640, 420)));
		widgets.push_back(std::make_shared<CLabel>(320, 12, FONT_SMALL,
			ETextAlignment::TOPCENTER, Colors::YELLOW, "Reality Warp — complete exchange"));
		widgets.push_back(std::make_shared<CTextBox>(text, Rect(16, 38, 608, 320), 0,
			FONT_SMALL, ETextAlignment::TOPLEFT, Colors::WHITE));
		auto yes = std::make_shared<CButton>(Point(224, 376), AnimationPath::builtin("settingsWindow/button80"),
			CButton::tooltip("Confirm", "Revalidate the complete exchange and cast."), [this, confirm]()
		{
			close();
			confirm();
		});
		yes->setTextOverlay("Confirm", FONT_SMALL, Colors::WHITE);
		yes->assignedKey = EShortcut::GLOBAL_ACCEPT;
		widgets.push_back(yes);
		auto no = std::make_shared<CButton>(Point(336, 376), AnimationPath::builtin("settingsWindow/button80"),
			CButton::tooltip("Cancel", "Cancel Reality Warp without casting."), [this, cancel]()
		{
			close();
			cancel();
		});
		no->setTextOverlay("Cancel", FONT_SMALL, Colors::WHITE);
		no->assignedKey = EShortcut::GLOBAL_CANCEL;
		widgets.push_back(no);
	}
};
}

void BattleWindow::showRealityWarpPreview(const std::string & text, std::function<void()> confirm,
	std::function<void()> cancel)
{
	ENGINE->windows().pushWindow(std::make_shared<RealityWarpPreviewWindow>(text, std::move(confirm), std::move(cancel)));
}

BattleWindow::BattleWindow(BattleInterface & Owner)
	: owner(Owner)
{
	OBJECT_CONSTRUCTION;
	pos.w = 800;
	pos.h = 600;
	pos = center();

	PlayerColor defenderColor = owner.getBattle()->getBattle()->getSidePlayer(BattleSide::DEFENDER);
	PlayerColor attackerColor = owner.getBattle()->getBattle()->getSidePlayer(BattleSide::ATTACKER);
	bool isDefenderHuman = defenderColor.isValidPlayer() && GAME->interface()->cb->getStartInfo()->playerInfos.at(defenderColor).isControlledByHuman();
	bool isAttackerHuman = attackerColor.isValidPlayer() && GAME->interface()->cb->getStartInfo()->playerInfos.at(attackerColor).isControlledByHuman();
	onlyOnePlayerHuman = isDefenderHuman != isAttackerHuman;

	REGISTER_BUILDER("battleConsole", &BattleWindow::buildBattleConsole);
	
	JsonNode config(JsonPath::builtin("config/widgets/BattleWindow2.json"));
	if(owner.getBattle()->battleUsesHeroCommands())
		useOrdersBattleBar(config);
	
	addShortcut(EShortcut::BATTLE_TOGGLE_QUICKSPELL, [this](){ this->toggleStickyQuickSpellVisibility();});
	addShortcut(EShortcut::BATTLE_SPELL_SHORTCUT_0,  [this](){ useSpellIfPossible(0);  });
	addShortcut(EShortcut::BATTLE_SPELL_SHORTCUT_1,  [this](){ useSpellIfPossible(1);  });
	addShortcut(EShortcut::BATTLE_SPELL_SHORTCUT_2,  [this](){ useSpellIfPossible(2);  });
	addShortcut(EShortcut::BATTLE_SPELL_SHORTCUT_3,  [this](){ useSpellIfPossible(3);  });
	addShortcut(EShortcut::BATTLE_SPELL_SHORTCUT_4,  [this](){ useSpellIfPossible(4);  });
	addShortcut(EShortcut::BATTLE_SPELL_SHORTCUT_5,  [this](){ useSpellIfPossible(5);  });
	addShortcut(EShortcut::BATTLE_SPELL_SHORTCUT_6,  [this](){ useSpellIfPossible(6);  });
	addShortcut(EShortcut::BATTLE_SPELL_SHORTCUT_7,  [this](){ useSpellIfPossible(7);  });
	addShortcut(EShortcut::BATTLE_SPELL_SHORTCUT_8,  [this](){ useSpellIfPossible(8);  });
	addShortcut(EShortcut::BATTLE_SPELL_SHORTCUT_9,  [this](){ useSpellIfPossible(9);  });
	addShortcut(EShortcut::BATTLE_SPELL_SHORTCUT_10, [this](){ useSpellIfPossible(10); });
	addShortcut(EShortcut::BATTLE_SPELL_SHORTCUT_11, [this](){ useSpellIfPossible(11); });

	addShortcut(EShortcut::GLOBAL_OPTIONS, std::bind(&BattleWindow::bOptionsf, this));
	addShortcut(EShortcut::BATTLE_SURRENDER, std::bind(&BattleWindow::bSurrenderf, this));
	addShortcut(EShortcut::BATTLE_RETREAT, std::bind(&BattleWindow::bFleef, this));
	addShortcut(EShortcut::BATTLE_AUTOCOMBAT, std::bind(&BattleWindow::bAutofightf, this));
	addShortcut(EShortcut::BATTLE_END_WITH_AUTOCOMBAT, std::bind(&BattleWindow::endWithAutocombat, this));
	addShortcut(EShortcut::BATTLE_CAST_SPELL, std::bind(&BattleWindow::bSpellf, this));
	addShortcut(EShortcut::BATTLE_WAIT, std::bind(&BattleWindow::bWaitf, this));
	addShortcut(EShortcut::BATTLE_DEFEND, std::bind(&BattleWindow::bDefencef, this));
	addShortcut(EShortcut::BATTLE_CONSOLE_UP, std::bind(&BattleWindow::bConsoleUpf, this));
	addShortcut(EShortcut::BATTLE_CONSOLE_DOWN, std::bind(&BattleWindow::bConsoleDownf, this));
	addShortcut(EShortcut::BATTLE_TACTICS_NEXT, std::bind(&BattleWindow::bTacticNextStack, this));
	addShortcut(EShortcut::BATTLE_TACTICS_END, std::bind(&BattleWindow::bTacticPhaseEnd, this));
	addShortcut(EShortcut::BATTLE_OPEN_ACTIVE_UNIT, std::bind(&BattleWindow::bOpenActiveUnit, this));
	addShortcut(EShortcut::BATTLE_OPEN_HOVERED_UNIT, std::bind(&BattleWindow::bOpenHoveredUnit, this));

	addShortcut(EShortcut::BATTLE_TOGGLE_GRID, [this](){ this->toggleBattleSetting("cellBorders"); });
	addShortcut(EShortcut::BATTLE_TOGGLE_MOUSE_SHADOW, [this](){ this->toggleBattleSetting("mouseShadow"); });
	addShortcut(EShortcut::BATTLE_TOGGLE_MOVEMENT_SHADOW, [this](){ this->toggleBattleSetting("stackRange"); });
	addShortcut(EShortcut::BATTLE_TOGGLE_STACK_INFO, [this](){ this->toggleStackInfoWindowsVisibility(); });

	addShortcut(EShortcut::BATTLE_TOGGLE_QUEUE, [this](){ this->toggleQueueVisibility();});
	addShortcut(EShortcut::BATTLE_TOGGLE_HEROES_STATS, [this](){ this->toggleStickyHeroWindowsVisibility();});
	addShortcut(EShortcut::BATTLE_USE_CREATURE_SPELL, [this](){ this->owner.actionsController->enterCreatureCastingMode(); });
	addShortcut(EShortcut::GLOBAL_ACCEPT, [this](){
		if(this->owner.actionsController)
		{
			if(this->owner.actionsController->stormOfDaggersTargetSelectionModeActive())
				this->owner.actionsController->confirmStormOfDaggersTargets();
			else if(this->owner.actionsController->soulChainTargetSelectionModeActive())
				this->owner.actionsController->confirmSoulChainTargets();
			else
				this->owner.actionsController->confirmRepeatedPlacement();
		}
	});
	addShortcut(EShortcut::GLOBAL_BACKSPACE, [this](){
		if(this->owner.actionsController)
		{
			if(this->owner.actionsController->realityWarpTargetSelectionModeActive())
				this->owner.actionsController->undoRealityWarpTarget();
			else if(this->owner.actionsController->vengefulVinesTargetSelectionModeActive())
				this->owner.actionsController->undoVengefulVinesSelection();
			else if(this->owner.actionsController->stormOfDaggersTargetSelectionModeActive())
				this->owner.actionsController->undoStormOfDaggersTarget();
			else if(this->owner.actionsController->soulChainTargetSelectionModeActive())
				this->owner.actionsController->undoSoulChainTarget();
			else
				this->owner.actionsController->undoRepeatedPlacement();
		}
	});
	addShortcut(EShortcut::GLOBAL_CANCEL, [this]()
	{
		this->owner.actionsController->endCastingSpell();
	});
	setShortcutBlocked(EShortcut::GLOBAL_ACCEPT, true);
	setShortcutBlocked(EShortcut::GLOBAL_BACKSPACE, true);
	addShortcut(EShortcut::ADVENTURE_QUICK_LOAD, [this](){
		//allow quick load only on player turn while no animations are ongoing
		if (!this->owner.hasAnimations() && this->owner.stacksController->getActiveStack())
			GAME->interface()->proposeQuickLoadingGame(); });

	build(config);
	// Share one coherent leather selection strip across ordered targeting and
	// repeated spell placement. Its inset readback leaves the battlefield open
	// while native button faces provide Undo, Cancel, and Confirm.
	battleTargetSelectionPanel = std::make_shared<BattleTargetSelectionPanel>(owner);
	addWidget("nhBattleTargetSelection", battleTargetSelectionPanel);
	if(owner.getBattle()->battleUsesHeroCommands())
	{
		widget<CButton>("consoleUp")->moveBy(Point(-ordersControlPitch, 0));
		widget<CButton>("consoleDown")->moveBy(Point(-ordersControlPitch, 0));
		addShortcut(EShortcut::BATTLE_OPEN_ORDERS, [this] { bOrdersf(); });
		ordersButton = std::make_shared<CButton>(Point(595, 560), AnimationPath::builtin("NH_orders_gauntlet_framed"),
			CButton::tooltip("Orders", ""));
		ordersButton->addPopupCallback([this]
		{
			std::string reason;
			if(CPlayerInterface::battleInt.get() != &owner || !owner.curInt || !owner.actionsController)
				reason = "Battle context is no longer available.";
			else if(owner.curInt->isAutoFightOn)
				reason = "Autofight currently controls this battle.";
			else if(owner.isDeploymentPhase())
				reason = "Orders are unavailable during tactics.";
			else if(!owner.currentHero())
				reason = "No commanding hero is available.";
			else if(owner.actionsController->heroSpellcastingModeActive())
				reason = "Finish or cancel spell targeting first.";
			else if(!owner.makingTurn())
				reason = "It is not your turn.";
			else if(owner.getBattle()->battleHeroActionAllowanceCounts(owner.getBattle()->battleGetMySide()).heroActions == 0)
				reason = "The shared Hero Action has already been spent this round.";
			else if(ordersButton->isBlocked())
				reason = "Battle input is temporarily unavailable.";
			else
				reason = "Open Orders to inspect commands and their current availability.";
			CRClickPopup::createAndPush(reason + "\n\nOrders use the shared Hero Action. No Mana, Command expenditure or spellbook is required. Opening or reading the panel spends nothing.");
		});
		// Use the configurable interface's normal single-dispatch path: it defers
		// to an active assigned button. loadButtonHotkey attaches the callback once.
		JsonNode ordersHotkey;
		ordersHotkey.String() = "battleOpenOrders";
		loadButtonHotkey(ordersButton, ordersHotkey);
		addWidget("nhOrders", ordersButton);
		ordersButton->setHoverable(true);
		setShortcutBlocked(EShortcut::BATTLE_OPEN_ORDERS, true);
	}
	
	console = widget<BattleConsole>("console");

	owner.console = console;

	owner.fieldController.reset( new BattleFieldController(owner));
	owner.fieldController->createHeroes();

	createQueue();
	createQuickSpellWindow();
	createStickyHeroInfoWindows();
	createTimerInfoWindows();
	setPositionInfoWindow();

	if (owner.isDeploymentPhase())
		tacticPhaseStarted(owner.isInTacticsMode());
	else
		tacticPhaseEnded();

	addUsedEvents(LCLICK | KEYBOARD);
	// Later battlefield/queue children must not paint over the targeting controls.
	battleTargetSelectionPanel->reposition();
	moveChildForeground(battleTargetSelectionPanel.get());
}

void BattleWindow::createQueue()
{
	OBJECT_CONSTRUCTION;

	//create stack queue and adjust our own position
	bool embedQueue;
	bool showQueue = settings["battle"]["showQueue"].Bool();
	std::string queueSize = settings["battle"]["queueSize"].String();

	if(queueSize == "auto")
		embedQueue = ENGINE->screenDimensions().y < 700;
	else
		embedQueue = ENGINE->screenDimensions().y < 700 || queueSize == "small";

	queue = std::make_shared<StackQueue>(embedQueue, owner);
	if(!embedQueue && showQueue)
	{
		//re-center, taking into account stack queue position
		pos.y -= queue->pos.h;
		pos.h += queue->pos.h;
	}
	if(showQueue)
		pos = center();

	if (!showQueue)
		queue->disable();
}

void BattleWindow::createStickyHeroInfoWindows()
{
	OBJECT_CONSTRUCTION;

	if(owner.defendingHeroInstance)
	{
		InfoAboutHero info;
		info.initFromHero(owner.defendingHeroInstance, InfoAboutHero::EInfoLevel::INBATTLE);
		defenderHeroWindow = std::make_shared<HeroInfoBasicPanel>(info, nullptr, true, true);
	}
	if(owner.attackingHeroInstance)
	{
		InfoAboutHero info;
		info.initFromHero(owner.attackingHeroInstance, InfoAboutHero::EInfoLevel::INBATTLE);
		attackerHeroWindow = std::make_shared<HeroInfoBasicPanel>(info, nullptr, true, true);
	}
	if(attackerHeroWindow)
		attackerHeroStatus = std::make_shared<HeroBattleStatusArea>(
			Point(pos.x + 1 + HeroInfoPanelLayout::effectAreaLeft,
				pos.y + HeroInfoPanelLayout::compactPanelOffsetY + HeroInfoPanelLayout::effectAreaTop));
	if(defenderHeroWindow)
		defenderHeroStatus = std::make_shared<HeroBattleStatusArea>(
			Point(pos.x + pos.w - 79 + HeroInfoPanelLayout::effectAreaLeft,
				pos.y + HeroInfoPanelLayout::compactPanelOffsetY + HeroInfoPanelLayout::effectAreaTop));

	refreshHeroBattleStatus(BattleSide::ATTACKER);
	refreshHeroBattleStatus(BattleSide::DEFENDER);

	bool showInfoWindows = settings["battle"]["stickyHeroInfoWindows"].Bool();

	if(!showInfoWindows)
	{
		if(attackerHeroWindow)
			attackerHeroWindow->disable();

		if(defenderHeroWindow)
			defenderHeroWindow->disable();
		if(attackerHeroStatus)
			attackerHeroStatus->enable();
		if(defenderHeroStatus)
			defenderHeroStatus->enable();
	}
	else
	{
		if(attackerHeroStatus)
			attackerHeroStatus->disable();
		if(defenderHeroStatus)
			defenderHeroStatus->disable();
	}

	setPositionInfoWindow();
}

void BattleWindow::createQuickSpellWindow()
{
	OBJECT_CONSTRUCTION;

	quickSpellWindow = std::make_shared<QuickSpellPanel>(owner);
	quickSpellWindow->moveTo(Point(pos.x - 52, pos.y));

	unitActionWindow = std::make_shared<UnitActionPanel>(owner);
	unitActionWindow->moveTo(Point(pos.x + pos.w, pos.y));

	if(settings["battle"]["enableQuickSpellPanel"].Bool())
		showStickyQuickSpellWindow();
	else
		hideStickyQuickSpellWindow();
}

void BattleWindow::toggleStickyQuickSpellVisibility()
{
	if(settings["battle"]["enableQuickSpellPanel"].Bool())
		hideStickyQuickSpellWindow();
	else
		showStickyQuickSpellWindow();
}

void BattleWindow::hideStickyQuickSpellWindow()
{
	Settings showStickyQuickSpellWindow = settings.write["battle"]["enableQuickSpellPanel"];
	showStickyQuickSpellWindow->Bool() = false;

	quickSpellWindow->disable();
	unitActionWindow->disable();

	createTimerInfoWindows();
	setPositionInfoWindow();
	ENGINE->windows().totalRedraw();
}

void BattleWindow::showStickyQuickSpellWindow()
{
	Settings showStickyQuickSpellWindow = settings.write["battle"]["enableQuickSpellPanel"];
	showStickyQuickSpellWindow->Bool() = true;

	auto hero = owner.getBattle()->battleGetMyHero();

	bool quickSpellWindowVisible = hasSpaceForQuickActions() && hero != nullptr && hero->hasSpellbook();
	bool unitActionWindowVisible = hasSpaceForQuickActions();

	quickSpellWindow->setEnabled(quickSpellWindowVisible);
	unitActionWindow->setEnabled(unitActionWindowVisible);

	if(owner.actionsController && unitActionWindowVisible) // needed after resize of window
		owner.actionsController->activateStack();

	createTimerInfoWindows();
	setPositionInfoWindow();
	ENGINE->windows().totalRedraw();
}

void BattleWindow::createTimerInfoWindows()
{
	OBJECT_CONSTRUCTION;

	// setPositionInfoWindow() puts them in their places.
	if(GAME->interface()->cb->getStartInfo()->turnTimerInfo.battleTimer != 0 || GAME->interface()->cb->getStartInfo()->turnTimerInfo.unitTimer != 0)
	{
		PlayerColor attacker = owner.getBattle()->sideToPlayer(BattleSide::ATTACKER);
		PlayerColor defender = owner.getBattle()->sideToPlayer(BattleSide::DEFENDER);

		if (attacker.isValidPlayer())
		{
			attackerTimerWidget = std::make_shared<TurnTimerWidget>(Point(0, 0), attacker);
		}

		if (defender.isValidPlayer())
		{
			defenderTimerWidget = std::make_shared<TurnTimerWidget>(Point(0, 0), defender);
		}
	}
}

std::shared_ptr<BattleConsole> BattleWindow::buildBattleConsole(const JsonNode & config) const
{
	auto rect = readRect(config["rect"]);
	if(owner.getBattle()->battleUsesHeroCommands())
		rect.w -= ordersControlPitch;
	auto offset = readPosition(config["imagePosition"]);
	auto background = widget<CPicture>("menuBattle");
	return std::make_shared<BattleConsole>(owner, background, rect.topLeft(), offset, rect.dimensions() );
}

void BattleWindow::useSpellIfPossible(int slot)
{
	// Revalidate at activation, not only when the shortcut/button was last blocked.
	if(CPlayerInterface::battleInt.get() != &owner || !owner.curInt || owner.curInt->isAutoFightOn
		|| owner.isDeploymentPhase() || !owner.makingTurn() || !quickSpellWindow)
		return;

	const auto quickSpells = quickSpellWindow->getSpells();
	if(slot < 0 || static_cast<size_t>(slot) >= quickSpells.size())
		return;
	const auto id = std::get<0>(quickSpells[slot]);
	const auto * hero = owner.currentHero();

	if(QuickSpellPanel::canCastNow(owner.getBattle().get(), hero, id))
		owner.castThisSpell(id);
};

void BattleWindow::toggleQueueVisibility()
{
	if(settings["battle"]["showQueue"].Bool())
		hideQueue();
	else
		showQueue();
}

void BattleWindow::toggleBattleSetting(const std::string & name)
{
	Settings setting = settings.write["battle"][name];
	setting->Bool() = !setting->Bool();
	owner.redrawBattlefield();
}

void BattleWindow::toggleStackInfoWindowsVisibility()
{
	Settings setting = settings.write["battle"]["stackInfoBasicPanel"];
	setting->Bool() = !setting->Bool();
	bool show = setting->Bool();

	if(attackerStackWindow)
		attackerStackWindow->setEnabled(show);
	if(defenderStackWindow)
		defenderStackWindow->setEnabled(show);

	ENGINE->windows().totalRedraw();
}

void BattleWindow::hideQueue()
{
	if(settings["battle"]["showQueue"].Bool() == false)
		return;

	Settings showQueue = settings.write["battle"]["showQueue"];
	showQueue->Bool() = false;

	queue->disable();

	if (!queue->embedded)
	{
		//re-center, taking into account stack queue position
		pos.y += queue->pos.h;
		pos.h -= queue->pos.h;
	}
	pos = center();
	setPositionInfoWindow();
	ENGINE->windows().totalRedraw();
}

void BattleWindow::showQueue()
{
	if(settings["battle"]["showQueue"].Bool() == true)
		return;

	Settings showQueue = settings.write["battle"]["showQueue"];
	showQueue->Bool() = true;

	createQueue();
	updateQueue();
	setPositionInfoWindow();
	ENGINE->windows().totalRedraw();
}

void BattleWindow::toggleStickyHeroWindowsVisibility()
{
	if(settings["battle"]["stickyHeroInfoWindows"].Bool())
		hideStickyHeroWindows();
	else
		showStickyHeroWindows();
}

void BattleWindow::hideStickyHeroWindows()
{
	if(settings["battle"]["stickyHeroInfoWindows"].Bool() == false)
		return;

	Settings showStickyHeroInfoWindows = settings.write["battle"]["stickyHeroInfoWindows"];
	showStickyHeroInfoWindows->Bool() = false;

	if(attackerHeroWindow)
		attackerHeroWindow->disable();

	if(defenderHeroWindow)
		defenderHeroWindow->disable();

	if(attackerHeroStatus)
		attackerHeroStatus->enable();

	if(defenderHeroStatus)
		defenderHeroStatus->enable();

	ENGINE->windows().totalRedraw();
}

void BattleWindow::showStickyHeroWindows()
{
	if(settings["battle"]["stickyHeroInfoWindows"].Bool() == true)
		return;

	Settings showStickyHeroInfoWindows = settings.write["battle"]["stickyHeroInfoWindows"];
	showStickyHeroInfoWindows->Bool() = true;


	createStickyHeroInfoWindows();
	ENGINE->windows().totalRedraw();
}

void BattleWindow::updateQueue()
{
	queue->update();
	createQuickSpellWindow();
}

void BattleWindow::setPositionInfoWindow()
{
	const bool placeOutside = placeInfoWindowsOutside();
	int xOffsetAttacker = quickSpellWindow->isDisabled() ? 0 : -51;
	int xOffsetDefender = unitActionWindow->isDisabled() ? 0 : 51;

	int yOffsetAttacker = attackerTimerWidget ? attackerTimerWidget->pos.h + outsideTimerGap : 0;
	int yOffsetDefender = defenderTimerWidget ? defenderTimerWidget->pos.h + outsideTimerGap : 0;
	const int columnTop = outsideColumnTop();
	if(attackerTimerWidget)
		attackerTimerWidget->moveTo(placeOutside ? Point(pos.x - 76 + xOffsetAttacker, columnTop + 1) : pos.topLeft() + Point(1, 135));
	if(defenderTimerWidget)
		defenderTimerWidget->moveTo(placeOutside ? Point(pos.x + pos.w + xOffsetDefender, columnTop + 1) : pos.topLeft() + Point(pos.w - 78, 135));
	const auto compactPanelY = [this](BattleSide side)
	{
		const int contentHeight = std::max(HeroInfoPanelLayout::height,
			HeroInfoPanelLayout::effectAreaTop + heroBattleStatusHeight(side));
		const int top = pos.y;
		const int bottom = std::max(top, ENGINE->screenDimensions().y - contentHeight);
		return std::clamp(pos.y + HeroInfoPanelLayout::compactPanelOffsetY, top, bottom);
	};

	if(defenderHeroWindow)
	{
		Point position = placeOutside
				? Point(pos.x + pos.w - 1 + xOffsetDefender, columnTop + yOffsetDefender)
				: Point(pos.x + pos.w -79, compactPanelY(BattleSide::DEFENDER));
		defenderHeroWindow->moveTo(position);
		const bool aboveBattlefield = !placeOutside;
		defenderHeroWindow->setAboveBattlefield(aboveBattlefield);
		defenderHeroWindow->setBattleStatusRenderDuringShow(!aboveBattlefield);
	}
	if(attackerHeroWindow)
	{
		Point position = placeOutside
				? Point(pos.x - 77 + xOffsetAttacker, columnTop + yOffsetAttacker)
				: Point(pos.x + 1, compactPanelY(BattleSide::ATTACKER));
		attackerHeroWindow->moveTo(position);
		const bool aboveBattlefield = !placeOutside;
		attackerHeroWindow->setAboveBattlefield(aboveBattlefield);
		attackerHeroWindow->setBattleStatusRenderDuringShow(!aboveBattlefield);
	}
	if(defenderHeroStatus && defenderHeroWindow)
		defenderHeroStatus->moveTo(Point(defenderHeroWindow->pos.x + HeroInfoPanelLayout::effectAreaLeft,
			defenderHeroWindow->pos.y + HeroInfoPanelLayout::effectAreaTop));
	if(attackerHeroStatus && attackerHeroWindow)
		attackerHeroStatus->moveTo(Point(attackerHeroWindow->pos.x + HeroInfoPanelLayout::effectAreaLeft,
			attackerHeroWindow->pos.y + HeroInfoPanelLayout::effectAreaTop));
	if(defenderStackWindow)
	{
		Point position = placeOutside
				? Point(pos.x + pos.w - 1 + xOffsetDefender,
					defenderHeroWindow ? defenderHeroWindow->pos.y + HeroInfoPanelLayout::effectAreaTop
						+ heroBattleStatusHeight(BattleSide::DEFENDER) + 3 : columnTop + yOffsetDefender)
				: Point(pos.x + pos.w -79,
					defenderHeroWindow ? compactPanelY(BattleSide::DEFENDER) : pos.y + HeroInfoPanelLayout::compactPanelOffsetY);
		defenderStackWindow->moveTo(position);
		defenderStackWindow->setAboveBattlefield(!placeOutside);
	}
	if(attackerStackWindow)
	{
		Point position = placeOutside
				? Point(pos.x - 77 + xOffsetAttacker,
					attackerHeroWindow ? attackerHeroWindow->pos.y + HeroInfoPanelLayout::effectAreaTop
						+ heroBattleStatusHeight(BattleSide::ATTACKER) + 3 : columnTop + yOffsetAttacker)
				: Point(pos.x + 1,
					attackerHeroWindow ? compactPanelY(BattleSide::ATTACKER) : pos.y + HeroInfoPanelLayout::compactPanelOffsetY);
		attackerStackWindow->moveTo(position);
		attackerStackWindow->setAboveBattlefield(!placeOutside);
	}
}

void BattleWindow::updateHeroInfoWindow(uint8_t side, const InfoAboutHero & hero)
{
	std::shared_ptr<HeroInfoBasicPanel> panelToUpdate = side == 0 ? attackerHeroWindow : defenderHeroWindow;
	if(panelToUpdate)
		panelToUpdate->update(hero);
	refreshHeroBattleStatus(side == 0 ? BattleSide::ATTACKER : BattleSide::DEFENDER);
	setPositionInfoWindow();
}


void BattleWindow::updateHeroBattleStatus()
{
	refreshHeroBattleStatus(BattleSide::ATTACKER);
	refreshHeroBattleStatus(BattleSide::DEFENDER);
	updateDoubleCastCue();
	setPositionInfoWindow();
}

void BattleWindow::updateStackInfoWindow(const CStack * stack)
{
	OBJECT_CONSTRUCTION;

	bool showInfoWindows = settings["battle"]["stackInfoBasicPanel"].Bool();
	const auto battleCallback = owner.getBattle();

	if(stack && stack->unitSide() == BattleSide::DEFENDER)
	{
		defenderStackWindow = std::make_shared<StackInfoBasicPanel>(stack, battleCallback, true,
			owner.stacksController->getDisplayedStackShields(stack));
		defenderStackWindow->setEnabled(showInfoWindows);
	}
	else
		defenderStackWindow = nullptr;
	
	if(stack && stack->unitSide() == BattleSide::ATTACKER)
	{
		attackerStackWindow = std::make_shared<StackInfoBasicPanel>(stack, battleCallback, true,
			owner.stacksController->getDisplayedStackShields(stack));
		attackerStackWindow->setEnabled(showInfoWindows);
	}
	else
		attackerStackWindow = nullptr;
	
	createTimerInfoWindows();
	setPositionInfoWindow();
	redraw();
}

void BattleWindow::refreshHoveredStackStatus(const CStack * stack)
{
	if(!stack)
		return;

	auto panel = stack->unitSide() == BattleSide::DEFENDER ? defenderStackWindow : attackerStackWindow;
	if(panel)
		panel->refreshDefendStatus(stack, owner.stacksController->getDisplayedStackShields(stack));
}

bool BattleWindow::cursorOverStackInfoWindow() const
{
	const Point cursor = ENGINE->getCursorPosition();
	const auto containsCursor = [&cursor](const std::shared_ptr<StackInfoBasicPanel> & panel)
	{
		return panel && !panel->isDisabled() && panel->containsPoint(cursor);
	};
	return containsCursor(attackerStackWindow) || containsCursor(defenderStackWindow);
}

bool BattleWindow::hasStackInfoWindow() const
{
	return attackerStackWindow || defenderStackWindow;
}

void BattleWindow::heroManaPointsChanged(const CGHeroInstance * hero)
{
	if(hero == owner.attackingHeroInstance || hero == owner.defendingHeroInstance)
	{
		InfoAboutHero heroInfo = InfoAboutHero();
		heroInfo.initFromHero(hero, InfoAboutHero::INBATTLE);

		updateHeroInfoWindow(hero == owner.attackingHeroInstance ? 0 : 1, heroInfo);
	}
	else
	{
		logGlobal->error("BattleWindow::heroManaPointsChanged: 'Mana points changed' called for hero not belonging to current battle window");
	}
}

void BattleWindow::activate()
{
	ENGINE->setStatusbar(console);
	CIntObject::activate();
	GAME->interface()->cingconsole->activate();
}

void BattleWindow::deactivate()
{
	ENGINE->setStatusbar(nullptr);
	CIntObject::deactivate();
	GAME->interface()->cingconsole->deactivate();
}

void BattleWindow::keyPressed(EShortcut key)
{
	if (owner.openingPlaying())
		endOpeningWithKey(key);
	else
		InterfaceObjectConfigurable::keyPressed(key);
}

void BattleWindow::clickPressed(const Point & cursorPosition)
{
	if (owner.openingPlaying())
	{
		owner.openingEnd();
		return;
	}
	InterfaceObjectConfigurable::clickPressed(cursorPosition);
}

void BattleWindow::tacticPhaseStarted(bool localController)
{
	auto menuBattle = widget<CIntObject>("menuBattle");
	auto console = widget<CIntObject>("console");
	auto menuTactics = widget<CIntObject>("menuTactics");
	auto tacticNext = widget<CIntObject>("tacticNext");
	auto tacticEnd = widget<CIntObject>("tacticEnd");

	menuBattle->disable();
	console->disable();
	if(ordersButton)
	{
		ordersButton->block(true);
		ordersButton->disable();
		setShortcutBlocked(EShortcut::BATTLE_OPEN_ORDERS, true);
	}

	if(localController)
	{
		menuTactics->enable();
		tacticNext->enable();
		tacticEnd->enable();
	}
	else
	{
		menuTactics->disable();
		tacticNext->disable();
		tacticEnd->disable();
	}

	redraw();
}

void BattleWindow::tacticPhaseEnded()
{
	auto menuBattle = widget<CIntObject>("menuBattle");
	auto console = widget<CIntObject>("console");
	auto menuTactics = widget<CIntObject>("menuTactics");
	auto tacticNext = widget<CIntObject>("tacticNext");
	auto tacticEnd = widget<CIntObject>("tacticEnd");

	menuBattle->enable();
	console->enable();
	if(ordersButton)
	{
		ordersButton->block(true);
		ordersButton->enable();
		setShortcutBlocked(EShortcut::BATTLE_OPEN_ORDERS, true);
	}

	menuTactics->disable();
	tacticNext->disable();
	tacticEnd->disable();

	redraw();
}

void BattleWindow::bOptionsf()
{
	if (owner.actionsController->heroSpellcastingModeActive())
		return;

	ENGINE->cursor().set(Cursor::Map::POINTER);

	ENGINE->windows().createAndPushWindow<SettingsMainWindow>(&owner);
}

void BattleWindow::bSurrenderf()
{
	if (owner.actionsController->heroSpellcastingModeActive())
		return;

	if(ownHeroLossEndsScenario())
	{
		owner.curInt->showInfoDialog(LIBRARY->generaltexth->translate("vcmi.battle.escapeImpossibleCritical"));
		return;
	}

	int cost = owner.getBattle()->battleGetSurrenderCost();
	if(cost >= 0)
	{
		MetaString surrenderMessage = MetaString::createFromTextID("core.genrltxt.32"); //%s states: "I will accept your surrender and grant you and your troops safe passage for the price of %d gold."
		const InfoAboutHero enemyHero = owner.getBattle()->battleGetEnemyHero();
		if(enemyHero.name.empty())
		{
			// army without a hero, e.g. neutral monsters - strongest of their remaining units speaks on their behalf
			auto enemyStacks = owner.getBattle()->battleGetStacks(CPlayerBattleCallback::ONLY_ENEMY);
			auto strongest = vstd::maxElementByFun(enemyStacks, [](const CStack * stack){ return stack->unitType()->getAIValue(); });

			if(strongest != enemyStacks.end())
				surrenderMessage.replaceNameSingular((*strongest)->unitType()->getId());
			else
				surrenderMessage.replaceRawString("");
		}
		else
			surrenderMessage.replaceRawString(enemyHero.name.toString(&GAME->translator()));

		surrenderMessage.replaceNumber(cost);
		owner.curInt->showYesNoDialog(surrenderMessage.toString(&GAME->translator()), [this](){ reallySurrender(); }, nullptr);
	}
}

bool BattleWindow::ownHeroLossEndsScenario() const
{
	const CGHeroInstance * ownHero = nullptr;
	if(owner.attackingHeroInstance && owner.attackingHeroInstance->tempOwner == owner.curInt->cb->getPlayerID())
		ownHero = owner.attackingHeroInstance;
	if(owner.defendingHeroInstance && owner.defendingHeroInstance->tempOwner == owner.curInt->cb->getPlayerID())
		ownHero = owner.defendingHeroInstance;

	if(ownHero && ownHero->isMissionCritical())
		return true;

	return owner.curInt->cb->howManyTowns() == 0 && owner.curInt->cb->howManyHeroes() == 1;
}

void BattleWindow::bFleef()
{
	if (owner.actionsController->heroSpellcastingModeActive())
		return;

	if(ownHeroLossEndsScenario())
	{
		owner.curInt->showInfoDialog(LIBRARY->generaltexth->translate("vcmi.battle.escapeImpossibleCritical"));
		return;
	}

	if ( owner.getBattle()->battleCanFlee() )
	{
		auto ony = std::bind(&BattleWindow::reallyFlee,this);
		owner.curInt->showYesNoDialog(LIBRARY->generaltexth->allTexts[28], ony, nullptr); //Are you sure you want to retreat?
	}
	else
	{
		std::vector<std::shared_ptr<CComponent>> comps;
		std::string heroNameTextID;
		//calculating fleeing hero's name
		if (owner.attackingHeroInstance)
			if (owner.attackingHeroInstance->tempOwner == owner.curInt->cb->getPlayerID())
				heroNameTextID = owner.attackingHeroInstance->getNameTextID();
		if (owner.defendingHeroInstance)
			if (owner.defendingHeroInstance->tempOwner == owner.curInt->cb->getPlayerID())
				heroNameTextID = owner.defendingHeroInstance->getNameTextID();
		//calculating text
		MetaString txt = MetaString::createFromTextID("core.genrltxt.340"); //The Shackles of War are present.  %s can not retreat!
		txt.replaceTextID(heroNameTextID);

		//printing message
		owner.curInt->showInfoDialog(txt.toString(&GAME->translator()), comps);
	}
}

void BattleWindow::reallyFlee()
{
	owner.giveCommand(EActionType::RETREAT);
	ENGINE->cursor().set(Cursor::Map::POINTER);
}

const CGTownInstance * BattleWindow::findTownWithMarketplace() const
{
	for(const CGTownInstance * town : owner.curInt->cb->getTownsInfo())
	{
		if(town->hasBuilt(BuildingID::MARKETPLACE))
			return town;
	}

	return nullptr;
}

bool BattleWindow::canOfferMarketplaceForSurrender() const
{
	// The feature can be granted either to the hero (e.g. artifact) or to the player
	// (e.g. global/player-wide config bonus). Accept either source.
	const CGHeroInstance * hero = owner.getBattle()->battleGetMyHero();
	return hero && hero->hasBonusOfType(BonusType::SURRENDER_MARKETPLACE_ACCESS);
}

void BattleWindow::offerMarketplaceForSurrender()
{
	const CGTownInstance * townWithMarket = findTownWithMarketplace();
	if(!townWithMarket)
	{
		owner.curInt->showInfoDialog(LIBRARY->generaltexth->allTexts[29]); //You don't have enough gold!
		return;
	}

	const CGHeroInstance * hero = owner.getBattle()->battleGetMyHero();
	const int goldBeforeMarketplace = owner.curInt->cb->getResourceAmount(EGameResID::GOLD);

	owner.curInt->showYesNoDialog(
		LIBRARY->generaltexth->translate("vcmi.battle.surrender.tryMarketplace"),
		[this, townWithMarket, hero, goldBeforeMarketplace]()
		{
			ENGINE->windows().createAndPushWindow<CMarketWindow>(
				townWithMarket,
				hero,
				[this, goldBeforeMarketplace]()
				{
					const bool soldResourcesForGold = owner.curInt->cb->getResourceAmount(EGameResID::GOLD) > goldBeforeMarketplace;
					reallySurrender(false, soldResourcesForGold);
				},
				EMarketMode::RESOURCE_RESOURCE,
				true,
				owner.curInt.get());
		},
		nullptr);
}

void BattleWindow::reallySurrender(bool allowMarketplaceOffer, bool marketplaceSaleFailed)
{
	if (owner.curInt->cb->getResourceAmount(EGameResID::GOLD) < owner.getBattle()->battleGetSurrenderCost())
	{
		if(allowMarketplaceOffer && canOfferMarketplaceForSurrender())
			offerMarketplaceForSurrender();
		else if(marketplaceSaleFailed)
			owner.curInt->showInfoDialog(LIBRARY->generaltexth->translate("vcmi.battle.surrender.marketplaceFailed"));
		else
			owner.curInt->showInfoDialog(LIBRARY->generaltexth->allTexts[29]); //You don't have enough gold!
	}
	else
	{
		owner.giveCommand(EActionType::SURRENDER);
		ENGINE->cursor().set(Cursor::Map::POINTER);
	}
}

void BattleWindow::clearUnitActionSelection()
{
	unitActionWindow->clearSelection();
}

void BattleWindow::setPossibleActions(const std::vector<PossiblePlayerBattleAction> & actions)
{
	unitActionWindow->setPossibleActions(actions);
}


void BattleWindow::bSpellf()
{
	if(CPlayerInterface::battleInt.get() != &owner || !owner.curInt || owner.curInt->isAutoFightOn || owner.isDeploymentPhase())
		return;
	openSpellbook();
}

void BattleWindow::bOrdersf()
{
	if(CPlayerInterface::battleInt.get() != &owner || !owner.curInt || owner.curInt->isAutoFightOn)
		return;
	if(!owner.getBattle()->battleUsesHeroCommands() || owner.actionsController->heroSpellcastingModeActive()
		|| !owner.makingTurn() || owner.isDeploymentPhase() || !owner.currentHero())
		return;
	owner.actionsController->cancelHeroOrderTargeting();
	ENGINE->windows().createAndPushWindow<BattleHeroActionWindow>(CPlayerInterface::battleInt);
}

void BattleWindow::openSpellbook()
{
	if(owner.actionsController->heroOrderTargetingModeActive())
		owner.actionsController->cancelHeroOrderTargeting();
	if (owner.actionsController->heroSpellcastingModeActive())
		return;

	if (!owner.makingTurn())
		return;

	auto myHero = owner.currentHero();
	if(!myHero)
		return;

	ENGINE->cursor().set(Cursor::Map::POINTER);

	ESpellCastProblem spellCastProblem = owner.getBattle()->battleCanCastSpell(myHero, spells::Mode::HERO);

	if(spellCastProblem == ESpellCastProblem::OK || spellCastProblem == ESpellCastProblem::CASTS_PER_TURN_LIMIT)
	{
		// The spellbook remains useful as a read-only reference after the hero has
		// spent this round's cast. SpellArea revalidates the selected spell before
		// entering target selection, so opening it never bypasses the cast limit.
		ENGINE->windows().createAndPushWindow<CSpellWindow>(myHero, owner.curInt.get());
	}
	else if (spellCastProblem == ESpellCastProblem::MAGIC_IS_BLOCKED)
	{
		//TODO: move to spell mechanics, add more information to spell cast problem
		//Handle Orb of Inhibition-like effects -> we want to display dialog with info, why casting is impossible
		auto blockingBonus = owner.currentHero()->getFirstBonus(Selector::type()(BonusType::BLOCK_ALL_MAGIC));
		if (!blockingBonus)
			return;

		if (blockingBonus->source == BonusSource::ARTIFACT)
		{
			const auto artID = blockingBonus->sid.as<ArtifactID>();

			//%s wields the %s, an ancient artifact which creates a pocket dead to all magic.
			MetaString message = MetaString::createFromTextID("core.genrltxt.683");
			//If we have artifact, put name of our hero. Otherwise assume it's the enemy.
			//TODO check who *really* is source of bonus
			if(myHero->hasArt(artID, true))
				message.replaceTextID(myHero->getNameTextID());
			else
				message.replaceRawString(owner.enemyHero().name.toString(&GAME->translator()));
			message.replaceName(artID);

			GAME->interface()->showInfoDialog(message.toString(&GAME->translator()));
		}
		else if(blockingBonus->source == BonusSource::OBJECT_TYPE)
		{
			if(blockingBonus->sid.as<MapObjectID>() == Obj::GARRISON || blockingBonus->sid.as<MapObjectID>() == Obj::GARRISON2)
				GAME->interface()->showInfoDialog(LIBRARY->generaltexth->allTexts[684]);
		}
	}
	else
	{
		logGlobal->warn("Unexpected problem with readiness to cast spell");
	}
}

void BattleWindow::bWaitf()
{
	if (owner.actionsController->heroSpellcastingModeActive())
		return;

	if (owner.stacksController->getActiveStack() != nullptr)
		owner.giveCommand(EActionType::WAIT);
}

void BattleWindow::bDefencef()
{
	if (owner.actionsController->heroSpellcastingModeActive())
		return;

	if (owner.stacksController->getActiveStack() != nullptr)
		owner.giveCommand(EActionType::DEFEND);
}

void BattleWindow::bConsoleUpf()
{
	if (owner.actionsController->heroSpellcastingModeActive())
		return;

	console->scrollUp();
}

void BattleWindow::bConsoleDownf()
{
	if (owner.actionsController->heroSpellcastingModeActive())
		return;

	console->scrollDown();
}

void BattleWindow::bTacticNextStack()
{
	owner.tacticNextStack(nullptr);
}

void BattleWindow::bTacticPhaseEnd()
{
	owner.tacticPhaseEnd();
}

void BattleWindow::blockUI(bool on)
{
	bool canCastSpells = false;
	auto hero = owner.getBattle()->battleGetMyHero();

	if(hero)
	{
		ESpellCastProblem spellcastingProblem = owner.getBattle()->battleCanCastSpell(hero, spells::Mode::HERO);

		//if magic is blocked, we leave button active, so the message can be displayed after button click
		canCastSpells = spellcastingProblem == ESpellCastProblem::OK
			|| spellcastingProblem == ESpellCastProblem::MAGIC_IS_BLOCKED
			|| spellcastingProblem == ESpellCastProblem::CASTS_PER_TURN_LIMIT;
	}

	// Orders remain independently readable without a book/mana and after spending
	// the shared action. Each actual command still revalidates before submission.
	if(ordersButton)
	{
		const bool ordersBlocked = on || !owner.curInt || owner.curInt->isAutoFightOn
			|| owner.isDeploymentPhase() || !owner.currentHero() || owner.actionsController->heroSpellcastingModeActive();
		ordersButton->block(ordersBlocked);
		// Disabled issuance must not hide read-only help. Do not restore click/key events.
		ordersButton->addUsedEvents(SHOW_POPUP);
		setShortcutBlocked(EShortcut::BATTLE_OPEN_ORDERS, ordersBlocked);
	}

	const auto * activeStack = owner.stacksController->getActiveStack();
	bool canWait = activeStack && !activeStack->waitedThisTurn && !activeStack->hasMovedThisActivation();
	const auto continuation = creatureContinuationUI::read(*owner.getBattle(), activeStack);
	const bool continuationPending = continuation.pending();
	const bool deploymentPhase = owner.isDeploymentPhase();
	const bool localTacticsMode = owner.isInTacticsMode();

	setShortcutBlocked(EShortcut::GLOBAL_OPTIONS, on);
	setShortcutBlocked(EShortcut::BATTLE_OPEN_ACTIVE_UNIT, on);
	setShortcutBlocked(EShortcut::BATTLE_OPEN_HOVERED_UNIT, on);
	setShortcutBlocked(EShortcut::BATTLE_RETREAT, on || deploymentPhase || !owner.getBattle()->battleCanFlee());
	setShortcutBlocked(EShortcut::BATTLE_SURRENDER, on || deploymentPhase || owner.getBattle()->battleGetSurrenderCost() < 0);
	setShortcutBlocked(EShortcut::BATTLE_CAST_SPELL, on || deploymentPhase || !canCastSpells);
	setShortcutBlocked(EShortcut::BATTLE_WAIT, on || deploymentPhase || !canWait || continuationPending);
	setShortcutBlocked(EShortcut::BATTLE_DEFEND, on || deploymentPhase);
	const bool autoCombatShortcutDisabled = settings["battle"]["endWithAutocombat"].Bool() && onlyOnePlayerHuman;
	setShortcutBlocked(EShortcut::BATTLE_AUTOCOMBAT, deploymentPhase
		|| (autoCombatShortcutDisabled ? on || owner.actionsController->heroSpellcastingModeActive()
			: owner.actionsController->heroSpellcastingModeActive()));
	setShortcutBlocked(EShortcut::BATTLE_END_WITH_AUTOCOMBAT,
		on || deploymentPhase || !onlyOnePlayerHuman || owner.actionsController->heroSpellcastingModeActive());
	setShortcutBlocked(EShortcut::BATTLE_TACTICS_END, on || !localTacticsMode);
	setShortcutBlocked(EShortcut::BATTLE_TACTICS_NEXT, on || !localTacticsMode);
	setShortcutBlocked(EShortcut::BATTLE_CONSOLE_DOWN, on && !localTacticsMode);
	setShortcutBlocked(EShortcut::BATTLE_CONSOLE_UP, on && !localTacticsMode);
	updateBattleTargetSelectionControls();

	quickSpellWindow->setInputEnabled(!on && !deploymentPhase);
	unitActionWindow->setInputEnabled(!on && !deploymentPhase);
	updateDoubleCastCue(); // A new activation closes the follow-up offer.
}

void BattleWindow::updateBattleTargetSelectionControls()
{
	const bool active = owner.actionsController && owner.actionsController->repeatedPlacementModeActive();
	const bool ready = active && owner.actionsController->repeatedPlacementReady();
	const bool canUndo = active && !owner.actionsController->getRepeatedPlacementSelectedHexes().empty();
	const bool vengefulVinesActive = owner.actionsController
		&& owner.actionsController->vengefulVinesTargetSelectionModeActive();
	const bool vengefulVinesCanUndo = vengefulVinesActive
		&& !owner.actionsController->getVengefulVinesSelectedHexes().empty();
	const bool stormActive = owner.actionsController
		&& owner.actionsController->stormOfDaggersTargetSelectionModeActive();
	const bool stormCanConfirm = stormActive
		&& !owner.actionsController->stormOfDaggersSelectedTargetIds().empty();
	const bool stormCanUndo = stormCanConfirm;
	const bool soulChainActive = owner.actionsController
		&& owner.actionsController->soulChainTargetSelectionModeActive();
	const bool soulChainCanConfirm = soulChainActive
		&& !owner.actionsController->soulChainSelectedTargetIds().empty();
	const bool soulChainCanUndo = soulChainCanConfirm;
	const auto * activeStack = owner.stacksController->getActiveStack();
	const auto continuation = creatureContinuationUI::read(*owner.getBattle(), activeStack);
	const bool continuationPending = continuation.pending();
	setShortcutBlocked(EShortcut::GLOBAL_ACCEPT,
		!ready && !stormCanConfirm && !soulChainCanConfirm);
	setShortcutBlocked(EShortcut::GLOBAL_BACKSPACE,
		!canUndo && !vengefulVinesCanUndo && !stormCanUndo && !soulChainCanUndo
			&& !(owner.actionsController && owner.actionsController->realityWarpTargetSelectionModeActive()));
	const bool movedThisAct = activeStack && activeStack->hasMovedThisActivation();
	widget<CButton>("wait")->setEnabled(!continuationPending && !movedThisAct
		&& !active && !vengefulVinesActive && !stormActive && !soulChainActive);
	const auto * overwatchStack = owner.stacksController->getActiveStack();
	if(overwatchStack && overwatchStack->isShooter()
		&& newHorizonsBattlecraft::hasOverwatch(owner.getBattle()->battleGetOwnerHero(overwatchStack)))
		widget<CButton>("wait")->setHelp(CButton::tooltip("Wait / Overwatch",
			"Wait arms one 50%-damage ranged reaction against the first legal enemy voluntarily entering range "
			+ std::to_string(newHorizonsBattlecraft::overwatchRange(overwatchStack))
			+ " before the delayed activation. Uses one shot; once per round."));
	else
		widget<CButton>("wait")->setHelp(CButton::tooltipLocalized("core.help.386"));
	sylvanAmbushWaitButton::refresh(*widget<CButton>("wait"), ambushWaitArtShown, *owner.getBattle(), activeStack);
	auto defendButton = widget<CButton>("defence");
	const bool showHoldingArt = !continuationPending && activeStack && !movedThisAct;
	if(showHoldingArt != holdingDefendArtShown)
	{
		defendButton->setImage(AnimationPath::builtin(showHoldingArt ? "NH_holding_button" : "icm007"));
		holdingDefendArtShown = showHoldingArt;
	}
	if(continuationPending)
		defendButton->setHelp(CButton::tooltip(
			creatureContinuationUI::closeTitle(continuation, &GAME->translator()),
			creatureContinuationUI::closeHelp(continuation, &GAME->translator())));
	else if(movedThisAct)
		defendButton->setHelp(CButton::tooltip("Defend",
			"End this activation in basic Defend (+20% Defense, min +1) until this unit's next activation."));
	else
		defendButton->setHelp(CButton::tooltip("Hold",
			"Defend without moving: this unit holds its ground (+20% Defense, min +1, and its Holding bonuses) until its next activation."));
	if(battleTargetSelectionPanel)
		battleTargetSelectionPanel->update();
}

void BattleWindow::bOpenActiveUnit()
{
	const auto * unit = owner.stacksController->getActiveStack();

	if (unit)
		ENGINE->windows().createAndPushWindow<CStackWindow>(unit, false);
}

void BattleWindow::bOpenHoveredUnit()
{
	const auto units = owner.stacksController->getHoveredStacksUnitIds();

	if (!units.empty())
	{
		const auto * unit = owner.getBattle()->battleGetStackByID(units[0]);
		if (unit)
			ENGINE->windows().createAndPushWindow<CStackWindow>(unit, false);
	}
}

std::optional<uint32_t> BattleWindow::getQueueHoveredUnitId()
{
	return queue->getHoveredUnitIdIfAny();
}

int BattleWindow::embeddedQueueHeight() const
{
	return queue && queue->embedded && settings["battle"]["showQueue"].Bool() ? queue->pos.h : 0;
}


void BattleWindow::showAll(Canvas & to)
{
	if(owner.curInt->cb->getMapHeader()->battleOnly)
		to.fillTexture(ENGINE->renderHandler().loadImage(ImagePath::builtin("DiBoxBck"), EImageBlitMode::OPAQUE));
	CIntObject::showAll(to);

	if (ENGINE->screenDimensions().x != 800 || ENGINE->screenDimensions().y !=600)
		to.drawBorder(Rect(pos.x-1, pos.y - (queue && queue->embedded ? 1 : 0), pos.w+2, pos.h+1 + (queue && queue->embedded ? 1 : 0)), Colors::BRIGHT_YELLOW);
}

void BattleWindow::show(Canvas & to)
{
	CIntObject::show(to);
	GAME->interface()->cingconsole->show(to);
}

void BattleWindow::onScreenResize()
{
	if(settings["battle"]["showQueue"].Bool())
	{
		hideQueue();
		showQueue();
	}
	if(settings["battle"]["enableQuickSpellPanel"].Bool())
	{
		hideStickyQuickSpellWindow();
		showStickyQuickSpellWindow();
	}
	if(settings["battle"]["stickyHeroInfoWindows"].Bool())
	{
		hideStickyHeroWindows();
		showStickyHeroWindows();
	}
	battleTargetSelectionPanel->reposition();
	moveChildForeground(battleTargetSelectionPanel.get());
}

void BattleWindow::close()
{
	if(!ENGINE->windows().isTopWindow(this))
		logGlobal->error("Only top interface must be closed");
	ENGINE->windows().popWindows(1);
}

bool BattleWindow::hasSpaceForQuickActions() const
{
	constexpr int widthWithQuickActions = 800 + 50*2;

	return ENGINE->screenDimensions().x >= widthWithQuickActions;
}

bool BattleWindow::placeInfoWindowsOutside() const
{
	constexpr int widthWithQuickActions = 800 + 50*2 + 75*2;
	constexpr int widthBaseWindow = 800 + 75*2;

	const bool enoughWidth = quickActionsPanelActive()
		? ENGINE->screenDimensions().x >= widthWithQuickActions
		: ENGINE->screenDimensions().x >= widthBaseWindow;

	// The hero and stack panels share one layout. If the complete outside column would not fit on the
	// screen, use the compact overlay layout rather than hiding the bottom of the stack readout.
	return enoughWidth && outsideColumnHeight() <= ENGINE->screenDimensions().y;
}

/// The higher of the two columns beside the battle: timers, hero panel with its status, stack panel.
int BattleWindow::outsideColumnHeight() const
{
	int timerOffset = 0;
	const auto & turnTimers = GAME->interface()->cb->getStartInfo()->turnTimerInfo;
	if(turnTimers.battleTimer != 0 || turnTimers.unitTimer != 0)
	{
		const int bigFontHeight = static_cast<int>(ENGINE->renderHandler().loadFont(FONT_BIG)->getLineHeight());
		timerOffset = 6 + bigFontHeight - 4;
		if(turnTimers.battleTimer != 0)
			timerOffset += bigFontHeight;
		if(!turnTimers.accumulatingUnitTimer && turnTimers.unitTimer != 0)
			timerOffset += bigFontHeight;
		timerOffset += outsideTimerGap;
	}

	const int attackerOffset = attackerHeroWindow
		? HeroInfoPanelLayout::effectAreaTop + heroBattleStatusHeight(BattleSide::ATTACKER) + 3 : 0;
	const int defenderOffset = defenderHeroWindow
		? HeroInfoPanelLayout::effectAreaTop + heroBattleStatusHeight(BattleSide::DEFENDER) + 3 : 0;
	return timerOffset + std::max(attackerOffset, defenderOffset) + outsideStackInfoPanelExtent;
}

/// Level with the battle window, or as much higher as the column needs.
int BattleWindow::outsideColumnTop() const
{
	return std::max(0, std::min(pos.y - 1, ENGINE->screenDimensions().y - outsideColumnHeight()));
}

bool BattleWindow::quickActionsPanelActive() const
{
	return unitActionWindow->isActive();
}
