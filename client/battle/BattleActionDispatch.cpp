/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "BattleActionsController.h"

#include "BattleConsole.h"
#include "BattleFieldController.h"
#include "BattleHero.h"
#include "BattleInterface.h"
#include "BattleMovementPreview.h"
#include "BattleSiegeController.h"
#include "BattleStacksController.h"
#include "BattleTentTargeting.h"
#include "BattleWindow.h"

#include "../CPlayerInterface.h"
#include "../GameEngine.h"
#include "../GameInstance.h"
#include "../gui/CursorHandler.h"
#include "../gui/WindowHandler.h"
#include "../windows/BeastStatusPresentation.h"
#include "../windows/CCreatureWindow.h"

#include "../../lib/CStack.h"
#include "../../lib/GameLibrary.h"
#include "../../lib/battle/BattleAction.h"
#include "../../lib/battle/BattleMovementQuery.h"
#include "../../lib/battle/CreatureWishes.h"
#include "../../lib/battle/NewHorizonsBeasts.h"
#include "../../lib/battle/CPlayerBattleCallback.h"
#include "../../lib/battle/PossiblePlayerBattleAction.h"
#include "../../lib/callback/CCallback.h"
#include "../../lib/spells/CSpell.h"
#include "../../lib/spells/effects/Effect.h"
#include "../../lib/texts/CGeneralTextHandler.h"
#include "../../lib/texts/MetaString.h"

#include "BattleSpellHitPreview.h"
#include <algorithm>
#include <cassert>

static std::string formatWithStackName(const std::string & textID, const CStack * stack)
{
	MetaString result = MetaString::createFromTextID(textID);
	result.replaceName(stack->unitType()->getId(), stack->getCount());
	return result.toString(&GAME->translator());
}

uint8_t BattleActionsController::spellActionPriority(const PossiblePlayerBattleAction & item,
	const CStack * stack, const CStack * targetStack)
{
	if(creatureWishes::isDefaultClickCreatureSpell(*stack, item.spell()) && targetStack != nullptr)
	{
		PlayerColor stackOwner = owner.getBattle()->battleGetOwner(targetStack);
		bool enemyTargetingPositiveSpellcast = item.spell().toSpell()->isPositive() && stackOwner != owner.curInt->playerID;
		bool friendTargetingNegativeSpellcast = item.spell().toSpell()->isNegative() && stackOwner == owner.curInt->playerID;

		if(!enemyTargetingPositiveSpellcast && !friendTargetingNegativeSpellcast)
			return 1;
	}
	return 100; //bottom priority
}

bool BattleActionsController::shotIsLegal(const BattleHex & targetHex, const CStack * targetStack)
{
	auto currentStack = owner.stacksController->getActiveStack();
	if(!owner.getBattle()->battleCanShootAction(currentStack, targetHex))
		return false;

	if((targetStack == nullptr || targetStack->isInvincible()) && owner.getBattle()->battleCanTargetEmptyHex(currentStack))
	{
		auto spellLikeAttackBonus = currentStack->getBonus(Selector::type()(BonusType::SPELL_LIKE_ATTACK));
		const CSpell * spellDataToCheck = spellLikeAttackBonus->subtype.as<SpellID>().toSpell();
		return isCastingPossibleHere(spellDataToCheck, nullptr, targetHex);
	}

	return true;
}

// The client normally disables missing-case warnings. Keep every action visible
// at each decision here and restore the surrounding unity build's settings.
#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic error "-Wswitch"
#pragma clang diagnostic error "-Wswitch-enum"
#elif defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic error "-Wswitch"
#pragma GCC diagnostic error "-Wswitch-enum"
#elif defined(_MSC_VER)
#pragma warning(push)
#pragma warning(1 : 4061 4062)
#pragma warning(error : 4061 4062)
#endif

