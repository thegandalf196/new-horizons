/*
 * HeroOrderEffects.cpp, part of VCMI engine
 * Authors: listed in file AUTHORS in main folder
 * License: GNU General Public License v2.0 or later; see license.txt.
 */
#include "StdInc.h"
#include "HeroOrderEffects.h"
#include "CBattleInfoCallback.h"
#include "IBattleState.h"
#include "NewHorizonsCombatSkills.h"
#include "NewHorizonsDiscipline.h"
#include "NewHorizonsFrozen.h"
#include "NewHorizonsOffense.h"
#include "Unit.h"
#include "NewHorizonsWarcast.h"
#include "../bonuses/BonusCustomTypes.h"
#include "../bonuses/BonusList.h"
#include "../bonuses/BonusSelector.h"
#include "../spells/CSpellHandler.h"
#include "../mapObjects/CGHeroInstance.h"

namespace heroCommands
{
std::optional<PreparedOrderEffects> prepareOrderEffects(const CBattleInfoCallback & battle,
	BattleSide side, HeroCommand command, const std::vector<uint32_t> & targets)
{
	const auto order = battle.battlePrepareHeroOrderState(side, command, targets);
	if(!order)
		return {};
	PreparedOrderEffects result{side, *order, {}};
	if(command == HeroCommand::FOCUS_FIRE)
	{
		result.focusFire = battle.battlePrepareFocusFireState(side, order->primaryTargetUnitId);
		if(!result.focusFire)
			return {};
	}
	return result;
}

namespace
{
constexpr auto SECOND_WIND_MARK = "secondWindGiven";

BonusSourceID commandSource(HeroCommand command)
{
	return BonusSourceID(BonusCustomSource(static_cast<int32_t>(command)));
}

/// Feint: nobody strikes back at this stack while the Order lasts.
std::vector<Bonus> unansweredBonuses(const HeroOrderState & order)
{
	std::vector<Bonus> result;
	for(const auto type : {BonusType::BLOCKS_RETALIATION, BonusType::BLOCKS_RANGED_RETALIATION})
	{
		Bonus bonus(BonusDuration::N_TURNS, type, BonusSource::HERO_COMMAND, 1, commandSource(HeroCommand::FEINT));
		bonus.turnsRemain = order.effectRounds();
		result.push_back(std::move(bonus));
	}
	return result;
}

/// A side has one record of each Order. Given to another stack while the first still keeps it, the Order leaves the first
/// with all its parts.
void takeFromFormerHolders(IssuedOrderGrants & result, const CBattleInfoCallback & battle, BattleSide side, HeroCommand command)
{
	IssuedOrderGrants::Batch batch;
	const auto ownPart = Selector::source(BonusSource::HERO_COMMAND, commandSource(command));
	for(const auto * unit : battle.battleGetUnitsIf([&](const battle::Unit * candidate)
		{ return candidate->alive() && battle.battleGetOwner(candidate) == battle.sideToPlayer(side); }))
	{
		std::vector<Bonus> parts;
		const auto found = unit->getBonuses(ownPart);
		for(const auto & bonus : *found)
			parts.push_back(*bonus);
		if(!parts.empty())
			batch.emplace_back(unit->unitId(), std::move(parts));
	}
	if(!batch.empty())
		result.removals.push_back(std::move(batch));
}

Bonus secondWindMark()
{
	Bonus mark(BonusDuration::N_TURNS, BonusType::NONE, BonusSource::HERO_COMMAND, 0, commandSource(HeroCommand::SECOND_WIND));
	mark.turnsRemain = 2;
	mark.stacking = SECOND_WIND_MARK;
	return mark;
}
}

bool canStrikeFirst(const battle::Unit & unit)
{
	return !unit.hasBonusOfType(BonusType::NOT_ACTIVE) && !unit.hasBonusOfType(BonusType::NO_RETALIATION)
		&& !newHorizonsFrozen::isFrozen(unit);
}

bool hadSecondWind(const battle::Unit & unit)
{
	return unit.hasBonus(CSelector([](const Bonus * bonus)
	{
		return bonus->type == BonusType::NONE && bonus->source == BonusSource::HERO_COMMAND
			&& bonus->stacking == SECOND_WIND_MARK;
	}));
}

IssuedOrderGrants prepareIssuedOrderGrants(const CBattleInfoCallback & battle,
	BattleSide side, const HeroOrderState & order)
{
	IssuedOrderGrants result;
	appendSustainingGrants(result, battle, side, order);
	const auto * hero = battle.battleGetFightingHero(side);
	if(order.carriedForWholeRound())
		takeFromFormerHolders(result, battle, side, order.command);
	if(order.command == HeroCommand::FEINT)
		result.batches.push_back({{order.primaryTargetUnitId, unansweredBonuses(order)}});
	if(order.command == HeroCommand::STAND_READY && hero && hero->hasActivePerk(newHorizonsOffense::SKILL, newHorizonsOffense::VENGEANCE))
		result.batches.push_back({{order.primaryTargetUnitId, {newHorizonsOffense::vengeanceRetaliationBonus(order.effectRounds())}}});
	if(order.command == HeroCommand::SECOND_WIND)
		result.batches.push_back({{order.primaryTargetUnitId, {secondWindMark()}}});
	if(order.command == HeroCommand::HOLD_THE_LINE && newHorizonsDiscipline::hasHoldFast(hero))
	{
		IssuedOrderGrants::Batch batch;
		std::set<uint32_t> added;
		for(const auto & anchor : order.anchors)
		{
			if(!added.insert(anchor.unitId).second)
				continue;
			const auto * unit = battle.battleGetUnitByID(anchor.unitId);
			if(!unit || !unit->alive() || unit->isGhost()
				|| battle.battleGetOwner(unit) != battle.sideToPlayer(side)
				|| !newHorizonsCombatSkills::isOrdinaryCreatureAttacker(unit))
				continue;
			++result.holdFastRecipientCount;
			if(!unit->hasBonus(newHorizonsDiscipline::holdFastMoraleFloorBonusSelector()))
				batch.emplace_back(unit->unitId(), std::vector<Bonus>{newHorizonsDiscipline::holdFastMoraleFloorBonus()});
		}
		if(!batch.empty())
			result.batches.push_back(std::move(batch));
	}
	return result;
}

void appendSustainingGrants(IssuedOrderGrants & result, const CBattleInfoCallback & battle,
	BattleSide side, const HeroOrderState & order)
{
	if(order.warcast.recipients.empty()
		|| !newHorizonsWarcast::hasPerk(battle.battleGetFightingHero(side), newHorizonsWarcast::SUSTAINING_COMMAND))
		return;
	const auto owner = battle.sideToPlayer(side);
	IssuedOrderGrants::Batch removals;
	IssuedOrderGrants::Batch additions;
	for(const auto & entry : order.warcast.recipients)
	{
		const auto * unit = battle.battleGetUnitByID(entry.unitId);
		if(!unit || !unit->alive())
			continue;
		std::vector<Bonus> expiring;
		std::vector<Bonus> extended;
		const auto effects = unit->getBonuses(Selector::sourceTypeSel(BonusSource::SPELL_EFFECT));
		for(const auto & effect : *effects)
		{
			if(!Bonus::NTurns(effect.get()) || effect->turnsRemain != 1
				|| effect->spellCasterOwner != owner || effect->abilityDescriptor)
				continue;
			const auto spell = effect->sid.as<SpellID>();
			if(!spell.hasValue() || !spell.toSpell()->isPositive())
				continue;
			const auto marker = newHorizonsWarcast::sustainedMarker(*effect);
			if(unit->hasBonus(CSelector([&marker](const Bonus * bonus)
				{ return newHorizonsWarcast::isSustainedMarker(bonus) && bonus->stacking == marker.stacking; }))
				|| std::any_of(extended.begin(), extended.end(), [&](const Bonus & bonus)
				{ return bonus.stacking == marker.stacking; }))
				continue;
			// Every component of this spell on the stack expires together and is extended together.
			for(const auto & component : *effects)
				if(component->sid == effect->sid && Bonus::NTurns(component.get())
					&& component->turnsRemain == 1 && component->spellCasterOwner == owner)
				{
					expiring.push_back(*component);
					auto copy = *component;
					copy.turnsRemain = 2;
					extended.push_back(copy);
				}
			auto lasting = marker;
			lasting.turnsRemain = 2;
			extended.push_back(lasting);
			++result.sustainedEffectCount;
		}
		if(!expiring.empty())
		{
			removals.emplace_back(entry.unitId, std::move(expiring));
			additions.emplace_back(entry.unitId, std::move(extended));
		}
	}
	if(!removals.empty())
	{
		result.removals.push_back(std::move(removals));
		result.batches.push_back(std::move(additions));
	}
}

void applyIssuedOrderGrants(IBattleState & state, const IssuedOrderGrants & grants)
{
	for(const auto & batch : grants.removals)
		for(const auto & [id, bonuses] : batch)
			state.removeUnitBonus(id, bonuses);
	for(const auto & batch : grants.batches)
		for(const auto & [id, bonuses] : batch)
			state.addUnitBonus(id, bonuses);
}
}
