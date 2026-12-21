/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "BattleTentTargeting.h"
#include "BattleActionsController.h"
#include "BattleInterface.h"
#include "BattleStacksController.h"
#include "TentRiderPresentation.h"
#include "../GameEngine.h"
#include "../GameInstance.h"
#include "../gui/CursorHandler.h"
#include "../../lib/CStack.h"
#include "../../lib/battle/BattleAction.h"
#include "../../lib/battle/CBattleInfoCallback.h"
#include "../../lib/battle/CPlayerBattleCallback.h"
#include "../../lib/battle/tentActions/TentMultiTargetPlan.h"
#include "../../lib/texts/CGeneralTextHandler.h"
#include "../../lib/texts/MetaString.h"

namespace
{
using tentActions::Kind;

std::string formatHealSummary(const tentActions::MultiTargetPlan & plan)
{
	std::string text = "+" + std::to_string(plan.totalHealedHP()) + " HP";
	if(plan.totalRestoredCount() > 0)
		text += " (" + std::to_string(plan.totalRestoredCount()) + " restored)";
	return text;
}

std::string areaStatus(const tentActions::MultiTargetPlan & plan)
{
	if(plan.kind == Kind::GROVE_SANCTUARY)
		return "Grove Sanctuary: treat " + std::to_string(plan.heals.size()) + " "
			+ (plan.heals.size() == 1 ? "stack" : "stacks") + " (" + formatHealSummary(plan) + ")";

	std::string text = "Embalmer's Pavilion:";
	if(!plan.heals.empty())
		text += " restore " + formatHealSummary(plan) + " (" + std::to_string(plan.heals.size()) + " Undead)";
	if(!plan.damages.empty())
	{
		if(!plan.heals.empty())
			text += ",";
		// Each living stack meets its own Magic Resistance, so the amounts may differ.
		const auto [low, high] = std::ranges::minmax_element(plan.damages, {}, &tentActions::DamageEntry::damage);
		text += " deal " + std::to_string(low->damage)
			+ (high->damage != low->damage ? "-" + std::to_string(high->damage) : std::string())
			+ " damage (" + std::to_string(plan.damages.size()) + " living)";
	}
	return text;
}

std::string painAltarStatus(const CBattleInfoCallback & battle, const tentActions::Context & ctx,
	std::optional<uint32_t> selectedUnitId, const CStack * targetStack)
{
	if(!targetStack)
		return {};
	if(!selectedUnitId)
		return "Pain Altar: select " + targetStack->getName() + " as donor (up to "
			+ std::to_string(targetStack->getAvailableHealth() - 1) + " HP available)";
	const auto * donor = battle.battleGetUnitByID(*selectedUnitId);
	if(!donor)
		return {};
	const auto plan = tentActions::planMultiTarget(ctx, {battle::Destination(donor), battle::Destination(targetStack)});
	if(!plan.legal())
		return {};
	return "Pain Altar: sacrifice " + std::to_string(plan.donorSacrificeHP) + " HP to restore "
		+ formatHealSummary(plan) + " to " + targetStack->getName();
}

std::string apothecaryStatus(const CBattleInfoCallback & battle, const tentActions::Context & ctx,
	std::optional<uint32_t> selectedUnitId, const CStack * targetStack, const BattleHex & targetHex)
{
	if(!selectedUnitId)
	{
		if(!targetStack)
			return {};
		const auto plan = tentActions::planMultiTarget(ctx, {battle::Destination(targetStack)});
		const int32_t range = tentActions::effectiveApothecaryRange(ctx);
		std::string text = "Shadow Apothecary: select " + targetStack->getName();
		if(plan.totalHealedHP() > 0)
			text += " (" + formatHealSummary(plan) + ")";
		if(range > 0)
			text += " · relocate up to " + std::to_string(range) + (range == 1 ? " hex" : " hexes");
		return text;
	}
	const auto * patient = battle.battleGetUnitByID(*selectedUnitId);
	if(!patient)
		return {};
	const bool inPlace = targetStack == patient || targetHex == patient->getPosition();
	battle::Target target{battle::Destination(patient)};
	if(!inPlace)
		target.emplace_back(targetHex);
	const auto plan = tentActions::planMultiTarget(ctx, target);
	if(!plan.legal())
		return {};
	if(inPlace)
		return "Shadow Apothecary: treat in place (" + formatHealSummary(plan) + ")";
	if(plan.totalHealedHP() > 0)
		return "Shadow Apothecary: treat (" + formatHealSummary(plan) + ") and relocate here";
	return "Shadow Apothecary: relocate here";
}

std::string elementalSanctuaryStatus(const tentActions::Context & ctx, const CStack * targetStack)
{
	if(!targetStack)
		return {};
	const auto plan = tentActions::planMultiTarget(ctx, {battle::Destination(targetStack)});
	if(!plan.legal())
		return {};
	std::string text = "Elemental Sanctuary: treat " + targetStack->getName();
	if(plan.heals.size() > 1 || (plan.heals.size() == 1 && plan.heals.front().unitId != targetStack->unitId()))
		text += " and allied Elementals";
	return text + " (" + formatHealSummary(plan) + ")";
}
}