void BattleActionsController::reorderPossibleActionsPriority(const CStack * stack, const CStack * targetStack)
{
	if(owner.getBattle()->battleTacticDist() > 0 || possibleActions.empty()) return; //this function is not supposed to be called in tactics mode or before getPossibleActionsForStack

	auto assignPriority = [&](const PossiblePlayerBattleAction & item
						  ) -> uint8_t //large lambda assigning priority which would have to be part of possibleActions without it
	{
		switch(item.get())
		{
			case PossiblePlayerBattleAction::AIMED_SPELL_CREATURE:
			case PossiblePlayerBattleAction::ANY_LOCATION:
			case PossiblePlayerBattleAction::NO_LOCATION:
			case PossiblePlayerBattleAction::FREE_LOCATION:
			case PossiblePlayerBattleAction::OBSTACLE:
			case PossiblePlayerBattleAction::SACRIFICE:
			case PossiblePlayerBattleAction::LIFE_DRAIN:
				return spellActionPriority(item, stack, targetStack);

				break;
			case PossiblePlayerBattleAction::RANDOM_GENIE_SPELL:
				return 2;
				break;
			case PossiblePlayerBattleAction::SHOOT:
				if(targetStack == nullptr || !targetStack->alive()
					|| owner.getBattle()->battleMatchActionController(stack, targetStack, true))
					return 100; //bottom priority

				return 4;
				break;
			case PossiblePlayerBattleAction::ATTACK_AND_RETURN:
				return 5;
				break;
			case PossiblePlayerBattleAction::LONG_WEAPON_ATTACK:
				return 6;
				break;
			case PossiblePlayerBattleAction::ATTACK:
				return 7;
				break;
			case PossiblePlayerBattleAction::WALK_AND_ATTACK:
				return 8;
			case PossiblePlayerBattleAction::SKIRMISHER_ATTACK:
				return 0;
				break;
			case PossiblePlayerBattleAction::WALK_AND_SPELLCAST:
				return 9;
				break;
			case PossiblePlayerBattleAction::MOVE_STACK:
				return 10;
				break;
			case PossiblePlayerBattleAction::DEMONIC_GATE:
				return 10;
				break;
			case PossiblePlayerBattleAction::CATAPULT:
				return 11;
				break;
			case PossiblePlayerBattleAction::HEAL:
				return 12;
				break;
			case PossiblePlayerBattleAction::CREATURE_INFO:
				return 13;
				break;
			case PossiblePlayerBattleAction::HERO_INFO:
				return 14;
				break;
			case PossiblePlayerBattleAction::TELEPORT:
				return 15;
				break;
			case PossiblePlayerBattleAction::INVALID:
			case PossiblePlayerBattleAction::MOVE_TACTICS:
			case PossiblePlayerBattleAction::CHOOSE_TACTICS_STACK:
				break;
		}
		assert(0);
		return 200;
	};

	auto comparer = [&](const PossiblePlayerBattleAction & lhs, const PossiblePlayerBattleAction & rhs)
	{
		return assignPriority(lhs) < assignPriority(rhs);
	};

	std::sort(possibleActions.begin(), possibleActions.end(), comparer);
}

