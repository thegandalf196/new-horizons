/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "SupportMachineMarkers.h"
#include "BattleAttackInfo.h"
#include "BattleInfo.h"
#include "CBattleInfoCallback.h"
#include "../CStack.h"
#include "../CCreatureHandler.h"
#include "IBattleState.h"
#include "Unit.h"
#include "UnitShieldState.h"
#include "../entities/hero/NewHorizonsQuartermaster.h"
#include "../mapObjects/CGHeroInstance.h"
#include <algorithm>

namespace supportMachineMarkers
{
bool isMarkerMachine(const battle::Unit & unit)
{
	return unit.unitType() && (unit.isAmmoCart() || unit.isFirstAidTent());
}

int startingMarkers(const CGHeroInstance * hero, bool cart)
{
	using newHorizonsQuartermaster::Perk;
	const int supply = std::max(0, newHorizonsQuartermaster::supplyRating(hero));
	const auto perk = cart ? Perk::WellStocked : Perk::ReinforcedPavilion;
	const int historical = LEGACY_BASE_MARKERS + supply / SUPPLY_PER_MARKER
		+ (newHorizonsQuartermaster::hasPerk(hero, perk) ? 1 : 0);
	return newHorizonsQuartermaster::usesReinforcedMachines(hero)
		? historical * REINFORCED_MARKER_MULTIPLIER : historical;
}

std::shared_ptr<Bonus> capacityBonus(int extra)
{
	auto bonus = std::make_shared<Bonus>(BonusDuration::ONE_BATTLE, BonusType::STACK_HEALTH, BonusSource::SECONDARY_SKILL, extra,
		BonusSourceID(SecondarySkill(SecondarySkill::decode("new-horizons:quartermaster"))));
	bonus->stacking = CAPACITY_STACKING;
	return bonus;
}

int64_t markerLoss(int64_t amount, const battle::DamageContext * context, bool alreadyMarkedThisAction)
{
	(void)alreadyMarkedThisAction;
	if(amount <= 0 || (context && context->origin == battle::DamageOrigin::PERIODIC))
		return 0;
	const int markers = context ? std::max<int>(1, context->machineMarkers) : 1;
	return markers;
}

float aiTargetValue(const battle::Unit & machine, uint64_t markersRemoved)
{
	const auto left = machine.getFirstHPleft();
	const auto maximum = std::max<int64_t>(1, machine.getMaxHealth());
	if(left <= 0 || markersRemoved == 0 || machine.hasSparePart())
		return 0.0f;
	const auto removed = std::min<int64_t>(left, static_cast<int64_t>(markersRemoved));
	const float worth = machine.unitType() ? machine.unitType()->getAIValue() / 10.0f : 0.0f;
	return worth * (0.5f * static_cast<float>(removed) / static_cast<float>(maximum) + (removed >= left ? 0.5f : 0.0f));
}

int64_t destroy(battle::CUnitState & state)
{
	int64_t removed = 0;
	for(int hit = 0; hit < 64 && state.alive(); ++hit)
	{
		int64_t amount = state.getAvailableHealth();
		state.damage(amount);
		removed += amount;
	}
	return removed;
}

void armSpareParts(BattleInfo & battle)
{
	for(auto & stack : battle.stacks)
	{
		const auto * hero = isMarkerMachine(*stack) ? battle.getSideHero(stack->unitSide()) : nullptr;
		stack->sparePartReady = hero && hero->getCapabilityRules()["rulesetVersion"].Integer() >= 3
			&& newHorizonsQuartermaster::hasPerk(hero, newHorizonsQuartermaster::Perk::SpareParts);
	}
}

void absorbHit(int64_t & amount, bool & sparePartReady, const battle::DamageContext * context, bool alreadyMarkedThisAction)
{
	amount = markerLoss(amount, context, alreadyMarkedThisAction);
	if(amount > 0 && sparePartReady)
	{
		amount = 0;
		sparePartReady = false;
	}
}

int attackMarkers(const CBattleInfoCallback & battle, const battle::Unit * attacker,
	const battle::Unit & defender, bool shooting)
{
	if(attacker && battle.battleIsCounterBatteryMachineTarget(attacker, &defender))
		return COUNTER_BATTERY_MARKERS;
	return attacker && !shooting && newHorizonsQuartermaster::usesReinforcedMachines(battle.battleGetOwnerHero(&defender))
		? MELEE_MARKERS : 1;
}

void normalizeAttack(const CBattleInfoCallback & battle, const BattleAttackInfo & attack, DamageEstimation & estimate)
{
	if(!attack.defender || !isMarkerMachine(*attack.defender))
		return;
	const int64_t markers = attack.defender->hasSparePart() ? 0 : attackMarkers(battle, attack.attacker, *attack.defender, attack.shooting);
	estimate.damage.min = estimate.damage.max = markers;
	const int64_t killed = markers > 0 && markers >= attack.defender->getFirstHPleft() ? 1 : 0;
	estimate.kills.min = estimate.kills.max = killed;
}

const battle::Unit * cartUnit(const CBattleInfoCallback & battle, BattleSide side)
{
	if(!battle.getBattle())
		return nullptr;
	const auto carts = battle.battleGetUnitsIf([side](const battle::Unit * unit)
	{
		return unit->unitSide() == side && unit->isAmmoCart();
	});
	return carts.empty() ? nullptr : carts.front();
}

bool cartStanding(const CBattleInfoCallback & battle, BattleSide side)
{
	return battle.getBattle() && cartStanding(*battle.getBattle(), side);
}

namespace
{
/// -1: the side has no Cart unit; 0: destroyed; 1: standing.
int cartState(const IBattleInfo & battle, BattleSide side)
{
	const auto carts = battle.getUnitsIf([side](const battle::Unit * unit)
	{
		return unit->unitSide() == side && unit->isAmmoCart();
	});
	if(carts.empty())
		return -1;
	return carts.front()->alive() && !carts.front()->isGhost() ? 1 : 0;
}
}

bool cartStanding(const IBattleInfo & battle, BattleSide side)
{
	return cartState(battle, side) == 1;
}

bool cartDestroyed(const CBattleInfoCallback & battle, BattleSide side)
{
	return battle.getBattle() && cartDestroyed(*battle.getBattle(), side);
}

bool cartDestroyed(const IBattleInfo & battle, BattleSide side)
{
	return cartState(battle, side) == 0;
}

using MarkedEntry = std::map<uint32_t, uint32_t>::value_type;

void MarkerLedger::record(uint32_t machine, uint32_t actor)
{
	marked.emplace(machine, actor);
}

void MarkerLedger::startAction(uint32_t actor, bool followUpShot)
{
	std::erase_if(marked, [actor, followUpShot](const MarkedEntry & entry)
	{
		return !followUpShot || entry.second != actor;
	});
}

void MarkerLedger::endAction(const std::function<bool(uint32_t)> & followUpPending)
{
	// MSVC v142 binds a call of a capture in a generic lambda to a namespace-scope
	// function of the same name (markerFollowUpPending() below) and fails with C2228.
	std::erase_if(marked, [&followUpPending](const MarkedEntry & entry)
	{
		return !followUpPending(entry.second);
	});
}

namespace
{
bool markerFollowUpPending(BattleInfo & battle, uint32_t actor)
{
	const auto * unit = battle.getStack(actor, false);
	return unit && unit->alive() && unit->rangedFollowUpDamagePercent > 0;
}
}

void startAction(BattleInfo & battle, int32_t actor)
{
	const bool followUp = actor >= 0 && markerFollowUpPending(battle, static_cast<uint32_t>(actor));
	battle.machineMarkers.startAction(actor >= 0 ? static_cast<uint32_t>(actor) : 0, followUp);
}

void endAction(BattleInfo & battle)
{
	battle.machineMarkers.endAction([&battle](uint32_t actor) { return markerFollowUpPending(battle, actor); });
}
}

void CStack::normalizeLegacyMachineHealth(bool hitMarkers, bool reinforcedMachines)
{
	if(!hitMarkers)
		getExportedBonusList().remove_if([](const Bonus * bonus)
		{
			return bonus->stacking == "new-horizons:quartermaster:reinforced-pavilion";
		});
	const bool machine = typeID == CreatureID::AMMO_CART || typeID == CreatureID::FIRST_AID_TENT;
	if(reinforcedMachines || !machine)
		return;
	// A battle in progress in an older save holds a capacity bonus computed against the
	// historical base of two markers. Rebase it on the current creature Health.
	const auto markerBonus = [](const Bonus * bonus)
	{
		return bonus->type == BonusType::STACK_HEALTH && bonus->stacking == supportMachineMarkers::CAPACITY_STACKING;
	};
	int extra = supportMachineMarkers::LEGACY_BASE_MARKERS - static_cast<int>(typeID.toCreature()->getMaxHealth());
	for(const auto & bonus : getExportedBonusList())
		if(markerBonus(bonus.get()))
			extra += bonus->val;
	getExportedBonusList().remove_if(markerBonus);
	if(extra != 0)
		getExportedBonusList().push_back(supportMachineMarkers::capacityBonus(extra));
}
