/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "BattleActionsController.h"
#include "BattleInterface.h"
#include "BattleWindow.h"
#include "../CPlayerInterface.h"
#include "../GameEngine.h"
#include "../gui/WindowHandler.h"
#include "../gui/CIntObject.h"
#include "../../lib/CStack.h"
#include "../../lib/callback/CCallback.h"
#include "../../lib/battle/BattleAction.h"
#include "../../lib/battle/CPlayerBattleCallback.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/spells/CSpell.h"
#include "../../lib/spells/ISpellMechanics.h"
#include "../../lib/spells/Problem.h"

namespace
{
bool soulChainTargetingSpell(const CSpell * spell)
{
	return spell && spell->getJsonKey() == newHorizonsSoulChain::SPELL_ID;
}
}

bool BattleActionsController::soulChainTargetSelectionModeActive() const
{
	return heroSpellToCast && soulChainTargetingSpell(heroSpellToCast->spell.toSpell());
}

const std::vector<uint32_t> & BattleActionsController::soulChainSelectedTargetIds() const
{
	return soulChainSelectedUnitIds;
}

int BattleActionsController::soulChainSelectionOrder(uint32_t unitId) const
{
	const auto found = std::ranges::find(soulChainSelectedUnitIds, unitId);
	return found == soulChainSelectedUnitIds.end()
		? 0 : static_cast<int>(std::distance(soulChainSelectedUnitIds.begin(), found)) + 1;
}

bool BattleActionsController::soulChainSelectionContextIsCurrent() const
{
	if(!soulChainTargetSelectionModeActive() || !owner.curInt || !owner.curInt->cb
		|| CPlayerInterface::battleInt.get() != &owner || owner.getBattleID() != soulChainBattleID
		|| !soulChainPlayer || owner.curInt->cb->getPlayerID() != *soulChainPlayer
		|| !owner.getBattle() || !owner.getBattle()->getBattle()
		|| owner.getBattle()->battleGetMySide() != soulChainSide
		|| owner.getBattle()->battleGetRound() != soulChainRound
		|| !owner.makingTurn() || owner.curInt->isAutoFightOn || owner.isInTacticsMode())
		return false;

	const auto * hero = owner.currentHero();
	return hero && hero->id == soulChainHeroID;
}

bool BattleActionsController::soulChainTargetsAreLegal(const std::vector<uint32_t> & unitIds) const
{
	if(unitIds.empty() || !soulChainSelectionContextIsCurrent())
		return false;

	const auto battle = owner.getBattle();
	const auto * hero = owner.currentHero();
	const auto * spell = heroSpellToCast->spell.toSpell();
	if(!battle || !battle->getBattle() || !hero || !soulChainTargetingSpell(spell) || soulChainSide == BattleSide::NONE
		|| unitIds.size() > static_cast<size_t>(newHorizonsSoulChain::maximumTargets(*battle, soulChainSide)))
		return false;

	std::set<uint32_t> distinct;
	spells::Target target;
	for(const auto unitId : unitIds)
	{
		if(!distinct.insert(unitId).second)
			return false;

		const auto * unit = battle->battleGetUnitByID(unitId);
		if(!unit)
			return false;
		target.emplace_back(unit, unit->getPosition());
	}
	if(!newHorizonsSoulChain::validEnemyTargetSet(*battle, soulChainSide, target))
		return false;

	spells::BattleCast cast(battle.get(), hero, spells::Mode::HERO, spell);
	auto mechanics = spell->battleMechanics(&cast);
	if(!mechanics)
		return false;

	spells::detail::ProblemImpl problem;
	return mechanics->canBeCast(problem) && mechanics->canBeCastAt(target, problem);
}

bool BattleActionsController::soulChainTargetIsLegal(uint32_t unitId) const
{
	if(std::ranges::find(soulChainSelectedUnitIds, unitId) != soulChainSelectedUnitIds.end())
		return false;

	auto candidate = soulChainSelectedUnitIds;
	candidate.push_back(unitId);
	return soulChainTargetsAreLegal(candidate);
}

bool BattleActionsController::soulChainTargetHexIsLegal(const BattleHex & hex) const
{
	if(!hex.isValid() || !soulChainSelectionContextIsCurrent())
		return false;

	const auto battle = owner.getBattle();
	const CStack * target = battle ? battle->battleGetStackByPos(hex, true) : nullptr;
	if(!target && battle)
		target = battle->battleGetStackByPos(hex, false);
	return target && soulChainTargetIsLegal(target->unitId());
}