void BattleActionsController::actionSetCursorBlocked(PossiblePlayerBattleAction action, const BattleHex & targetHex)
{
	switch (action.get())
	{
		case PossiblePlayerBattleAction::AIMED_SPELL_CREATURE:
		case PossiblePlayerBattleAction::RANDOM_GENIE_SPELL:
		case PossiblePlayerBattleAction::TELEPORT:
		case PossiblePlayerBattleAction::SACRIFICE:
		case PossiblePlayerBattleAction::LIFE_DRAIN:
		case PossiblePlayerBattleAction::FREE_LOCATION:
			ENGINE->cursor().set(Cursor::Combat::BLOCKED);
			return;
		case PossiblePlayerBattleAction::INVALID:
		case PossiblePlayerBattleAction::CREATURE_INFO:
		case PossiblePlayerBattleAction::HERO_INFO:
		case PossiblePlayerBattleAction::MOVE_TACTICS:
		case PossiblePlayerBattleAction::CHOOSE_TACTICS_STACK:
		case PossiblePlayerBattleAction::MOVE_STACK:
		case PossiblePlayerBattleAction::ATTACK:
		case PossiblePlayerBattleAction::LONG_WEAPON_ATTACK:
		case PossiblePlayerBattleAction::WALK_AND_ATTACK:
		case PossiblePlayerBattleAction::ATTACK_AND_RETURN:
		case PossiblePlayerBattleAction::SHOOT:
		case PossiblePlayerBattleAction::CATAPULT:
		case PossiblePlayerBattleAction::HEAL:
		case PossiblePlayerBattleAction::DEMONIC_GATE:
		case PossiblePlayerBattleAction::WALK_AND_SPELLCAST:
		case PossiblePlayerBattleAction::NO_LOCATION:
		case PossiblePlayerBattleAction::ANY_LOCATION:
		case PossiblePlayerBattleAction::OBSTACLE:
		case PossiblePlayerBattleAction::SKIRMISHER_ATTACK:
			break;
	}
	if (targetHex == -1)
		ENGINE->cursor().set(Cursor::Combat::POINTER);
	else
		ENGINE->cursor().set(Cursor::Combat::BLOCKED);
	return;
	assert(0);
}

