/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "ItemFallenEnemies.h"

#include "../CGameHandler.h"

#include "../../lib/CStack.h"
#include "../../lib/battle/CBattleInfoCallback.h"
#include "../../lib/battle/IBattleState.h"
#include "../../lib/battle/resistance/DamageClassification.h"
#include "../../lib/bonuses/BonusParameters.h"
#include "../../lib/bonuses/BonusSelector.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/networkPacks/PacksForClient.h"
#include "../../lib/networkPacks/PacksForClientBattle.h"
#include "../../lib/networkPacks/SetStackEffect.h"
#include "../../lib/spells/ItemSpellRules.h"

namespace itemFallenEnemies
{
namespace
{
const std::string DREAD = "executionDread";

void tell(CGameHandler & handler, const CBattleInfoCallback & battle, MetaString line)
{
	BattleLogMessage message;
	message.battleID = battle.getBattle()->getBattleID();
	message.lines.push_back(std::move(line));
	handler.sendAndApply(message);
}

/// The first fallen enemy that this item has not counted yet.
const battle::Unit * uncounted(const CBattleInfoCallback & battle, BattleSide side, BonusType item)
{
	const auto counted = Selector::type()(item).And(Selector::sourceTypeSel(BonusSource::OTHER));
	const auto fallen = battle.battleGetUnitsIf([side, &counted](const battle::Unit * unit)
	{
		return unit->unitSide() != side && unit->isDead() && !unit->isGhost() && !unit->isSummoned() && !unit->isClone()
			&& !unit->hasBonusOfType(BonusType::SIEGE_WEAPON) && !unit->hasBonus(counted);
	});
	return fallen.empty() ? nullptr : fallen.front();
}

void count(CGameHandler & handler, const CBattleInfoCallback & battle, const battle::Unit & unit, BonusType item)
{
	SetStackEffect marker;
	marker.battleID = battle.getBattle()->getBattleID();
	marker.toAdd.emplace_back(unit.unitId(), std::vector<Bonus>{Bonus(BonusDuration::ONE_BATTLE, item, BonusSource::OTHER, 0, BonusSourceID())});
	handler.sendAndApply(marker);
}

void raise(CGameHandler & handler, const CBattleInfoCallback & battle, BattleSide side, const battle::Unit & fallen, int32_t percent)
{
	static const CreatureID SKELETON(CreatureID::decode("core:skeleton"));
	const int64_t raised = int64_t{fallen.unitBaseAmount()} * percent / 100;
	const auto place = battle.getAvailableHex(SKELETON.toCreature(), side, fallen.getPosition());
	if(!fallen.hasBonusOfType(BonusType::LIVING) || raised < 1 || !place.isValid())
		return;
	battle::UnitInfo info;
	info.id = battle.battleNextUnitId();
	info.count = static_cast<int32_t>(raised);
	info.type = SKELETON;
	info.side = side;
	info.position = place;
	info.summoned = true;
	BattleUnitsChanged changed;
	changed.battleID = battle.getBattle()->getBattleID();
	changed.changedStacks.emplace_back(info.id, UnitChanges::EOperation::ADD);
	info.save(changed.changedStacks.back().data);
	changed.changedStacks.emplace_back(fallen.unitId(), UnitChanges::EOperation::REMOVE);
	handler.sendAndApply(changed);
	MetaString line;
	line.appendTextID("new-horizons.artifact.vigilRises");
	line.replaceNumber(raised);
	line.replaceName(SKELETON, raised);
	tell(handler, battle, std::move(line));
}

void settleSide(CGameHandler & handler, const CBattleInfoCallback & battle, BattleSide side, const CGHeroInstance & hero)
{
	if(const int32_t mana = hero.valOfBonuses(BonusType::MANA_FROM_FALLEN); mana > 0)
		while(const auto * fallen = uncounted(battle, side, BonusType::MANA_FROM_FALLEN))
		{
			count(handler, battle, *fallen, BonusType::MANA_FROM_FALLEN);
			handler.restoreSpellPoints(hero.id, mana);
			MetaString line;
			line.appendTextID("new-horizons.artifact.scytheMana");
			line.replaceNumber(mana);
			tell(handler, battle, std::move(line));
		}
	if(const int32_t percent = std::clamp(hero.valOfBonuses(BonusType::FALLEN_ENEMIES_RISE), 0, 100); percent > 0)
		while(const auto * fallen = uncounted(battle, side, BonusType::FALLEN_ENEMIES_RISE))
		{
			count(handler, battle, *fallen, BonusType::FALLEN_ENEMIES_RISE);
			raise(handler, battle, side, *fallen, percent);
		}
	if(itemSpellRules::firstSpellWaits(hero) && !battle.getBattle()->getUsedSpells(side).empty())
	{
		GiveBonus spent(GiveBonus::ETarget::OBJECT, hero.id,
			Bonus(BonusDuration::ONE_BATTLE, BonusType::FIRST_SPELL_POWER, BonusSource::OTHER, 0, BonusSourceID()));
		handler.giveHeroBonus(&spent);
	}
}

const battle::Unit * sweepTarget(const CBattleInfoCallback & battle, const battle::Unit & attacker,
	const battle::Unit & defender, const BattleAttack & attack)
{
	const battle::Unit * result = nullptr;
	for(const auto * unit : battle.battleAdjacentUnits(&defender))
	{
		if(!unit->isValidTarget(false) || !battle.battleMatchOwner(&attacker, unit)
			|| std::ranges::any_of(attack.bsa, [unit](const auto & hit) { return hit.stackAttacked == unit->unitId(); }))
			continue;
		if(!result || unit->getAvailableHealth() > result->getAvailableHealth()
			|| (unit->getAvailableHealth() == result->getAvailableHealth() && unit->unitId() < result->unitId()))
			result = unit;
	}
	return result;
}

void sweep(CGameHandler & handler, const CBattleInfoCallback & battle, const battle::Unit & attacker,
	const battle::Unit & defender, const BattleAttack & attack)
{
	const int64_t percent = std::clamp(attacker.valOfBonuses(BonusType::MELEE_SWEEP), 0, 100);
	const auto primary = std::ranges::find_if(attack.bsa, [&defender](const auto & hit) { return hit.stackAttacked == defender.unitId(); });
	if(percent <= 0 || primary == attack.bsa.end() || primary->damageAmount * percent < 100)
		return;
	const auto * second = sweepTarget(battle, attacker, defender, attack);
	if(!second)
		return;
	const battle::DamageContext context{battle::DamageClass::MELEE, battle::DamageOrigin::OTHER};
	BattleStackAttacked hit;
	hit.attackerID = attacker.unitId();
	hit.stackAttacked = second->unitId();
	hit.damageAmount = primary->damageAmount * percent / 100;
	CStack::prepareAttacked(hit, handler.getRandomGenerator(), second->acquireState(), battle::damageKind(context),
		false, false, battle::DamageProvenance::OTHER, nullptr, &context);
	const auto dealt = hit.damageAmount;
	StacksInjured injury;
	injury.battleID = battle.getBattle()->getBattleID();
	injury.stacks.push_back(std::move(hit));
	handler.sendAndApply(injury);
	MetaString line;
	line.appendTextID("new-horizons.artifact.sweep");
	line.replaceNumber(dealt);
	line.replaceName(second->creatureId(), second->getCount());
	tell(handler, battle, std::move(line));
}

void spreadDread(CGameHandler & handler, const CBattleInfoCallback & battle, const battle::Unit & attacker, const BattleAttack & attack)
{
	const auto * hero = battle.battleGetOwnerHero(&attacker);
	const auto item = hero ? hero->getFirstBonus(Selector::type()(BonusType::EXECUTION_DREAD)) : nullptr;
	if(!item)
		return;
	const auto executions = std::ranges::count_if(attack.bsa, [&](const auto & hit)
	{
		const auto * unit = battle.battleGetUnitByID(hit.stackAttacked);
		return unit && hit.killed() && !hit.willRebirth() && !unit->isSummoned() && !unit->isClone()
			&& battle.battleMatchOwner(&attacker, unit);
	});
	if(executions <= 0)
		return;
	static const CSelector dread = Selector::type()(BonusType::MORALE).And(CSelector([](const Bonus * bonus) { return bonus->stacking == DREAD; }));
	const int32_t most = item->parameters ? item->parameters->toNumber() : std::numeric_limits<int32_t>::max();
	SetStackEffect effect;
	effect.battleID = battle.getBattle()->getBattleID();
	for(const auto * unit : battle.battleGetUnitsIf([](const battle::Unit * other) { return other->isValidTarget(false); }))
	{
		if(!battle.battleMatchOwner(&attacker, unit) || unit->hasBonusOfType(BonusType::SIEGE_WEAPON))
			continue;
		const auto present = unit->getFirstBonus(dread);
		const auto lost = std::min<int64_t>(most, (present ? -int64_t{present->val} : 0) + executions * item->val);
		if(present && -present->val == lost)
			continue;
		Bonus fear(BonusDuration::ONE_BATTLE, BonusType::MORALE, BonusSource::OTHER, static_cast<int32_t>(-lost), BonusSourceID());
		fear.stacking = DREAD;
		if(present)
			effect.toRemove.emplace_back(unit->unitId(), std::vector<Bonus>{*present});
		effect.toAdd.emplace_back(unit->unitId(), std::vector<Bonus>{fear});
	}
	if(effect.toAdd.empty())
		return;
	handler.sendAndApply(effect);
	MetaString line;
	line.appendTextID("new-horizons.artifact.dread");
	tell(handler, battle, std::move(line));
}
}

void settle(CGameHandler & handler, const CBattleInfoCallback & battle)
{
	for(const auto side : {BattleSide::ATTACKER, BattleSide::DEFENDER})
		if(const auto * hero = battle.battleGetFightingHero(side))
			settleSide(handler, battle, side, *hero);
}

void afterMelee(CGameHandler & handler, const CBattleInfoCallback & battle, const battle::Unit & attacker,
	const battle::Unit & defender, const BattleAttack & attack)
{
	if(attacker.mayHaveBonusType(BonusType::MELEE_SWEEP))
		sweep(handler, battle, attacker, defender, attack);
	spreadDread(handler, battle, attacker, attack);
}
}