BattleTentTargeting::BattleTentTargeting(BattleInterface & owner)
	: owner(owner)
{
}

void BattleTentTargeting::reset()
{
	selectedUnitId.reset();
}

bool BattleTentTargeting::cancelSelection()
{
	if(!selectedUnitId)
		return false;
	selectedUnitId.reset();
	ENGINE->fakeMouseMove();
	return true;
}

bool BattleTentTargeting::isLegal(const CStack * healer, const CStack * targetStack,
	bool targetStackOwned, const BattleHex & targetHex) const
{
	const auto battle = owner.getBattle();
	if(!battle)
		return false;
	if(battle->battleGetFirstAidStructureRepairPreview(healer, battle->battleHexToWallPart(targetHex)).repairedHP() > 0)
		return true;
	if(!healer || !healer->isFirstAidTent())
		return targetStack && targetStackOwned && targetStack->canBeHealed();
	if(targetStack && battle->battleCanRepairWarMachine(healer, targetStack))
		return true;
	const auto ctx = tentActions::context(*battle, healer);
	if(!ctx || !tentActions::isMultiTargetKind(ctx->kind))
		return targetStack && targetStackOwned && battle->battleCanHealWithFirstAidTent(healer, targetStack);

	if(tentActions::isAreaKind(ctx->kind))
		return targetHex.isAvailable() && tentActions::planMultiTarget(*ctx, {battle::Destination(targetHex)}).legal();
	if(ctx->kind == Kind::ELEMENTAL_SANCTUARY)
		return targetStack && targetStackOwned
			&& tentActions::planMultiTarget(*ctx, {battle::Destination(targetStack)}).legal();
	if(!selectedUnitId)
		return targetStack && targetStackOwned && tentActions::validFirstStep(*ctx, *targetStack);

	const auto * first = battle->battleGetUnitByID(*selectedUnitId);
	if(!first)
		return false;
	if(ctx->kind == Kind::PAIN_ALTAR)
		return targetStack
			&& tentActions::planMultiTarget(*ctx, {battle::Destination(first), battle::Destination(targetStack)}).legal();
	if(targetStack == first || targetHex == first->getPosition())
		return tentActions::planMultiTarget(*ctx, {battle::Destination(first)}).legal();
	return targetHex.isAvailable()
		&& tentActions::planMultiTarget(*ctx, {battle::Destination(first), battle::Destination(targetHex)}).legal();
}

