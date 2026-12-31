/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "BattleElementalTides.h"
#include "../CGameHandler.h"
#include "../../lib/CStack.h"
#include "../../lib/battle/CBattleInfoCallback.h"
#include "../../lib/battle/IBattleState.h"
#include "../../lib/battle/NewHorizonsElementalTides.h"
#include "../../lib/battle/StrikeAftermath.h"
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

void logTideLine(CGameHandler & game, const CBattleInfoCallback & battle, MetaString line)
{
	BattleLogMessage message;
	message.battleID = battle.getBattle()->getBattleID();
	message.lines.push_back(std::move(line));
	game.sendAndApply(message);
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
	if(!attacker)
		return;
	std::vector<strikeAftermath::Hit> landed;
	for(const auto & hit : hits)
		landed.push_back({hit.stackAttacked, hit.damageAmount});
	const auto debuffs = strikeAftermath::tideDebuffs(battle, *attacker, defender, landed, melee, counter,
		[&battle](uint32_t unit) -> const battle::Unit * { return battle.battleGetStackByID(unit, true); });
	for(const auto & debuff : debuffs)
	{
		SetStackEffect effect;
		effect.battleID = battle.getBattle()->getBattleID();
		effect.toAdd.emplace_back(debuff.unit, debuff.bonuses);
		game.sendAndApply(effect);
		const auto * target = battle.battleGetStackByID(debuff.unit, false);
		MetaString line;
		using Kind = strikeAftermath::TideDebuff::Kind;
		line.appendRawString(debuff.kind == Kind::WATER_SLOW
			? "The Water Tide slows %s: Initiative -%d% until its next activation, Speed -%d% through it."
			: debuff.kind == Kind::EMBER_WAKE ? "Ember Wake lowers %s's Defense by %d% until its next activation."
			: "Riptide slows %s: Initiative -%d% until its next activation, Speed -%d% through it.");
		target->addNameReplacement(line, target->getCount());
		line.replaceNumber(debuff.percent);
		if(debuff.kind != Kind::EMBER_WAKE)
			line.replaceNumber(debuff.percent);
		logTideLine(game, battle, std::move(line));
	}
}
}