SoulChainSelectionPreview BattleActionsController::getSoulChainSelectionPreview() const
{
	SoulChainSelectionPreview result;
	result.selectedTargetCount = static_cast<int32_t>(soulChainSelectedUnitIds.size());
	if(!soulChainTargetSelectionModeActive())
		return result;

	if(!soulChainSelectionContextIsCurrent())
	{
		result.status = "Battle context changed. Cancel this spell and reopen it.";
		return result;
	}

	const auto battle = owner.getBattle();
	result.maximumTargetCount = newHorizonsSoulChain::maximumTargets(*battle, soulChainSide);
	const auto secondaryLimit = std::to_string(result.maximumTargetCount - 1);
	for(const auto unitId : soulChainSelectedUnitIds)
	{
		const auto * unit = battle ? battle->battleGetUnitByID(unitId) : nullptr;
		if(!unit)
			continue;
		result.targets.push_back({unitId, unit->unitType()->getNamePluralTranslated()});
	}

	result.canConfirm = soulChainTargetsAreLegal(soulChainSelectedUnitIds);
	if(soulChainSelectedUnitIds.empty())
		result.status = "Select one primary enemy. You may add up to " + secondaryLimit + " secondary enemies; Confirm after the primary to cast. Backspace undoes; Esc cancels.";
	else if(result.canConfirm && result.selectedTargetCount == 1)
		result.status = "Primary selected. Add up to " + secondaryLimit + " distinct secondary enemies, or Confirm to cast now. Backspace undoes; Esc cancels.";
	else if(result.canConfirm && result.selectedTargetCount < result.maximumTargetCount)
		result.status = "Primary and secondary targets are ready. Add another enemy, or Confirm. Backspace undoes; Esc cancels.";
	else if(result.canConfirm)
		result.status = "Maximum targets selected. Confirm to cast, or Undo to revise.";
	else
		result.status = "A selected stack is no longer legal. Undo or cancel.";
	return result;
}

void BattleActionsController::updateSoulChainSelectionStatus(const BattleHex & hoveredHex)
{
	if(!soulChainTargetSelectionModeActive())
		return;

	const auto preview = getSoulChainSelectionPreview();
	std::string message = "Soul Chain: ";
	if(preview.selectedTargetCount == 0)
		message += "select one primary enemy";
	else
		message += std::to_string(preview.selectedTargetCount) + "/" + std::to_string(preview.maximumTargetCount)
			+ " selected; #1 is the primary, later targets are secondary";
	if(!preview.status.empty())
		message += ". " + preview.status;

	if(hoveredHex.isValid())
	{
		const auto * target = getStackForHex(hoveredHex);
		if(target && soulChainSelectionOrder(target->unitId()) != 0)
			message += " Already selected as #" + std::to_string(soulChainSelectionOrder(target->unitId()))
				+ "; use Undo to remove the last target.";
		else if(soulChainTargetHexIsLegal(hoveredHex))
			message += preview.selectedTargetCount == 0
				? " Click to select this primary enemy."
				: " Click to add this secondary enemy.";
		else if(target && owner.getBattle() && target->unitSide() == owner.getBattle()->battleGetMySide())
			message += " Friendly stacks cannot be selected.";
		else if(preview.selectedTargetCount >= preview.maximumTargetCount)
			message += " Maximum target count reached.";
		else
			message += " Select a living enemy stack.";
	}

	if(!currentConsoleMsg.empty())
		ENGINE->statusbar()->clearIfMatching(currentConsoleMsg);
	ENGINE->statusbar()->write(message);
	currentConsoleMsg = std::move(message);
}

void BattleActionsController::selectSoulChainTarget(const BattleHex & clickedHex)
{
	if(!soulChainTargetSelectionModeActive())
		return;
	if(!soulChainSelectionContextIsCurrent())
	{
		updateSoulChainSelectionStatus(clickedHex);
		return;
	}

	const auto * target = getStackForHex(clickedHex);
	if(target && soulChainTargetIsLegal(target->unitId()))
		soulChainSelectedUnitIds.push_back(target->unitId());

	if(owner.windowObject)
		owner.windowObject->updateBattleTargetSelectionControls();
	updateSoulChainSelectionStatus(clickedHex);
	ENGINE->windows().totalRedraw();
}

void BattleActionsController::confirmSoulChainTargets()
{
	if(!soulChainTargetSelectionModeActive())
		return;

	if(!soulChainTargetsAreLegal(soulChainSelectedUnitIds))
	{
		if(owner.windowObject)
			owner.windowObject->updateBattleTargetSelectionControls();
		updateSoulChainSelectionStatus(BattleHex::INVALID);
		return;
	}

	BattleAction action = *heroSpellToCast;
	action.target.clear();
	for(const auto unitId : soulChainSelectedUnitIds)
	{
		const auto * target = owner.getBattle()->battleGetUnitByID(unitId);
		if(!target)
		{
			updateSoulChainSelectionStatus(BattleHex::INVALID);
			return;
		}
		action.aimToUnit(target);
	}

	if(submitHeroSpellAction(action))
		endCastingSpell();
}

void BattleActionsController::undoSoulChainTarget()
{
	if(!soulChainTargetSelectionModeActive() || soulChainSelectedUnitIds.empty())
		return;

	soulChainSelectedUnitIds.pop_back();
	if(owner.windowObject)
		owner.windowObject->updateBattleTargetSelectionControls();
	updateSoulChainSelectionStatus(BattleHex::INVALID);
	ENGINE->fakeMouseMove();
	ENGINE->windows().totalRedraw();
}
