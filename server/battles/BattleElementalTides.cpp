/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "BattleElementalTides.h"
#include "../CGameHandler.h"
#include "../../lib/CStack.h"
#include "../../lib/battle/CBattleInfoCallback.h"
#include "../../lib/battle/IBattleState.h"
#include "../../lib/battle/NewHorizonsElementalTides.h"
#include "../../lib/battle/resistance/ResistanceBonusBridge.h"
#include "../../lib/bonuses/BonusList.h"
#include "../../lib/networkPacks/PacksForClientBattle.h"
#include "../../lib/networkPacks/SetStackEffect.h"
#include "../../lib/texts/MetaString.h"

namespace battleElementalTides
{
namespace
{
namespace tides = newHorizonsElementalTides;

bool carriesTideBonuses(const CStack & stack)
{
	return stack.hasBonus(CSelector(tides::isTideBonus), "newHorizonsElementalTides");
}

/// Skip a debuff the target already carries at least as strongly.
std::vector<Bonus> strongerDebuffs(const CStack & target, std::vector<Bonus> candidates)
{
	const auto existing = target.getBonuses(CSelector(tides::isTideDebuff));
	std::erase_if(candidates, [&existing](const Bonus & candidate)
	{
		return existing && std::ranges::any_of(*existing, [&candidate](const auto & bonus)
		{
			return bonus->stacking == candidate.stacking && bonus->type == candidate.type
				&& bonus->subtype == candidate.subtype && std::abs(bonus->val) >= std::abs(candidate.val);
		});
	});
	return candidates;
}

void logTideLine(CGameHandler & game, const CBattleInfoCallback & battle, MetaString line)
{
	BattleLogMessage message;
	message.battleID = battle.getBattle()->getBattleID();
	message.lines.push_back(std::move(line));
	game.sendAndApply(message);
}

void applyDebuff(CGameHandler & game, const CBattleInfoCallback & battle, const CStack & target,
	std::vector<Bonus> bonuses, const char * text, int percent)
{
	bonuses = strongerDebuffs(target, std::move(bonuses));
	if(bonuses.empty())
		return;
	SetStackEffect effect;
	effect.battleID = battle.getBattle()->getBattleID();
	effect.toAdd.emplace_back(target.unitId(), std::move(bonuses));
	game.sendAndApply(effect);
	MetaString line;
	line.appendRawString(text);
	target.addNameReplacement(line, target.getCount());
	line.replaceNumber(percent);
	logTideLine(game, battle, std::move(line));
}

void grantSwell(CGameHandler & game, const CBattleInfoCallback & battle, const CStack & stack, int64_t amount,
	SetStackEffect & markers)
{
	auto state = stack.acquireState();
	state->editHealth()->addTemporaryHitPoints(amount);
	BattleUnitsChanged update;
	update.battleID = battle.getBattle()->getBattleID();
	UnitChanges changed(stack.unitId(), UnitChanges::EOperation::UPDATE);
	changed.data = state->save();
	update.changedStacks.push_back(std::move(changed));
	game.sendAndApply(update);
	markers.toAdd.emplace_back(stack.unitId(), std::vector<Bonus>{tides::swellMarker(amount)});
}
}

void endRound(CGameHandler & game, const CBattleInfoCallback & battle)
{
	if(!tides::battleHasTides(battle))
		return;
	for(const auto * stack : battle.battleGetAllStacks(true))
	{
		const int64_t granted = stack && stack->alive() ? tides::swellGranted(*stack) : 0;
		if(granted <= 0)
			continue;
		auto state = stack->acquireState();
		const int64_t temporary = state->getHealth().getTemporaryHitPoints();
		const int64_t expired = std::min(temporary, granted);
		if(expired <= 0)
			continue;
		// Swell is absorbed before other temporary HP, so only its remainder expires.
		state->editHealth()->setTemporaryHitPoints(temporary - expired);
		BattleUnitsChanged update;
		update.battleID = battle.getBattle()->getBattleID();
		UnitChanges changed(stack->unitId(), UnitChanges::EOperation::UPDATE);
		changed.data = state->save();
		update.changedStacks.push_back(std::move(changed));
		game.sendAndApply(update);
	}
}

void beginRound(CGameHandler & game, const CBattleInfoCallback & battle)
{
	const int32_t round = battle.battleGetRound();
	const auto tide = tides::tideForRound(round);
	if(!tide || !tides::battleHasTides(battle))
		return;
	SetStackEffect effect;
	effect.battleID = battle.getBattle()->getBattleID();
	std::vector<std::pair<const CStack *, int64_t>> swells;
	for(const auto * stack : battle.battleGetAllStacks(true))
	{
		if(!stack || !stack->alive())
			continue;
		const auto profile = tides::unitProfile(battle, *stack);
		auto bonuses = tides::roundBonuses(profile, stack->creatureId(), round);
		resistance::appendEarthTideDefense(battle.getBattle()->getMagicRules(), bonuses);
		if(!bonuses.empty())
			effect.toAdd.emplace_back(stack->unitId(), std::move(bonuses));
		if(const auto swell = tides::swellHitPoints(profile, *stack, round); swell > 0)
			swells.emplace_back(stack, swell);
	}
	MetaString line;
	line.appendRawString("The %s Tide begins.");
	line.replaceRawString(*tide == tides::Tide::FIRE ? "Fire" : *tide == tides::Tide::AIR ? "Air"
		: *tide == tides::Tide::WATER ? "Water" : "Earth");
	logTideLine(game, battle, std::move(line));
	if(!effect.toAdd.empty())
		game.sendAndApply(effect);
	SetStackEffect markers;
	markers.battleID = effect.battleID;
	for(const auto & [stack, amount] : swells)
		grantSwell(game, battle, *stack, amount, markers);
	if(!markers.toAdd.empty())
		game.sendAndApply(markers);
}

void onActivation(CGameHandler & game, const CBattleInfoCallback & battle, const CStack & stack)
{
	const int32_t round = battle.battleGetRound();
	if(!tides::tideForRound(round) || !stack.alive() || carriesTideBonuses(stack))
		return;
	const auto profile = tides::unitProfile(battle, stack);
	if(profile.rank == 0)
		return;
	auto bonuses = tides::roundBonuses(profile, stack.creatureId(), round);
	resistance::appendEarthTideDefense(battle.getBattle()->getMagicRules(), bonuses);
	if(bonuses.empty())
		return;
	SetStackEffect effect;
	effect.battleID = battle.getBattle()->getBattleID();
	effect.toAdd.emplace_back(stack.unitId(), std::move(bonuses));
	game.sendAndApply(effect);
}

void afterAttack(CGameHandler & game, const CBattleInfoCallback & battle, const CStack * attacker,
	const CStack * defender, const std::vector<BattleStackAttacked> & hits, bool melee, bool counter)
{
	if(!attacker || !tides::battleHasTides(battle))
		return;
	std::vector<uint32_t> affected;
	for(const auto & hit : hits)
	{
		if(hit.damageAmount <= 0 || std::ranges::find(affected, hit.stackAttacked) != affected.end())
			continue;
		affected.push_back(hit.stackAttacked);
		const auto * target = battle.battleGetStackByID(hit.stackAttacked, true);
		if(!target)
			continue;
		const auto effects = tides::attackerHitEffects(battle, *attacker, *target);
		if(effects.slowPercent > 0)
			applyDebuff(game, battle, *target, tides::slowBonuses(effects.slowPercent),
				"The Water Tide slows %s: Speed and Initiative -%d% until its next activation.", effects.slowPercent);
		if(effects.emberWakePercent > 0)
			applyDebuff(game, battle, *target, tides::emberWakeBonuses(effects.emberWakePercent),
				"Ember Wake lowers %s's Defense by %d% until its next activation.", effects.emberWakePercent);
	}
	// Riptide answers the enemy's own melee attack, not a retaliation.
	if(defender && melee && !counter && attacker->alive())
		if(const int riptide = tides::riptidePercent(battle, *defender, *attacker); riptide > 0)
			applyDebuff(game, battle, *attacker, tides::slowBonuses(riptide),
				"Riptide slows %s: Speed and Initiative -%d% until its next activation.", riptide);
}
}
