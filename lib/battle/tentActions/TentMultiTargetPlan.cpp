/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "TentMultiTargetPlan.h"
#include "../AccessibilityInfo.h"
#include "../CBattleInfoCallback.h"
#include "../CUnitState.h"
#include "../FirstAidTreatment.h"
#include "../HealingReceipt.h"
#include "../NewHorizonsMagicalAbilityDamage.h"
#include "../NewHorizonsElementalAttunement.h"
#include <algorithm>
#include <limits>
#include <set>

namespace tentActions
{
namespace
{
struct PoolCandidate
{
	const battle::Unit * unit = nullptr;
	int64_t cap = 0;
	int64_t allocated = 0;
};

/// Deterministic water-filling distribution of pool across candidates sorted by unitId.
void distributePool(std::vector<PoolCandidate> & candidates, int64_t pool)
{
	int64_t remaining = pool;
	while(remaining > 0)
	{
		size_t unsaturated = 0;
		for(const auto & entry : candidates)
			if(entry.allocated < entry.cap)
				++unsaturated;
		if(unsaturated == 0)
			break;
		const int64_t share = remaining / static_cast<int64_t>(unsaturated);
		if(share == 0)
		{
			for(auto & entry : candidates)
			{
				if(remaining <= 0)
					break;
				if(entry.allocated < entry.cap)
				{
					++entry.allocated;
					--remaining;
				}
			}
			break;
		}
		for(auto & entry : candidates)
		{
			if(entry.allocated >= entry.cap)
				continue;
			const int64_t add = std::min(entry.cap - entry.allocated, share);
			entry.allocated += add;
			remaining -= add;
		}
	}
}

HealEntry simulateHeal(const battle::Unit & unit, int64_t budget, bool friendly)
{
	HealEntry entry;
	entry.unitId = unit.unitId();
	entry.healBudget = budget;
	entry.friendly = friendly;
	if(budget <= 0)
		return entry;
	const auto wounds = unit.getSurvivingMissingHealth();
	auto state = unit.acquireState();
	int64_t mutableBudget = budget;
	const auto receipt = state->heal(mutableBudget, battle::livingPermanentHealingLevel(unit), EHealPower::PERMANENT);
	entry.survivorHealedHP = std::min(receipt.healedHealthPoints, wounds);
	entry.restoredHP = receipt.healedHealthPoints - entry.survivorHealedHP;
	entry.restoredCount = receipt.resurrectedCount;
	return entry;
}

const battle::Unit * resolveDestinationUnit(const CBattleInfoCallback & battle, const battle::Destination & dest)
{
	if(dest.unitValue)
		return dest.unitValue;
	if(dest.hexValue.isValid())
		return battle.battleGetUnitByPos(dest.hexValue, true);
	return nullptr;
}

BattleHex resolveAreaCenter(const battle::Target & target)
{
	if(target.empty())
		return BattleHex::INVALID;
	if(target.front().hexValue.isAvailable())
		return target.front().hexValue;
	if(target.front().unitValue && target.front().unitValue->getPosition().isAvailable())
		return target.front().unitValue->getPosition();
	return BattleHex::INVALID;
}

std::vector<const battle::Unit *> unitsInArea(const CBattleInfoCallback & battle, const BattleHex & center)
{
	const auto hexes = areaHexes(center);
	std::vector<const battle::Unit *> units;
	std::set<uint32_t> seen;
	for(const auto * unit : battle.battleGetAllUnits(false))
	{
		if(!unit || !unit->alive() || seen.contains(unit->unitId()))
			continue;
		for(const auto & occupied : unit->getHexes())
			if(hexes.contains(occupied))
			{
				seen.insert(unit->unitId());
				units.push_back(unit);
				break;
			}
	}
	std::ranges::sort(units, [](const auto * left, const auto * right) { return left->unitId() < right->unitId(); });
	return units;
}

bool eligibleFumesUnit(const battle::Unit & unit)
{
	return unit.alive() && unit.isValidTarget(false)
		&& !unit.isTurret() && !unit.hasBonusOfType(BonusType::SIEGE_WEAPON)
		&& !unit.isClone() && unit.getPhantomInitialIntegrity() == 0;
}

bool isLegalApothecaryDest(const Context & context, const battle::Unit & patient, const BattleHex & dest)
{
	const int32_t range = effectiveApothecaryRange(context);
	if(range <= 0 || !dest.isAvailable() || dest == patient.getPosition())
		return false;
	if(BattleHex::getDistance(patient.getPosition(), dest) > static_cast<uint32_t>(range))
		return false;
	if(!context.battle->getAccessibility(&patient).accessibleForMovementEndpoint(dest,
		patient.doubleWide(), patient.unitSide()))
		return false;
	if(context.battle->battleHasPenaltyOnLine(patient.getPosition(), dest, true, false))
		return false;
	if(patient.doubleWide())
	{
		const auto tail = patient.occupiedHex(dest);
		if(!tail.isAvailable() || context.battle->battleHasPenaltyOnLine(patient.getPosition(), tail, true, false))
			return false;
	}
	return true;
}

MultiTargetPlan planGroveSanctuary(const Context & context, const battle::Target & target)
{
	MultiTargetPlan result;
	result.kind = Kind::GROVE_SANCTUARY;
	result.centerHex = resolveAreaCenter(target);
	if(!result.centerHex.isAvailable())
		return result;

	std::vector<PoolCandidate> candidates;
	bool anyWounded = false;
	for(const auto * unit : unitsInArea(*context.battle, result.centerHex))
	{
		if(!newHorizonsEquipment::eligibleTentPatient(*context.battle, context.healer, unit))
			continue;
		if(unit->getSurvivingMissingHealth() > 0)
			anyWounded = true;
		const auto perStackCap = scalePercent(scalePercent(grovePerStack(context.supply),
			restorationPercent(context, *unit)), context.outputPercent);
		const auto cap = unit->healingCapacity(perStackCap, battle::livingPermanentHealingLevel(*unit), EHealPower::PERMANENT);
		if(cap > 0)
			candidates.push_back({unit, cap, 0});
	}
	const int poolPercent = 100 + newHorizonsEquipment::tentDirectTreatmentPercent(context.hero, context.faction, anyWounded);
	const auto totalPool = scalePercent(scalePercent(grovePool(context.supply), poolPercent), context.outputPercent);
	distributePool(candidates, totalPool);
	for(const auto & entry : candidates)
	{
		if(entry.allocated <= 0)
			continue;
		const auto heal = simulateHeal(*entry.unit, entry.allocated, true);
		if(heal.totalHealedHP() > 0)
			result.heals.push_back(heal);
	}
	result.valid = !result.heals.empty();
	return result;
}

MultiTargetPlan planEmbalmersPavilion(const Context & context, const battle::Target & target)
{
	MultiTargetPlan result;
	result.kind = Kind::EMBALMERS_PAVILION;
	result.centerHex = resolveAreaCenter(target);
	if(!result.centerHex.isAvailable())
		return result;

	const auto livingDamage = scalePercent(embalmerFumes(context.supply), context.outputPercent);
	for(const auto * unit : unitsInArea(*context.battle, result.centerHex))
	{
		if(!eligibleFumesUnit(*unit))
			continue;
		const bool friendly = context.battle->battleMatchActionController(context.healer, unit, true);
		if(unit->hasBonusOfType(BonusType::UNDEAD))
		{
			const auto budget = scalePercent(scalePercent(embalmerFumes(context.supply),
				restorationPercent(context, *unit)), context.outputPercent);
			const auto heal = simulateHeal(*unit, budget, friendly);
			if(heal.totalHealedHP() > 0)
				result.heals.push_back(heal);
		}
		// The fumes are Magical Damage: each living stack meets its own Magic
		// Resistance here, once, so the chooser, the AI and the server agree.
		else if(unit->isLiving() && livingDamage > 0)
		{
			const auto damage = newHorizonsMagicalAbilityDamage::adjustDamage(*context.battle, *unit, livingDamage);
			if(damage > 0)
				result.damages.push_back({unit->unitId(), damage, friendly});
		}
	}
	result.valid = !result.heals.empty() || !result.damages.empty();
	return result;
}

MultiTargetPlan planPainAltar(const Context & context, const battle::Target & target)
{
	MultiTargetPlan result;
	result.kind = Kind::PAIN_ALTAR;
	if(target.size() != 2)
		return result;
	const auto * donor = resolveDestinationUnit(*context.battle, target[0]);
	const auto * recipient = resolveDestinationUnit(*context.battle, target[1]);
	if(!donor || !recipient || donor->unitId() == recipient->unitId())
		return result;
	if(!eligiblePainAltarDonor(context, *donor)
		|| !newHorizonsEquipment::eligibleTentPatient(*context.battle, context.healer, recipient))
		return result;

	const int64_t maxSacrifice = donor->getShadowGiftCurrentHealth() - 1;
	const int64_t maxAffordable = painAltarMaxAffordableRestore(maxSacrifice);
	const int64_t rawBudget = scalePercent(scalePercent(painAltarBudget(context.supply),
		restorationPercent(context, *recipient)), context.outputPercent);
	const int64_t budget = std::min(rawBudget, maxAffordable);
	const auto heal = simulateHeal(*recipient, budget, true);
	const int64_t sacrifice = painAltarSacrifice(heal.totalHealedHP());
	if(heal.totalHealedHP() <= 0 || sacrifice <= 0 || sacrifice > maxSacrifice)
		return result;

	result.donorUnitId = donor->unitId();
	result.donorSacrificeHP = sacrifice;
	result.heals.push_back(heal);
	result.valid = true;
	return result;
}

MultiTargetPlan planShadowApothecary(const Context & context, const battle::Target & target)
{
	MultiTargetPlan result;
	result.kind = Kind::SHADOW_APOTHECARY;
	if(target.empty() || target.size() > 2)
		return result;
	const auto * patient = resolveDestinationUnit(*context.battle, target[0]);
	if(!patient || !newHorizonsEquipment::eligibleTentPatient(*context.battle, context.healer, patient))
		return result;

	result.patientUnitId = patient->unitId();
	const auto budget = scalePercent(scalePercent(shadowApothecaryTreatment(context.supply),
		restorationPercent(context, *patient)), context.outputPercent);
	const auto heal = simulateHeal(*patient, budget, true);
	if(heal.totalHealedHP() > 0)
		result.heals.push_back(heal);

	if(target.size() == 2)
	{
		const auto dest = target[1].hexValue;
		if(dest.isValid() && dest != patient->getPosition())
		{
			if(!isLegalApothecaryDest(context, *patient, dest))
				return result;
			result.relocateTo = dest;
		}
	}
	result.valid = !result.heals.empty() || result.relocateTo.isValid();
	return result;
}

MultiTargetPlan planElementalSanctuary(const Context & context, const battle::Target & target)
{
	MultiTargetPlan result;
	result.kind = Kind::ELEMENTAL_SANCTUARY;
	if(target.size() != 1)
		return result;
	const auto * primary = resolveDestinationUnit(*context.battle, target[0]);
	if(!primary || !newHorizonsEquipment::eligibleTentPatient(*context.battle, context.healer, primary))
		return result;
	const uint8_t primaryFamily = newHorizonsElementalAttunement::creatureFamilyMask(primary->creatureId());
	if(primaryFamily == 0)
		return result;

	const auto primaryBudget = scalePercent(scalePercent(elementalSanctuaryPrimary(context.supply),
		restorationPercent(context, *primary)), context.outputPercent);
	const auto primaryHeal = simulateHeal(*primary, primaryBudget, true);
	if(primaryHeal.totalHealedHP() > 0)
		result.heals.push_back(primaryHeal);

	const uint8_t opposing = opposingElementalFamily(primaryFamily);
	std::vector<const battle::Unit *> secondaries;
	for(const auto * unit : context.battle->battleGetAllUnits(false))
	{
		if(!unit || unit->unitId() == primary->unitId())
			continue;
		if(!newHorizonsEquipment::eligibleTentPatient(*context.battle, context.healer, unit))
			continue;
		const uint8_t family = newHorizonsElementalAttunement::creatureFamilyMask(unit->creatureId());
		if(family == 0 || (family & opposing) != 0)
			continue;
		secondaries.push_back(unit);
	}
	std::ranges::sort(secondaries, [](const auto * left, const auto * right) { return left->unitId() < right->unitId(); });

	bool anyWounded = false;
	for(const auto * unit : secondaries)
		if(unit->getSurvivingMissingHealth() > 0)
			anyWounded = true;
	const int poolPercent = 100 + newHorizonsEquipment::tentDirectTreatmentPercent(context.hero, context.faction, anyWounded);
	const auto secondaryPool = scalePercent(scalePercent(elementalSanctuarySecondary(context.supply), poolPercent),
		context.outputPercent);

	std::vector<PoolCandidate> candidates;
	for(const auto * unit : secondaries)
	{
		const auto cap = unit->healingCapacity(secondaryPool, battle::livingPermanentHealingLevel(*unit), EHealPower::PERMANENT);
		if(cap > 0)
			candidates.push_back({unit, cap, 0});
	}
	distributePool(candidates, secondaryPool);
	for(const auto & entry : candidates)
	{
		if(entry.allocated <= 0)
			continue;
		const auto heal = simulateHeal(*entry.unit, entry.allocated, true);
		if(heal.totalHealedHP() > 0)
			result.heals.push_back(heal);
	}
	result.valid = !result.heals.empty();
	return result;
}
}

int64_t MultiTargetPlan::totalHealedHP() const
{
	int64_t total = 0;
	for(const auto & entry : heals)
		total += entry.totalHealedHP();
	return total;
}

int32_t MultiTargetPlan::totalRestoredCount() const
{
	int32_t total = 0;
	for(const auto & entry : heals)
		total += entry.restoredCount;
	return total;
}

BattleHexArray areaHexes(const BattleHex & center)
{
	BattleHexArray result;
	if(!center.isAvailable())
		return result;
	result.insert(center);
	for(const auto & neighbour : center.getNeighbouringTiles())
		if(neighbour.isAvailable())
			result.insert(neighbour);
	return result;
}

int32_t effectiveApothecaryRange(const Context & context)
{
	if(context.outputPercent <= 0)
		return 0;
	const auto base = shadowApothecaryRange(context.supply);
	if(context.outputPercent >= 100)
		return base;
	return std::max<int32_t>(1, static_cast<int32_t>(scalePercent(base, context.outputPercent)));
}

bool eligiblePainAltarDonor(const Context & context, const battle::Unit & unit)
{
	return newHorizonsEquipment::eligibleTentPatient(*context.battle, context.healer, &unit)
		&& unit.isLiving() && !unit.isSummoned() && !unit.isClone()
		&& unit.getPhantomInitialIntegrity() == 0 && unit.getShadowGiftCurrentHealth() > 1;
}

bool validFirstStep(const Context & context, const battle::Unit & unit)
{
	if(context.kind == Kind::PAIN_ALTAR)
		return eligiblePainAltarDonor(context, unit) && !validPainAltarRecipients(context, unit).empty();
	if(context.kind == Kind::SHADOW_APOTHECARY)
	{
		if(!newHorizonsEquipment::eligibleTentPatient(*context.battle, context.healer, &unit))
			return false;
		if(planMultiTarget(context, {battle::Destination(&unit)}).legal())
			return true;
		return !validApothecaryDestinations(context, unit).empty();
	}
	return false;
}

std::vector<const battle::Unit *> validPainAltarRecipients(const Context & context, const battle::Unit & donor)
{
	std::vector<const battle::Unit *> result;
	if(context.kind != Kind::PAIN_ALTAR || !eligiblePainAltarDonor(context, donor))
		return result;
	for(const auto * unit : context.battle->battleGetAllUnits(false))
	{
		if(!unit || unit->unitId() == donor.unitId())
			continue;
		if(planPainAltar(context, {battle::Destination(&donor), battle::Destination(unit)}).legal())
			result.push_back(unit);
	}
	std::ranges::sort(result, [](const auto * left, const auto * right) { return left->unitId() < right->unitId(); });
	return result;
}

BattleHexArray validApothecaryDestinations(const Context & context, const battle::Unit & patient)
{
	BattleHexArray result;
	if(context.kind != Kind::SHADOW_APOTHECARY
		|| !newHorizonsEquipment::eligibleTentPatient(*context.battle, context.healer, &patient))
		return result;
	const int32_t range = effectiveApothecaryRange(context);
	if(range <= 0)
		return result;
	for(int index = 0; index < GameConstants::BFIELD_SIZE; ++index)
	{
		const BattleHex hex(index);
		if(isLegalApothecaryDest(context, patient, hex))
			result.insert(hex);
	}
	return result;
}

MultiTargetPlan planMultiTarget(const Context & context, const battle::Target & target)
{
	switch(context.kind)
	{
	case Kind::GROVE_SANCTUARY:
		return planGroveSanctuary(context, target);
	case Kind::EMBALMERS_PAVILION:
		return planEmbalmersPavilion(context, target);
	case Kind::PAIN_ALTAR:
		return planPainAltar(context, target);
	case Kind::SHADOW_APOTHECARY:
		return planShadowApothecary(context, target);
	case Kind::ELEMENTAL_SANCTUARY:
		return planElementalSanctuary(context, target);
	default:
		return {};
	}
}

bool hasAnyLegalAction(const CBattleInfoCallback & battle, const battle::Unit * healer)
{
	const auto ctx = context(battle, healer);
	if(!ctx)
	{
		for(const auto * unit : battle.battleGetAllUnits(false))
			if(battle.battleCanHealWithFirstAidTent(healer, unit))
				return true;
		return false;
	}
	for(const auto * unit : battle.battleGetAllUnits(false))
		if(battle.battleCanRepairWarMachine(healer, unit))
			return true;
	if(!isMultiTargetKind(ctx->kind))
	{
		for(const auto * unit : battle.battleGetAllUnits(false))
			if(plan(*ctx, *unit).legal())
				return true;
		return false;
	}
	if(isAreaKind(ctx->kind))
	{
		for(int index = 0; index < GameConstants::BFIELD_SIZE; ++index)
		{
			const BattleHex hex(index);
			if(hex.isAvailable() && planMultiTarget(*ctx, {battle::Destination(hex)}).legal())
				return true;
		}
		return false;
	}
	for(const auto * unit : battle.battleGetAllUnits(false))
	{
		if(isTwoStepKind(ctx->kind) ? validFirstStep(*ctx, *unit) : planMultiTarget(*ctx, {battle::Destination(unit)}).legal())
			return true;
	}
	return false;
}
}