void BattleTentTargeting::realize(const CStack * healer, const CStack * targetStack, const BattleHex & targetHex)
{
	const auto battle = owner.getBattle();
	const auto ctx = battle && healer && healer->isFirstAidTent() ? tentActions::context(*battle, healer) : std::nullopt;
	const bool repair = battle && (battle->battleGetFirstAidStructureRepairPreview(healer,
		battle->battleHexToWallPart(targetHex)).repairedHP() > 0
		|| (targetStack && battle->battleCanRepairWarMachine(healer, targetStack)));
	if(!ctx || repair || !tentActions::isMultiTargetKind(ctx->kind))
	{
		reset();
		owner.giveCommand(EActionType::STACK_HEAL, targetHex);
		return;
	}

	auto sendAction = [&](BattleAction action)
	{
		reset();
		owner.sendCommand(action, healer);
	};
	BattleAction action;
	action.side = healer->unitSide();
	action.stackNumber = healer->unitId();
	action.actionType = EActionType::STACK_HEAL;

	if(tentActions::isAreaKind(ctx->kind))
	{
		action.aimToHex(targetHex);
		sendAction(action);
		return;
	}
	if(ctx->kind == Kind::ELEMENTAL_SANCTUARY && targetStack)
	{
		action.aimToUnit(targetStack);
		sendAction(action);
		return;
	}
	if(!selectedUnitId)
	{
		if(!targetStack || !tentActions::validFirstStep(*ctx, *targetStack))
			return;
		if(ctx->kind == Kind::SHADOW_APOTHECARY && tentActions::validApothecaryDestinations(*ctx, *targetStack).empty())
		{
			action.aimToUnit(targetStack);
			sendAction(action);
			return;
		}
		selectedUnitId = targetStack->unitId();
		ENGINE->fakeMouseMove();
		return;
	}
	const auto * first = battle->battleGetUnitByID(*selectedUnitId);
	if(!first)
	{
		reset();
		return;
	}
	action.aimToUnit(first);
	if(ctx->kind == Kind::PAIN_ALTAR)
	{
		if(!targetStack)
			return;
		action.aimToUnit(targetStack);
	}
	else if(targetStack != first && targetHex != first->getPosition())
		action.aimToHex(targetHex);
	sendAction(action);
}

std::string BattleTentTargeting::statusMessage(const CStack * healer, const CStack * targetStack,
	const BattleHex & targetHex, int lineWidth) const
{
	const auto battle = owner.getBattle();
	if(!battle)
		return {};
	const auto repair = battle->battleGetFirstAidStructureRepairPreview(healer, battle->battleHexToWallPart(targetHex));
	if(repair.repairedHP() > 0)
	{
		auto text = MetaString::createFromTextID("new-horizons.combat.firstAid.structureRepair");
		text.replaceRawString(std::to_string(repair.repairedHP()));
		text.replaceRawString(std::to_string(repair.replacementHP));
		text.replaceRawString(std::to_string(battle->getWallStructuralMaximumHP(repair.part)));
		return text.toString(&GAME->translator());
	}
	if(!healer || !healer->isFirstAidTent())
	{
		if(!targetStack)
			return {};
		const auto hp = battle->getFirstAidHealValue(owner.currentHero(), targetStack);
		return "Heal " + targetStack->getName() + " (+" + std::to_string(hp) + " HP)";
	}
	const auto ctx = tentActions::context(*battle, healer);
	if(!ctx || !tentActions::isMultiTargetKind(ctx->kind)
		|| (targetStack && battle->battleCanRepairWarMachine(healer, targetStack)))
		return tentRiderPresentation::preview(*battle, healer, targetStack, lineWidth);

	if(tentActions::isAreaKind(ctx->kind))
		return areaStatus(tentActions::planMultiTarget(*ctx, {battle::Destination(targetHex)}));
	if(ctx->kind == Kind::PAIN_ALTAR)
		return painAltarStatus(*battle, *ctx, selectedUnitId, targetStack);
	if(ctx->kind == Kind::SHADOW_APOTHECARY)
		return apothecaryStatus(*battle, *ctx, selectedUnitId, targetStack, targetHex);
	return elementalSanctuaryStatus(*ctx, targetStack);
}