std::string BattleActionsController::actionGetStatusMessage(PossiblePlayerBattleAction action, const BattleHex & targetHex)
{
	const CStack * targetStack = getStackForHex(targetHex);

	switch (action.get()) //display console message, realize selected action
	{
		case PossiblePlayerBattleAction::SKIRMISHER_ATTACK:
			return skirmisherStatusMessage(targetHex);

		case PossiblePlayerBattleAction::CHOOSE_TACTICS_STACK:
			return formatWithStackName("core.genrltxt.481", targetStack); //Select %s

		case PossiblePlayerBattleAction::MOVE_TACTICS:
		case PossiblePlayerBattleAction::MOVE_STACK:
		{
			const CStack * activeStack = owner.stacksController->getActiveStack();
			const auto text = formatWithStackName(activeStack->hasBonusOfType(BonusType::FLYING)
				? "core.genrltxt.295" : "core.genrltxt.294", activeStack);
			return text + (action.get() == PossiblePlayerBattleAction::MOVE_STACK
				? battleMovementPreview::overwatchWarning(*owner.getBattle(), activeStack, targetHex) : std::string());
		}

		case PossiblePlayerBattleAction::ATTACK:
		case PossiblePlayerBattleAction::LONG_WEAPON_ATTACK:
		case PossiblePlayerBattleAction::WALK_AND_ATTACK:
		case PossiblePlayerBattleAction::ATTACK_AND_RETURN: //TODO: allow to disable return
			return meleeAttackStatusMessage(owner, action, targetHex, targetStack);

		case PossiblePlayerBattleAction::SHOOT:
			return shotStatusMessage(targetHex, targetStack);

		case PossiblePlayerBattleAction::AIMED_SPELL_CREATURE:
			return aimedSpellStatusMessage(action, targetHex, targetStack);

		case PossiblePlayerBattleAction::LIFE_DRAIN:
			return lifeDrainSelectedUnitIds.empty()
				? "Life Drain: choose a living enemy stack."
				: "Life Drain: choose a living friendly stack to receive healing.";

		case PossiblePlayerBattleAction::ANY_LOCATION:
		{
			const CSpell * spell = action.spell().toSpell();
			if(!spell)
				return {};

			auto spellEffectValue =
					owner.getBattle()->getSpellEffectValue(spell, getCurrentSpellcaster(), getCurrentCastMode(), targetHex);

			// "Cast %s" plus dmg and kills info
			if(isTransfigureMatterSpell(spell))
				return prepareTransfigureMatterText(spell, *spellEffectValue);
			if(isSummonTrollsSpell(spell))
				return prepareSummonTrollsText(spell, *spellEffectValue);
			return prepareSpellEffectText(26, *spellEffectValue, spell->getNameTranslated(), "")
				+ battleSpellHitPreview::zeroDamageNotesAt(*owner.getBattle(), *spell, getCurrentSpellcaster(),
					getCurrentCastMode(), targetHex);
		}

		case PossiblePlayerBattleAction::WALK_AND_SPELLCAST:
		{
			const CSpell * spell = getStackSpellToCast(targetHex);
			assert(spell);

			if(spell->getJsonKey() == hazardousBeasts::DEVOUR_SPELL && owner.stacksController->getActiveStack())
				return beastStatusPresentation::devourText(*owner.stacksController->getActiveStack(), *targetStack);

			auto spellEffectValue =
					owner.getBattle()->getSpellEffectValue(spell, getCurrentSpellcaster(), getCurrentCastMode(), targetHex);

			// "Cast %s on %s" plus dmg and kills info
			return prepareSpellEffectText(27, *spellEffectValue, spell->getNameTranslated(), targetStack->getName());
		}

		case PossiblePlayerBattleAction::RANDOM_GENIE_SPELL: //we assume that teleport / sacrifice will never be available as random spell
			return formatWithStackName("core.genrltxt.301", targetStack); //Cast a spell on %s

		case PossiblePlayerBattleAction::TELEPORT:
		{
			if(!selectedStack) // Phase 1: hovering over unit to teleport
			{
				const CSpell * spell = action.spell().toSpell();
				if(!spell || !targetStack)
					return {};
				auto spellEffectValue = owner.getBattle()->getSpellEffectValue(spell, getCurrentSpellcaster(), getCurrentCastMode(), targetHex);
				return prepareSpellEffectText(27, *spellEffectValue, spell->getNameTranslated(), targetStack->getName());
			}
			return LIBRARY->generaltexth->allTexts[25]; //Teleport Here
		}

		case PossiblePlayerBattleAction::OBSTACLE:
		{
			const CSpell * spell = action.spell().toSpell();
			if(isTransfigureMatterSpell(spell))
			{
				auto spellEffectValue = owner.getBattle()->getSpellEffectValue(spell, getCurrentSpellcaster(), getCurrentCastMode(), targetHex);
				return prepareTransfigureMatterText(spell, *spellEffectValue);
			}
			return LIBRARY->generaltexth->allTexts[550];
		}

		case PossiblePlayerBattleAction::SACRIFICE:
		{
			const CSpell * spell = action.spell().toSpell();
			if(!spell)
				return {};

			auto spellEffectValue =
					owner.getBattle()->getSpellEffectValue(spell, getCurrentSpellcaster(), getCurrentCastMode(), targetHex);

			if(!selectedStack) // Phase 1: hovering over dead unit to resurrect
				return prepareSpellEffectText(27, *spellEffectValue, spell->getNameTranslated(), targetStack ? targetStack->getName() : "");

			//sacrifice the %s
			return prepareSpellEffectText(549, *spellEffectValue, "", targetStack->getName());
		}

		case PossiblePlayerBattleAction::FREE_LOCATION:
		{
			const CSpell * spell = action.spell().toSpell();
			if(isSummonTrollsSpell(spell))
			{
				auto spellEffectValue = owner.getBattle()->getSpellEffectValue(
					spell, getCurrentSpellcaster(), getCurrentCastMode(), targetHex);
				return prepareSummonTrollsText(spell, *spellEffectValue);
			}

			MetaString text = MetaString::createFromTextID("core.genrltxt.26"); //Cast %s
			text.replaceName(action.spell());
			return text.toString(&GAME->translator());
		}

		case PossiblePlayerBattleAction::HEAL:
			return tentTargeting->statusMessage(owner.stacksController->getActiveStack(), targetStack,
				targetHex, owner.console ? owner.console->pos.w : 400);

		case PossiblePlayerBattleAction::CATAPULT:
			return catapultStatusMessage(targetHex);

		case PossiblePlayerBattleAction::CREATURE_INFO:
			return formatWithStackName("core.genrltxt.297", targetStack); //View %s info.

		case PossiblePlayerBattleAction::HERO_INFO:
			return  LIBRARY->generaltexth->translate("core.genrltxt.417"); // "View Hero Stats"

		case PossiblePlayerBattleAction::DEMONIC_GATE:
			return demonicGateStatus(targetHex);

		case PossiblePlayerBattleAction::INVALID:
		case PossiblePlayerBattleAction::NO_LOCATION:
			break;
	}
	assert(0);
	return "";
}

