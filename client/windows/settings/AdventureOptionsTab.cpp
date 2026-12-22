/*
 * AdventureOptionsTab.cpp, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#include "StdInc.h"

#include "AdventureOptionsTab.h"
#include "KeyBindingsWindow.h"

#include "../../GameEngine.h"
#include "../../GameInstance.h"
#include "../../CPlayerInterface.h"
#include "../../PlayerLocalState.h"
#include "events/InputHandler.h"
#include "../../gui/WindowHandler.h"
#include "../../widgets/Buttons.h"
#include "../../widgets/Images.h"
#include "../../widgets/TextControls.h"

#include "../../../lib/CConfigHandler.h"
#include "../../../lib/callback/CCallback.h"
#include "../../../lib/filesystem/ResourcePath.h"
#include "../../../lib/mapObjects/EstatesStewardship.h"

static void setBoolSetting(std::string group, std::string field, bool value)
{
	Settings fullscreen = settings.write[group][field];
	fullscreen->Bool() = value;
}

static void setIntSetting(std::string group, std::string field, int value)
{
	Settings entry = settings.write[group][field];
	entry->Float() = value;
}

static void setTownJurisdictionVisible(bool value)
{
	setBoolSetting("adventure", "showTownJurisdiction", value);
	ENGINE->windows().totalRedraw();
}

static void initializeAdventureWidgets(
	const std::function<std::shared_ptr<CToggleGroup>(const std::string &)> & findGroup,
	const std::function<std::shared_ptr<CToggleButton>(const std::string &)> & findCheckbox)
{
	std::shared_ptr<CToggleGroup> playerHeroSpeedToggle = findGroup("heroMovementSpeedPicker");
	playerHeroSpeedToggle->setSelected(static_cast<int>(settings["adventure"]["heroMoveTime"].Float()));

	std::shared_ptr<CToggleGroup> enemyHeroSpeedToggle = findGroup("enemyMovementSpeedPicker");
	enemyHeroSpeedToggle->setSelected(static_cast<int>(settings["adventure"]["enemyMoveTime"].Float()));

	std::shared_ptr<CToggleGroup> mapScrollSpeedToggle = findGroup("mapScrollSpeedPicker");
	mapScrollSpeedToggle->setSelected(static_cast<int>(settings["adventure"]["scrollSpeedPixels"].Float()));

	std::shared_ptr<CToggleButton> heroReminderCheckbox = findCheckbox("heroReminderCheckbox");
	heroReminderCheckbox->setSelected(settings["adventure"]["heroReminder"].Bool());

	if(auto stewardReminderCheckbox = findCheckbox("stewardReminderCheckbox"))
		stewardReminderCheckbox->setSelected(settings["adventure"]["stewardReminder"].Bool());
	if(auto showTownJurisdictionCheckbox = findCheckbox("showTownJurisdictionCheckbox"))
	{
		showTownJurisdictionCheckbox->setSelected(settings["adventure"]["showTownJurisdiction"].Bool());
		// A match without Governors has no jurisdictions to show.
		if(GAME->interface() && GAME->interface()->cb && !GAME->interface()->cb->areGovernorsEnabled())
			showTownJurisdictionCheckbox->block(true);
	}

	std::shared_ptr<CToggleButton> quickCombatCheckbox = findCheckbox("quickCombatCheckbox");
	quickCombatCheckbox->setSelected(settings["adventure"]["quickCombat"].Bool());

	std::shared_ptr<CToggleButton> askBeforeNeutralFightCheckbox = findCheckbox("askBeforeNeutralFightCheckbox");
	askBeforeNeutralFightCheckbox->setSelected(settings["adventure"]["askBeforeNeutralFight"].Bool());

	std::shared_ptr<CToggleButton> numericQuantitiesCheckbox = findCheckbox("numericQuantitiesCheckbox");
	numericQuantitiesCheckbox->setSelected(settings["gameTweaks"]["numericCreaturesQuantities"].Bool());

	std::shared_ptr<CToggleButton> forceMovementInfoCheckbox = findCheckbox("forceMovementInfoCheckbox");
	forceMovementInfoCheckbox->setSelected(settings["gameTweaks"]["forceMovementInfo"].Bool());

	std::shared_ptr<CToggleButton> showGridCheckbox = findCheckbox("showGridCheckbox");
	showGridCheckbox->setSelected(settings["gameTweaks"]["showGrid"].Bool());

	std::shared_ptr<CToggleButton> infoBarPickCheckbox = findCheckbox("infoBarPickCheckbox");
	infoBarPickCheckbox->setSelected(settings["gameTweaks"]["infoBarPick"].Bool());

	std::shared_ptr<CToggleButton> borderScrollCheckbox = findCheckbox("borderScrollCheckbox");
	borderScrollCheckbox->setSelected(settings["adventure"]["borderScroll"].Bool());

	std::shared_ptr<CToggleButton> infoBarCreatureManagementCheckbox = findCheckbox("infoBarCreatureManagementCheckbox");
	infoBarCreatureManagementCheckbox->setSelected(settings["gameTweaks"]["infoBarCreatureManagement"].Bool());

	std::shared_ptr<CToggleButton> leftButtonDragCheckbox = findCheckbox("leftButtonDragCheckbox");
	if (leftButtonDragCheckbox)
		leftButtonDragCheckbox->setSelected(settings["adventure"]["leftButtonDrag"].Bool());

	std::shared_ptr<CToggleButton> rightButtonDragCheckbox = findCheckbox("rightButtonDragCheckbox");
	if (rightButtonDragCheckbox)
		rightButtonDragCheckbox->setSelected(settings["adventure"]["rightButtonDrag"].Bool());

	std::shared_ptr<CToggleButton> smoothDraggingCheckbox = findCheckbox("smoothDraggingCheckbox");
	if (smoothDraggingCheckbox)
		smoothDraggingCheckbox->setSelected(settings["adventure"]["smoothDragging"].Bool());

	std::shared_ptr<CToggleButton> skipAdventureMapAnimationsCheckbox = findCheckbox("skipAdventureMapAnimationsCheckbox");
	skipAdventureMapAnimationsCheckbox->setSelected(settings["gameTweaks"]["skipAdventureMapAnimations"].Bool());

	std::shared_ptr<CToggleButton> hideBackgroundCheckbox = findCheckbox("hideBackgroundCheckbox");
	hideBackgroundCheckbox->setSelected(settings["adventure"]["hideBackground"].Bool());

	std::shared_ptr<CToggleButton> minimapShowHeroesCheckbox = findCheckbox("minimapShowHeroesCheckbox");
	minimapShowHeroesCheckbox->setSelected(settings["adventure"]["minimapShowHeroes"].Bool());

	std::shared_ptr<CToggleButton> showMovePathCheckbox = findCheckbox("showMovePathCheckbox");
	showMovePathCheckbox->setSelected(settings["adventure"]["showMovePath"].Bool());

	std::shared_ptr<CToggleButton> replayShowBattlesCheckbox = findCheckbox("replayShowBattlesCheckbox");
	replayShowBattlesCheckbox->setSelected(settings["adventure"]["replayShowBattles"].Bool());
}

AdventureOptionsTab::AdventureOptionsTab()
		: InterfaceObjectConfigurable()
{
	OBJECT_CONSTRUCTION;
	setRedrawParent(true);

	addConditional("touchscreen", ENGINE->input().inputModeUsesGestures());
	addConditional("keyboardMouse", ENGINE->input().getCurrentInputMode() == InputMode::KEYBOARD_AND_MOUSE);
	addConditional("controller", ENGINE->input().getCurrentInputMode() == InputMode::CONTROLLER);
#ifdef VCMI_MOBILE
	addConditional("mobile", true);
	addConditional("desktop", false);
#else
	addConditional("mobile", false);
	addConditional("desktop", true);
#endif

	// A match whose stewards are governor-only has no steward reminder without Governors.
	addConditional("stewards", !GAME->interface() || !GAME->interface()->cb
		|| newHorizonsEstates::stewardsAvailable(*GAME->interface()->cb));
	const JsonNode config(JsonPath::builtin("config/widgets/settings/adventureOptionsTab.json"));
	addCallback("playerHeroSpeedChanged", [this](int value)
	{
		auto targetLabel = widget<CLabel>("heroSpeedValueLabel");
		if (targetLabel)
		{
			if (value <= 0)
			{
				targetLabel->setText("-");
			}
			else
			{
				int valuePercentage = 100 * 100 / value;
				targetLabel->setText(std::to_string(valuePercentage) + "%");
			}
		}
		setIntSetting("adventure", "heroMoveTime", value);
	});
	addCallback("enemyHeroSpeedChanged", [this](int value)
	{
		auto targetLabel = widget<CLabel>("enemySpeedValueLabel");

		if (targetLabel)
		{
			if (value <= 0)
			{
				targetLabel->setText("-");
			}
			else
			{
				int valuePercentage = 100 * 100 / value;
				targetLabel->setText(std::to_string(valuePercentage) + "%");
			}
		}
		setIntSetting("adventure", "enemyMoveTime", value);
	});
	addCallback("mapScrollSpeedChanged", [this](int value)
	{
		auto targetLabel = widget<CLabel>("mapScrollingValueLabel");
		int valuePercentage = 100 * value / 1200; // H3 max value is "1200", displaying it to be 100%
		if (targetLabel)
			targetLabel->setText(std::to_string(valuePercentage) + "%");

		return setIntSetting("adventure", "scrollSpeedPixels", value);
	});
	addCallback("heroReminderChanged", [](bool value)
	{
		return setBoolSetting("adventure", "heroReminder", value);
	});
	addCallback("stewardReminderChanged", [](bool value)
	{
		return setBoolSetting("adventure", "stewardReminder", value);
	});
	addCallback("showTownJurisdictionChanged", setTownJurisdictionVisible);
	addCallback("quickCombatChanged", [](bool value)
	{
		return setBoolSetting("adventure", "quickCombat", value);
	});
	//settings that do not belong to base game:
	addCallback("askBeforeNeutralFightChanged", [](bool value)
	{
		return setBoolSetting("adventure", "askBeforeNeutralFight", value);
	});
	addCallback("numericQuantitiesChanged", [](bool value)
	{
		return setBoolSetting("gameTweaks", "numericCreaturesQuantities", value);
	});
	addCallback("forceMovementInfoChanged", [](bool value)
	{
		return setBoolSetting("gameTweaks", "forceMovementInfo", value);
	});
	addCallback("showGridChanged", [](bool value)
	{
		return setBoolSetting("gameTweaks", "showGrid", value);
	});
	addCallback("infoBarPickChanged", [](bool value)
	{
		return setBoolSetting("gameTweaks", "infoBarPick", value);
	});
	addCallback("borderScrollChanged", [](bool value)
	{
		return setBoolSetting("adventure", "borderScroll", value);
	});
	addCallback("infoBarCreatureManagementChanged", [](bool value)
	{
		return setBoolSetting("gameTweaks", "infoBarCreatureManagement", value);
	});
	addCallback("leftButtonDragChanged", [](bool value)
	{
		return setBoolSetting("adventure", "leftButtonDrag", value);
	});
	addCallback("rightButtonDragChanged", [](bool value)
	{
		return setBoolSetting("adventure", "rightButtonDrag", value);
	});
	addCallback("smoothDraggingChanged", [](bool value)
	{
		return setBoolSetting("adventure", "smoothDragging", value);
	});
	addCallback("skipAdventureMapAnimationsChanged", [](bool value)
	{
		return setBoolSetting("gameTweaks", "skipAdventureMapAnimations", value);
	});
	addCallback("hideBackgroundChanged", [](bool value)
	{
		return setBoolSetting("adventure", "hideBackground", value);
	});
	addCallback("minimapShowHeroesChanged", [](bool value)
	{
		setBoolSetting("adventure", "minimapShowHeroes", value);
		ENGINE->windows().totalRedraw();
	});
	addCallback("replayShowBattlesChanged", [](bool value)
	{
		setBoolSetting("adventure", "replayShowBattles", value);
	});

	addCallback("showMovePathChanged", [](bool value)
	{
		setBoolSetting("adventure", "showMovePath", value);
		if (GAME->interface()->makingTurn && GAME->interface()->localState->getCurrentHero())
			GAME->interface()->localState->erasePath(GAME->interface()->localState->getCurrentHero());
		ENGINE->windows().totalRedraw();
	});
	addCallback("openShortcutMenu", [](int dummyValue)
	{
		ENGINE->windows().createAndPushWindow<KeyBindingsWindow>();
	});
	build(config);

	initializeAdventureWidgets(
		[this](const std::string & name) { return widget<CToggleGroup>(name); },
		[this](const std::string & name) { return widget<CToggleButton>(name); });
}