std::string BattleTentTargeting::blockedMessage(const CStack * healer) const
{
	if(!selectedUnitId || !owner.getBattle())
		return {};
	const auto ctx = tentActions::context(*owner.getBattle(), healer);
	if(!ctx)
		return {};
	if(ctx->kind == Kind::PAIN_ALTAR)
		return "Choose an injured friendly stack to restore (right-click to cancel).";
	if(ctx->kind == Kind::SHADOW_APOTHECARY)
		return "Choose a destination hex or click the stack again to treat in place (right-click to cancel).";
	return {};
}

void BattleTentTargeting::setCursor(const CStack * healer, const BattleHex & targetHex) const
{
	if(selectedUnitId && owner.getBattle())
	{
		if(const auto ctx = tentActions::context(*owner.getBattle(), healer))
		{
			if(ctx->kind == Kind::PAIN_ALTAR)
			{
				ENGINE->cursor().set(Cursor::Combat::SACRIFICE);
				return;
			}
			if(ctx->kind == Kind::SHADOW_APOTHECARY)
			{
				const auto * first = owner.getBattle()->battleGetUnitByID(*selectedUnitId);
				const bool inPlace = first && first->getHexes().contains(targetHex);
				ENGINE->cursor().set(inPlace ? Cursor::Combat::HEAL : Cursor::Combat::TELEPORT);
				return;
			}
		}
	}
	ENGINE->cursor().set(Cursor::Combat::HEAL);
}

BattleTentTargeting::HighlightSet BattleTentTargeting::highlights(const CStack * healer,
	const BattleHex & hoveredHex) const
{
	HighlightSet result;
	const auto battle = owner.getBattle();
	if(!battle || !healer || !healer->isFirstAidTent())
		return result;
	const auto ctx = tentActions::context(*battle, healer);
	if(!ctx || !tentActions::isMultiTargetKind(ctx->kind))
		return result;

	if(tentActions::isAreaKind(ctx->kind))
	{
		if(!hoveredHex.isAvailable())
			return result;
		result.candidates = tentActions::areaHexes(hoveredHex);
		if(tentActions::planMultiTarget(*ctx, {battle::Destination(hoveredHex)}).legal())
			result.emphasis.insert(hoveredHex);
		return result;
	}
	if(ctx->kind == Kind::ELEMENTAL_SANCTUARY)
	{
		const auto * hovered = hoveredHex.isValid() ? battle->battleGetUnitByPos(hoveredHex, true) : nullptr;
		if(!hovered)
			return result;
		const auto plan = tentActions::planMultiTarget(*ctx, {battle::Destination(hovered)});
		if(!plan.legal())
			return result;
		for(const auto & hex : hovered->getHexes())
			result.emphasis.insert(hex);
		for(const auto & entry : plan.heals)
			if(entry.unitId != hovered->unitId())
				if(const auto * unit = battle->battleGetUnitByID(entry.unitId))
					for(const auto & hex : unit->getHexes())
						result.candidates.insert(hex);
		return result;
	}
	if(!selectedUnitId)
		return result;
	const auto * first = battle->battleGetUnitByID(*selectedUnitId);
	if(!first)
		return result;
	for(const auto & hex : first->getHexes())
		result.emphasis.insert(hex);
	if(ctx->kind == Kind::PAIN_ALTAR)
	{
		for(const auto * recipient : tentActions::validPainAltarRecipients(*ctx, *first))
			for(const auto & hex : recipient->getHexes())
				result.candidates.insert(hex);
	}
	else if(ctx->kind == Kind::SHADOW_APOTHECARY)
	{
		result.candidates = tentActions::validApothecaryDestinations(*ctx, *first);
		if(hoveredHex.isValid() && result.candidates.contains(hoveredHex))
			result.emphasis.insert(hoveredHex);
	}
	return result;
}

std::pair<BattleHexArray, BattleHexArray> BattleActionsController::getTentTargetingHighlights(
	const BattleHex & hoveredHex) const
{
	if(heroSpellcastingModeActive() || heroOrderTargetingModeActive() || creatureSpellcastingModeActive())
		return {};
	const auto set = tentTargeting->highlights(owner.stacksController->getActiveStack(), hoveredHex);
	return {set.candidates, set.emphasis};
}