std::string BattleActionsController::actionGetStatusMessageBlocked(PossiblePlayerBattleAction action, const BattleHex & targetHex)
{
	invalidateChainLightningPreview();
	switch (action.get())
	{
		case PossiblePlayerBattleAction::AIMED_SPELL_CREATURE:
		case PossiblePlayerBattleAction::RANDOM_GENIE_SPELL:
		case PossiblePlayerBattleAction::LIFE_DRAIN:
		case PossiblePlayerBattleAction::ANY_LOCATION:
			if(action.get() == PossiblePlayerBattleAction::AIMED_SPELL_CREATURE
				&& isPhantomArmySpell(action.spell().toSpell()) && targetHex.isValid())
			{
				const auto battle = owner.getBattle();
				const auto * caster = getCurrentSpellcaster();
				const auto * source = getStackForHex(targetHex);
				if(battle && caster && source)
				{
					const auto effectValue = battle->getSpellEffectValue(
						action.spell().toSpell(), caster, getCurrentCastMode(), targetHex);
					if(effectValue && effectValue->unitsDelta > 0 && effectValue->hpDelta > 0
						&& effectValue->unitType && !getPhantomArmyPlacementPreview(source))
						return LIBRARY->generaltexth->translate(
							"new-horizons.combat.phantomArmy.noLegalPlacement");
				}
			}
			return LIBRARY->generaltexth->allTexts[23];
			break;
		case PossiblePlayerBattleAction::TELEPORT:
			if(!selectedStack)
				return LIBRARY->generaltexth->allTexts[23];
			return LIBRARY->generaltexth->allTexts[24]; //Invalid Teleport Destination
			break;
		case PossiblePlayerBattleAction::SACRIFICE:
			if(!selectedStack)
				return LIBRARY->generaltexth->allTexts[23];
			return LIBRARY->generaltexth->allTexts[543]; //choose army to sacrifice
			break;
		case PossiblePlayerBattleAction::FREE_LOCATION:
		{
			MetaString text = MetaString::createFromTextID("core.genrltxt.181"); //No room to place %s here
			text.replaceName(action.spell());
			return text.toString(&GAME->translator());
		}
		case PossiblePlayerBattleAction::DEMONIC_GATE:
			return demonicGateBlockedStatus();
		case PossiblePlayerBattleAction::HEAL:
			return tentTargeting->blockedMessage(owner.stacksController->getActiveStack());
		case PossiblePlayerBattleAction::INVALID:
		case PossiblePlayerBattleAction::CREATURE_INFO:
		case PossiblePlayerBattleAction::HERO_INFO:
		case PossiblePlayerBattleAction::MOVE_TACTICS:
		case PossiblePlayerBattleAction::CHOOSE_TACTICS_STACK:
		case PossiblePlayerBattleAction::MOVE_STACK:
		case PossiblePlayerBattleAction::ATTACK:
		case PossiblePlayerBattleAction::LONG_WEAPON_ATTACK:
		case PossiblePlayerBattleAction::WALK_AND_ATTACK:
		case PossiblePlayerBattleAction::ATTACK_AND_RETURN:
		case PossiblePlayerBattleAction::SHOOT:
		case PossiblePlayerBattleAction::CATAPULT:
		case PossiblePlayerBattleAction::WALK_AND_SPELLCAST:
		case PossiblePlayerBattleAction::NO_LOCATION:
		case PossiblePlayerBattleAction::OBSTACLE:
		case PossiblePlayerBattleAction::SKIRMISHER_ATTACK:
			break;
	}
	return "";
}

