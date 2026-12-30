/*
 * UnitActionPanel.cpp, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#include "StdInc.h"
#include "UnitActionPanel.h"

#include "BattleInterface.h"
#include "BattleActionsController.h"
#include "BattleStacksController.h"

#include "../GameEngine.h"
#include "events/InputHandler.h"
#include "../gui/WindowHandler.h"
#include "../widgets/Buttons.h"
#include "../widgets/GraphicalPrimitiveCanvas.h"
#include "../widgets/Images.h"
#include "../widgets/TextControls.h"
#include "../windows/CSpellWindow.h"
#include "../windows/GUIClasses.h"

#include "../../lib/CConfigHandler.h"
#include "../../lib/CStack.h"
#include "../../lib/GameLibrary.h"
#include "../../lib/battle/CPlayerBattleCallback.h"
#include "../../lib/battle/EnchantedAttack.h"
#include "../../lib/battle/IBattleState.h"
#include "../../lib/filesystem/Filesystem.h"
#include "../../lib/battle/NewHorizonsDemonicGating.h"
#include "../../lib/battle/NewHorizonsArchery.h"
#include "../../lib/json/JsonUtils.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/spells/CSpell.h"
#include "../GameInstance.h"

UnitActionPanel::UnitActionPanel(BattleInterface & owner)
	: CIntObject(0)
	, owner(owner)
{
	OBJECT_CONSTRUCTION;

	addUsedEvents(LCLICK | SHOW_POPUP | MOVE);

	pos = Rect(0, 0, 52, 600);
	background = std::make_shared<CFilledTexture>(ImagePath::builtin("DIBOXBCK"), pos);
	rect = std::make_shared<TransparentFilledRectangle>(Rect(0, 0, pos.w + 1, pos.h + 1), ColorRGBA(0, 0, 0, 0), ColorRGBA(241, 216, 120, 255));
}

void UnitActionPanel::clearSelection()
{
	for(const auto & button : buttons)
		button->setSelectedSilent(false);
	markChosenEnchantment();
}

void UnitActionPanel::restoreAllActions()
{
	owner.actionsController->resetCurrentStackPossibleActions();
}

void UnitActionPanel::setActions(int buttonIndex, const std::vector<PossiblePlayerBattleAction> & filteredActions)
{
	for (const auto & button : buttons)
		if (button != buttons.at(buttonIndex))
			button->setSelectedSilent(false);

	const auto & pressed = buttons.at(buttonIndex);
	const auto kind = filteredActions.front().get();
	if(pressed == enchantedAttackButton || pressed == enchantedShotButton)
		owner.actionsController->setEnchantedAttacks(true);
	else if(kind == PossiblePlayerBattleAction::SHOOT || kind == PossiblePlayerBattleAction::ATTACK
		|| kind == PossiblePlayerBattleAction::WALK_AND_ATTACK || kind == PossiblePlayerBattleAction::ATTACK_AND_RETURN
		|| kind == PossiblePlayerBattleAction::LONG_WEAPON_ATTACK)
		owner.actionsController->setEnchantedAttacks(false);

	if(filteredActions.front().get() == PossiblePlayerBattleAction::DEMONIC_GATE)
	{
		const auto * active = owner.stacksController->getActiveStack();
		const auto * hero = active ? owner.getBattle()->battleGetFightingHero(active->unitSide()) : nullptr;
		if(!active || !hero)
			return;
		if(newHorizonsDemonicGating::usesTemporaryGating(hero))
		{
			if(newHorizonsDemonicGating::eligibleOriginalStack(*owner.getBattle(), *active, active->unitSide()))
				owner.actionsController->selectDemonicGatingCreature(active->creatureId());
			return;
		}
		const int rank = hero->getPerkSkillRank("new-horizons:demonicGating");
		std::vector<CreatureID> creatures;
		std::vector<std::string> entries;
		for(const auto & [creature, count] : owner.getBattle()->getBattle()->getDemonicReserve(active->unitSide()))
		{
			const auto category = owner.getBattle()->battleGetCreatureCategory(creature);
			if(count <= 0 || !category || static_cast<int>(category->category) >= rank)
				continue;
			creatures.push_back(creature);
			entries.push_back((count == 1 ? creature.toCreature()->getNameSingularTranslated()
				: creature.toCreature()->getNamePluralTranslated()) + "  " + std::to_string(count));
		}
		if(entries.empty())
			return;
		ENGINE->windows().pushWindow(std::make_shared<CObjectListWindow>(entries, nullptr,
			"Demonic Reserve", "Choose the stack that will enter through the Gate.",
			[this, creatures](const int index)
			{
				if(index >= 0 && static_cast<size_t>(index) < creatures.size())
					owner.actionsController->selectDemonicGatingCreature(creatures[index]);
			}));
		return;
	}
	owner.actionsController->setPriorityActions(filteredActions);
	if (filteredActions.front().spellcast())
		owner.actionsController->enterCreatureCastingMode();
	owner.actionsController->setPriorityActions(filteredActions);
}

void UnitActionPanel::testAndAddAction(const std::vector<PossiblePlayerBattleAction> & allActions, const std::vector<PossiblePlayerBattleAction::Actions> & actionFilter, const ImagePath & iconPath, const std::string & descriptionTextID)
{
	std::vector<PossiblePlayerBattleAction> filteredActions;

	for (const auto & action : allActions)
		if (vstd::contains(actionFilter, action.get()))
			filteredActions.push_back(action);

	if (filteredActions.empty())
		return;

	int index = buttons.size();

	const auto & callback = [this, filteredActions, index](bool isSelected){ if (isSelected) setActions(index, filteredActions); else restoreAllActions(); };

	MetaString tooltip;
	if(descriptionTextID == "new-horizons.battle.action.skirmisher")
		tooltip.appendRawString("Skirmisher: choose an enemy, then choose where to move and fire.");
	else
		tooltip.appendTextID(descriptionTextID);

	auto button = std::make_shared<CToggleButton>(Point(2, 7 + 50 * index), AnimationPath::builtin("battleUnitAction"), CButton::tooltip(tooltip.toString(&GAME->translator())), callback);
	button->setOverlay(std::make_shared<CPicture>(iconPath));
	button->setHighlightedBorderColor(Colors::WHITE);
	button->setAllowDeselection(true);
	buttons.push_back(button);
}

void UnitActionPanel::markChosenEnchantment()
{
	if(!owner.actionsController || owner.actionsController->chosenEnchantment() == 0)
		return;
	if(const auto & button = enchantedShotButton ? enchantedShotButton : enchantedAttackButton)
		button->setSelectedSilent(true);
}

void UnitActionPanel::addEnchantedAction(const std::vector<PossiblePlayerBattleAction> & allActions, const std::vector<PossiblePlayerBattleAction::Actions> & actionFilter,
	const ImagePath & iconPath, const ImagePath & plainIconPath, const std::string & descriptionTextID, std::shared_ptr<CToggleButton> & button)
{
	button.reset();
	const auto * active = owner.stacksController->getActiveStack();
	const int percent = active && !owner.isInTacticsMode() ? enchantedAttack::damagePercent(*owner.getBattle(), active) : 0;
	std::vector<PossiblePlayerBattleAction> filteredActions;
	for(const auto & action : allActions)
		if(vstd::contains(actionFilter, action.get()))
			filteredActions.push_back(action);
	if(percent == 0 || filteredActions.empty())
		return;

	const int index = buttons.size();
	const auto & callback = [this, filteredActions, index](bool isSelected)
	{
		if(isSelected)
			return setActions(index, filteredActions);
		owner.actionsController->setEnchantedAttacks(false);
		restoreAllActions();
	};
	std::string hover = GAME->translator().translate(descriptionTextID);
	boost::replace_all(hover, "%damage%", std::to_string(percent));
	boost::replace_all(hover, "%mana%", std::to_string(enchantedAttack::manaCost(*active)));

	const bool painted = CResourceHandler::get()->existsResource(iconPath.addPrefix("SPRITES/")) || CResourceHandler::get()->existsResource(iconPath.addPrefix("DATA/"));
	button = std::make_shared<CToggleButton>(Point(2, 7 + 50 * index), AnimationPath::builtin("battleUnitAction"), CButton::tooltip(hover), callback);
	button->setOverlay(std::make_shared<CPicture>(painted ? iconPath : plainIconPath));
	button->setHighlightedBorderColor(Colors::WHITE);
	button->setAllowDeselection(true);
	buttons.push_back(button);
}

void UnitActionPanel::testAndAddSpell(const std::vector<PossiblePlayerBattleAction> & allActions, const SpellID & spellFilter)
{
	std::vector<PossiblePlayerBattleAction> filteredActions;

	for (const auto & action : allActions)
		if (action.spellcast() && action.spell() == spellFilter)
			filteredActions.push_back(action);

	if (filteredActions.empty())
		return;

	int index = buttons.size();
	const auto & callback = [this, filteredActions, index](bool isSelected){ if (isSelected) setActions(index, filteredActions); else restoreAllActions();};

	MetaString tooltip;
	tooltip.appendTextID("core.genrltxt.26");
	tooltip.replaceName(spellFilter);

	std::string hoverText = tooltip.toString(&GAME->translator());
	std::string description = spellFilter.toSpell()->getDescriptionTranslated(0);


	auto button = std::make_shared<CToggleButton>(Point(2, 7 + 50 * index), AnimationPath::builtin("battleUnitAction"), CButton::tooltip(hoverText, description), callback);
	button->setOverlay(std::make_shared<CAnimImage>(AnimationPath::builtin("spellint"), spellFilter.getNum() + 1));
	button->setHighlightedBorderColor(Colors::WHITE);
	buttons.push_back(button);
}

void UnitActionPanel::setPossibleActions(const std::vector<PossiblePlayerBattleAction> & newActions)
{
	OBJECT_CONSTRUCTION;

	buttons.clear();

	static const std::vector actionsMove = { PossiblePlayerBattleAction::MOVE_STACK };
	static const std::vector actionsInfo = { PossiblePlayerBattleAction::CREATURE_INFO, PossiblePlayerBattleAction::HERO_INFO };
	static const std::vector actionsShoot = { PossiblePlayerBattleAction::SHOOT };
	static const std::vector actionsGenie = { PossiblePlayerBattleAction::RANDOM_GENIE_SPELL };
	static const std::vector actionsAttack = { PossiblePlayerBattleAction::ATTACK, PossiblePlayerBattleAction::WALK_AND_ATTACK };
	static const std::vector actionsEnchantedAttack = { PossiblePlayerBattleAction::ATTACK, PossiblePlayerBattleAction::WALK_AND_ATTACK,
		PossiblePlayerBattleAction::ATTACK_AND_RETURN, PossiblePlayerBattleAction::LONG_WEAPON_ATTACK };
	static const std::vector actionsReturn = { PossiblePlayerBattleAction::ATTACK_AND_RETURN };
	static const std::vector actionsAttackLongWeapon = { PossiblePlayerBattleAction::LONG_WEAPON_ATTACK };
	static const std::vector actionsGate = { PossiblePlayerBattleAction::DEMONIC_GATE };

	testAndAddAction(newActions, actionsMove, ImagePath::builtin("battle/actionMove"), "vcmi.battle.action.move");
	testAndAddAction(newActions, actionsReturn, ImagePath::builtin("battle/actionReturn"), "vcmi.battle.action.return");
	testAndAddAction(newActions, actionsAttack, ImagePath::builtin("battle/actionAttack"), "vcmi.battle.action.attack");
	addEnchantedAction(newActions, actionsEnchantedAttack, ImagePath::builtin("battle/NH_actionEnchantedAttack"), ImagePath::builtin("battle/actionAttack"),
		"new-horizons.battle.action.enchantedAttack", enchantedAttackButton);
	testAndAddAction(newActions, actionsShoot, ImagePath::builtin("battle/actionShoot"), "vcmi.battle.action.shoot");
	addEnchantedAction(newActions, actionsShoot, ImagePath::builtin("battle/NH_actionEnchantedShoot"), ImagePath::builtin("battle/actionShoot"),
		"new-horizons.battle.action.enchantedShoot", enchantedShotButton);
	testAndAddAction(newActions, actionsGenie, ImagePath::builtin("battle/actionGenie"), "vcmi.battle.action.genie");
	testAndAddAction(newActions, actionsAttackLongWeapon, ImagePath::builtin("battle/actionLongWeapon"), "vcmi.battle.action.attackLongWeapon");
	testAndAddAction(newActions, actionsGate, ImagePath::builtin("NH_demonicGating_basic_small"), "skill.new-horizons.demonicGating.name");

	std::vector<SpellID> spells;

	for (const auto & action : newActions)
		if (action.spellcast())
			spells.push_back(action.spell());


	for (const auto & spell : spells)
		testAndAddSpell(newActions, spell);

	// Not really a unit action, so place it at the end
	testAndAddAction(newActions, actionsInfo, ImagePath::builtin("battle/actionInfo"), "vcmi.battle.action.info");
	markChosenEnchantment();

	redraw();
}

void UnitActionPanel::show(Canvas & to)
{
	showAll(to);
	CIntObject::show(to);
}