bool BattleActionsController::actionIsLegal(PossiblePlayerBattleAction action, const BattleHex & targetHex)
{
	const CStack * targetStack = getStackForHex(targetHex);
	bool targetStackOwned = targetStack && targetStack->unitOwner() == owner.curInt->playerID;

	switch (action.get())
	{
		case PossiblePlayerBattleAction::CHOOSE_TACTICS_STACK:
			return (targetStack && targetStackOwned && targetStack->getMovementRange() > 0);

		case PossiblePlayerBattleAction::CREATURE_INFO:
			return (!tentTargeting->hasSelection() && targetStack && targetStack->alive());

		case PossiblePlayerBattleAction::HERO_INFO:
			if (targetHex == BattleHex::HERO_ATTACKER)
				return owner.attackingHero != nullptr;

			if (targetHex == BattleHex::HERO_DEFENDER)
				return owner.defendingHero != nullptr;

			return false;

		case PossiblePlayerBattleAction::MOVE_TACTICS:
		case PossiblePlayerBattleAction::MOVE_STACK:
			if (!(targetStack && targetStack->alive())) //we can walk on dead stacks
			{
				const CStack * currentStack = owner.stacksController->getActiveStack();
				return currentStack && owner.getBattle()->toWhichHexMove(
					battle::availableMovementActionHexes(*owner.getBattle(), *currentStack), currentStack, targetHex).isValid();
			}
			return false;

		case PossiblePlayerBattleAction::DEMONIC_GATE:
			return demonicGateIsLegal(targetHex);

		case PossiblePlayerBattleAction::SKIRMISHER_ATTACK:
		{
			const auto * active = owner.stacksController->getActiveStack();
			if(!active || !owner.getBattle())
				return false;
			if(!skirmisherTargetHex.isValid())
				return vstd::contains(getSkirmisherLegalTargetHexes(), targetHex);
			return vstd::contains(getSkirmisherLegalFiringHexes(), targetHex);
		}

		case PossiblePlayerBattleAction::ATTACK:
		case PossiblePlayerBattleAction::LONG_WEAPON_ATTACK:
		case PossiblePlayerBattleAction::WALK_AND_ATTACK:
		case PossiblePlayerBattleAction::ATTACK_AND_RETURN:
			{
				const CStack * currentStack = owner.stacksController->getActiveStack();
				if(!currentStack
					|| !owner.getBattle()->battleCanAttackUnitAction(currentStack, targetStack)
					|| !owner.getBattle()->battleCanAttackHex(owner.fieldController->getMeleeSourceHexes(), currentStack, targetHex))
					return false;
				const auto source = owner.fieldController->findAttackFromHex(currentStack, targetHex,
					action.get() == PossiblePlayerBattleAction::LONG_WEAPON_ATTACK);
				if(currentStack->hasMovedThisActivation() && source != currentStack->getPosition())
					return false;
				return source.isValid();
			}
		case PossiblePlayerBattleAction::WALK_AND_SPELLCAST:
			{
				const CStack * currentStack = owner.stacksController->getActiveStack();
				if (!currentStack || !targetStack)
					return false;

				if (targetStack == currentStack)
					return false;

				const auto available = battle::availableMovementActionHexes(*owner.getBattle(), *currentStack);
				return owner.getBattle()->battleCanAttackHex(available, currentStack, targetHex)
					&& isCastingPossibleHere(action.spell().toSpell(), nullptr, targetHex);
			}
		case PossiblePlayerBattleAction::SHOOT:
			return shotIsLegal(targetHex, targetStack);

		case PossiblePlayerBattleAction::NO_LOCATION:
			return false;

		case PossiblePlayerBattleAction::ANY_LOCATION:
			if(isTransfigureMatterSpell(action.spell().toSpell()) && !isValidTransfigureMatterTarget(targetHex))
				return false;
			return isCastingPossibleHere(action.spell().toSpell(), nullptr, targetHex);

		case PossiblePlayerBattleAction::AIMED_SPELL_CREATURE:
			return !selectedStack && targetStack && isCastingPossibleHere(action.spell().toSpell(), nullptr, targetHex);

		case PossiblePlayerBattleAction::LIFE_DRAIN:
			return lifeDrainTargetHexIsLegal(targetHex);

		case PossiblePlayerBattleAction::RANDOM_GENIE_SPELL:
			if(targetStack && targetStack != owner.stacksController->getActiveStack() && targetStack->alive())
			{
				return !owner.getBattle()->getAvailableRandomCreatureSpells(
					owner.stacksController->getActiveStack(), targetStack).empty();
			}
			return false;

		case PossiblePlayerBattleAction::TELEPORT:
			if(!selectedStack)
				return targetStack && isCastingPossibleHere(action.spell().toSpell(), nullptr, targetHex);
			return isCastingPossibleHere(action.spell().toSpell(), selectedStack, targetHex);

		case PossiblePlayerBattleAction::SACRIFICE: //choose our living stack to sacrifice
		{
			if(!selectedStack)
				return targetStack && isCastingPossibleHere(action.spell().toSpell(), nullptr, targetHex);

			if(!targetStack)
				return false;

			auto unit = targetStack->acquire();
			return targetStack != selectedStack && targetStackOwned && targetStack->alive()
					&& unit->isLiving() && !unit->hasBonusOfType(BonusType::MECHANICAL);
		}

		case PossiblePlayerBattleAction::OBSTACLE:
		case PossiblePlayerBattleAction::FREE_LOCATION:
			if(isTransfigureMatterSpell(action.spell().toSpell()) && !isValidTransfigureMatterTarget(targetHex))
				return false;
			return isCastingPossibleHere(action.spell().toSpell(), nullptr, targetHex);

		case PossiblePlayerBattleAction::CATAPULT:
			return owner.siegeController && owner.siegeController->isAttackableByCatapult(targetHex);

		case PossiblePlayerBattleAction::HEAL:
			return tentTargeting->isLegal(owner.stacksController->getActiveStack(), targetStack, targetStackOwned, targetHex);

		case PossiblePlayerBattleAction::INVALID:
			break;
	}

	assert(0);
	return false;
}

void BattleActionsController::actionRealize(PossiblePlayerBattleAction action, const BattleHex & targetHex)
{
	const CStack * targetStack = getStackForHex(targetHex);

	switch (action.get()) //display console message, realize selected action
	{
		case PossiblePlayerBattleAction::SKIRMISHER_ATTACK:
			return realizeSkirmisher(targetHex);

		case PossiblePlayerBattleAction::CHOOSE_TACTICS_STACK:
		{
			owner.stackActivated(targetStack);
			return;
		}

		case PossiblePlayerBattleAction::DEMONIC_GATE:
			demonicGateClicked(targetHex);
			return;

		case PossiblePlayerBattleAction::MOVE_TACTICS:
		case PossiblePlayerBattleAction::MOVE_STACK:
		{
			const auto * activeStack = owner.stacksController->getActiveStack();
			if(!activeStack)
				return;
			auto toHex = owner.getBattle()->toWhichHexMove(
				battle::availableMovementActionHexes(*owner.getBattle(), *activeStack), activeStack, targetHex);
			if(!toHex.isValid())
				return;
			owner.giveCommand(EActionType::WALK, toHex);
			return;
		}

		case PossiblePlayerBattleAction::ATTACK:
		case PossiblePlayerBattleAction::LONG_WEAPON_ATTACK:
		case PossiblePlayerBattleAction::WALK_AND_ATTACK:
		case PossiblePlayerBattleAction::ATTACK_AND_RETURN: //TODO: allow to disable return
		{
			bool returnAfterAttack = action.get() == PossiblePlayerBattleAction::ATTACK_AND_RETURN;
			bool allowLongWeapon = action.get() == PossiblePlayerBattleAction::LONG_WEAPON_ATTACK;
			auto attacker = owner.stacksController->getActiveStack();
			BattleHex attackFromHex = owner.fieldController->findAttackFromHex(attacker, targetHex, allowLongWeapon);
			if(!attackFromHex.isValid() || (attacker->hasMovedThisActivation() && attackFromHex != attacker->getPosition()))
				return;
			BattleAction command = BattleAction::makeMeleeAttack(attacker, targetHex, attackFromHex, returnAfterAttack);
			command.enchantedAttack = chosenEnchantment() > 0;
			owner.sendCommand(command, attacker);
			return;
		}

		case PossiblePlayerBattleAction::SHOOT:
		{
			owner.giveCommand(EActionType::SHOOT, targetHex);
			return;
		}

		case PossiblePlayerBattleAction::HEAL:
			tentTargeting->realize(owner.stacksController->getActiveStack(), targetStack, targetHex);
			return;

		case PossiblePlayerBattleAction::WALK_AND_SPELLCAST:
		{
			auto stack = owner.stacksController->getActiveStack();
			if(!stack || !targetStack)
				return;
			const auto available = battle::availableMovementActionHexes(*owner.getBattle(), *stack);
			if(!owner.getBattle()->battleCanAttackHex(available, stack, targetHex))
				return;
			BattleHex attackFromHex = owner.getBattle()->fromWhichHexAttack(stack, targetHex, owner.fieldController->selectAttackDirection(targetHex, false));
			if (attackFromHex.isValid() && available.contains(attackFromHex))
			{
				BattleAction command = BattleAction::makeWalkAndCast(stack, attackFromHex, targetStack, getStackSpellToCast(targetHex)->id);
				owner.sendCommand(command, stack);
			}
			return;
		}

		case PossiblePlayerBattleAction::CATAPULT:
		{
			owner.giveCommand(EActionType::CATAPULT, targetHex);
			return;
		}

		case PossiblePlayerBattleAction::CREATURE_INFO:
		{
			ENGINE->windows().createAndPushWindow<CStackWindow>(targetStack, false);
			return;
		}

		case PossiblePlayerBattleAction::HERO_INFO:
		{
			if (targetHex == BattleHex::HERO_ATTACKER)
				owner.attackingHero->heroLeftClicked();

			if (targetHex == BattleHex::HERO_DEFENDER)
				owner.defendingHero->heroLeftClicked();

			return;
		}

		case PossiblePlayerBattleAction::LIFE_DRAIN:
			selectLifeDrainTarget(targetHex);
			return;

		case PossiblePlayerBattleAction::SACRIFICE:
		{
			if(!selectedStack)
			{
				// Phase 1: select dead unit to resurrect
				monsterCaster = owner.stacksController->getActiveStack();
				owner.windowObject->blockUI(true);
				owner.stacksController->deactivateStack();
				if(heroSpellToCast)
					heroSpellToCast->aimToHex(targetHex);
				else
					monsterSpellTargets.push_back(targetHex);
				selectedStack = targetStack;
				return;
			}
			[[fallthrough]];
		}
		case PossiblePlayerBattleAction::TELEPORT:
		{
			if(!selectedStack)
			{
				// Phase 1: select unit to teleport
				monsterCaster = owner.stacksController->getActiveStack();
				owner.windowObject->blockUI(true);
				owner.stacksController->deactivateStack();
				if(heroSpellToCast)
					heroSpellToCast->aimToUnit(targetStack);
				else
					monsterSpellTargets.push_back(targetHex);
				selectedStack = targetStack;
				return;
			}
			[[fallthrough]];
		}
		case PossiblePlayerBattleAction::AIMED_SPELL_CREATURE:
		case PossiblePlayerBattleAction::ANY_LOCATION:
		case PossiblePlayerBattleAction::RANDOM_GENIE_SPELL: //we assume that teleport / sacrifice will never be available as random spell
		case PossiblePlayerBattleAction::OBSTACLE:
		case PossiblePlayerBattleAction::FREE_LOCATION:
			return realizeTargetedSpell(action, targetHex, targetStack);

		case PossiblePlayerBattleAction::INVALID:
		case PossiblePlayerBattleAction::NO_LOCATION:
			break;
	}
	assert(0);
	return;
}

#if defined(__clang__)
#pragma clang diagnostic pop
#elif defined(__GNUC__)
#pragma GCC diagnostic pop
#elif defined(_MSC_VER)
#pragma warning(pop)
#endif
