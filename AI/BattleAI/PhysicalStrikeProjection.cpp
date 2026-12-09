/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "VendettaProjection.h"
#include "HypotheticCartEffects.h"
#include "../../lib/battle/CartReliquary.h"
#include "../../lib/battle/BodyHealthLoss.h"
#include "PhysicalStrikeProjection.h"
#include "NewHorizonsHexOfPain.h"
#include "HypotheticBattle.h"
#include "../../lib/battle/NewHorizonsSpecialtyEvents.h"
#include "../../lib/battle/NewHorizonsAttackControllers.h"
#include "StackWithBonuses.h"
#include "../../lib/battle/BattleAttackInfo.h"
#include "../../lib/battle/ArcaneInspiration.h"
#include "../../lib/bonuses/BonusList.h"
#include "../../lib/networkPacks/PacksForClientBattle.h"
#include "../../lib/mapObjects/CGHeroInstance.h"

namespace
{
std::optional<PhysicalStrikeProjection::Destruction> configuredCasualty(
	const HypotheticBattle & battle, const battle::Unit & unit)
{
	if(!unit.alive()) return std::nullopt;
	const auto solidarity = newHorizonsReactiveDefense::solidarityConfiguredPercent(battle, unit.unitSide()) > 0
		? newHorizonsReactiveDefense::captureDestruction(unit) : std::nullopt;
	// Soul Reliquary: the opposing standing Reliquary harvests one soul per creature this unit loses.
	const bool reliquary = newHorizonsCartEffects::reliquaryHarvests(battle, unit);
	if(!solidarity && !reliquary) return std::nullopt;
	return PhysicalStrikeProjection::Destruction{unit.unitId(), solidarity, reliquary ? unit.getCount() : -1};
}
}
bool PhysicalStrikeProjection::needsPostAttackState(const CBattleInfoCallback & battle, const battle::Unit & unit, bool shooting)
{
	return newHorizonsHexOfPainAI::hasEffect(&unit) || (!shooting && battle.battleCanTriggerCleave(&unit));
}
std::optional<PhysicalStrikeProjection::Destruction> PhysicalStrikeProjection::captureForecastDamage(
	const HypotheticBattle & battle, const battle::Unit & unit)
{
	if(!unit.alive())
		return std::nullopt;
	const auto candidate = configuredCasualty(battle, unit);
	// These direct forecasts do not resolve native Rebirth's roll. Known packet
	// results below use their accepted flags/state instead of this uncertainty.
	return candidate && !battle.hasReadyNativeRebirth(&unit) ? candidate : std::nullopt;
}
std::vector<PhysicalStrikeProjection::Destruction> PhysicalStrikeProjection::captureDamagePacket(
	const HypotheticBattle & battle, std::span<const BattleStackAttacked> hits)
{
	std::vector<Destruction> result;
	for(const auto & hit : hits)
	{
		const bool death = (hit.killed() || hit.cloneKilled()) && !hit.willRebirth();
		const auto * unit = battle.battleGetUnitByID(hit.stackAttacked);
		if(!unit || !unit->alive() || (!death && hit.damageAmount <= 0)) continue;
		auto candidate = configuredCasualty(battle, *unit);
		if(candidate && !death)
			candidate->solidarity.reset(); // Partial losses only harvest souls.
		if(candidate && (death || candidate->countBefore >= 0)) result.push_back(*candidate);
	}
	return result;
}
std::vector<PhysicalStrikeProjection::Destruction> PhysicalStrikeProjection::captureDamagePacket(
	const HypotheticBattle & battle, std::span<const UnitChanges> changes)
{
	std::vector<Destruction> result;
	for(const auto & change : changes)
	{
		if(change.operation != BattleChanges::EOperation::UPDATE || change.healthDelta >= 0)
			continue;
		const auto * unit = battle.battleGetUnitByID(change.id);
		if(!unit || !unit->alive()) continue;
		if(const auto candidate = configuredCasualty(battle, *unit)) result.push_back(*candidate);
	}
	return result;
}
void PhysicalStrikeProjection::completeDamagePacket(HypotheticBattle & battle,
	std::span<const Destruction> candidates)
{
	std::vector<newHorizonsReactiveDefense::Destruction> destroyed;
	for(const auto & candidate : candidates)
	{
		const auto * unit = battle.battleGetUnitByID(candidate.unit);
		if(!unit) continue;
		if(candidate.countBefore >= 0)
			newHorizonsCartEffects::harvestSouls(battle, battle, *unit, candidate.countBefore);
		if(!unit->alive() && candidate.solidarity)
			destroyed.push_back(*candidate.solidarity);
	}
	for(const auto & plan : newHorizonsReactiveDefense::solidarityAftermath(battle, destroyed))
	{
		auto recipient = battle.getForUpdate(plan.target);
		recipient->removeUnitBonus(plan.remove);
		recipient->addUnitBonus(plan.add);
	}
}
int64_t PhysicalStrikeProjection::applyExpectedReactionDamage(HypotheticBattle & battle,
	const BattleAttackInfo & attack, battle::CUnitState & target)
{
	const auto candidate = captureForecastDamage(battle, target);
	auto amount = battle.battleExpectedLuckDamage(attack);
	arcaneInspirationAI::StrikeProjection inspiration(&battle);
	const auto reprisal = inspiration.prepare(attack, amount);
	consecratedArmsAI::StrikeProjection prayers(&battle);
	auto prayerHit = prayers.prepare(battle, attack, target, amount,
		attack.physicalDamage ? battle::DamageProvenance::PHYSICAL_CREATURE : battle::DamageProvenance::SPELL);
	auto prayerContext = prayerHit.context();
	const auto vendetta = vendettaAI::capture(battle, attack.attacker, target);
	const auto countBefore = vendetta ? target.getCount() : 0;
	int64_t postShieldDamage = 0;
	if(prayerHit.tracked)
		target.damageWithContext(amount, false, attack.physicalDamage ? battle::DamageProvenance::PHYSICAL_CREATURE
			: battle::DamageProvenance::SPELL, prayerContext, &postShieldDamage);
	else target.damage(amount, false, attack.physicalDamage ? battle::DamageProvenance::PHYSICAL_CREATURE
		: battle::DamageProvenance::SPELL, &postShieldDamage);
	if(vendetta && target.getCount() < countBefore)
	{
		auto receipt = *vendetta;
		receipt.killedAmount = static_cast<int32_t>(std::min<int64_t>(std::numeric_limits<int32_t>::max(), countBefore - target.getCount()));
		vendettaAI::apply(battle, std::span(&receipt, 1));
	}
	prayers.record(attack, target, std::move(prayerHit));
	if(attack.attacker) prayers.finish(attack.attacker->unitId());
	inspiration.record(reprisal, postShieldDamage);
	if(candidate) completeDamagePacket(battle, std::span(&*candidate, 1));
	if(attack.attacker) inspiration.finish(attack.attacker->unitId());
	return amount;
}

bool PhysicalStrikeProjection::needsProjection(const CBattleInfoCallback & battle,
	const battle::Unit * actor, const battle::Unit * target)
{
	using namespace newHorizonsReactiveDefense;
	return (actor && newHorizonsCartEffects::capture(battle.battleGetOwnerHero(actor), battle.battleGetRound(), true).faction != FactionID::NONE)
		|| newHorizonsCartEffects::equipped(battle.getBattle()->getSideHero(BattleSide::ATTACKER), FactionID::NECROPOLIS)
		|| newHorizonsCartEffects::equipped(battle.getBattle()->getSideHero(BattleSide::DEFENDER), FactionID::NECROPOLIS)
		|| newHorizonsSpecialtyEvents::needsStrikeEvents(battle, actor, target)
		|| consecratedArmsAI::needsStrikeProjection(battle, actor, target)
		|| newHorizonsSpecialtyEvents::needsStrikeEvents(battle, target, actor)
		|| solidarityConfiguredPercent(battle, BattleSide::ATTACKER) > 0
		|| solidarityConfiguredPercent(battle, BattleSide::DEFENDER) > 0
		|| (actor && ironHideConfiguredPercent(battle, *actor) > 0)
		|| (target && ironHideConfiguredPercent(battle, *target) > 0);
}

void PhysicalStrikeProjection::damage(const CBattleInfoCallback & world, const BattleAttackInfo & attack,
	battle::CUnitState & target, int64_t & amount, battle::DamageProvenance provenance)
{
	using namespace newHorizonsReactiveDefense;
	// A selected strike describes its primary while damage visits all victims.
	// Collateral must never spend another stack's first-hit protection.
	auto hit = attack;
	hit.secondaryAttack |= !attack.defender || attack.defender->unitId() != target.unitId();
	hit.defender = &target;
	if(branch && hit.attacker && hit.defender && !hit.retaliation && !hit.secondaryAttack
		&& !hit.bracePreemptive && hit.preemptiveDamagePercent == 0 && hit.cleaveDamagePercent == 0)
	{
		auto actor = branch->getForUpdate(hit.attacker->unitId());
		auto & rider = actor->tentRiders;
		if(rider.normalActivation && rider.outgoingArmed && !rider.selectedAttack)
		{
			rider.selectedAttack = true;
			rider.primaryTarget = hit.defender->unitId();
		}
	}
	const auto spending = branch ? ironHideSpending(*branch, hit) : std::nullopt;
	const auto casualty = branch ? captureForecastDamage(*branch, target) : std::nullopt;
	if(branch && attack.attacker && !hit.secondaryAttack)
	{
		auto plan = newHorizonsFactionSpellDamage::exposedWeakness(*branch, hit);
		if(!plan.add.empty()) exposures.emplace_back(attack.attacker->unitId(), std::move(plan));
	}
	if(branch && attack.attacker && !hit.secondaryAttack)
		for(auto & plan : newHorizonsSpecialtyEvents::acceptedStrike(*branch, hit))
			specialtyEvents.emplace_back(attack.attacker->unitId(), std::move(plan));
	const auto pain = tentRidersAI::preparePain(world, hit, target);
	const auto reprisal = inspiration.prepare(hit, amount);
	auto prayerHit = consecrated.prepare(world, attack, target, amount, provenance);
	auto prayerContext = prayerHit.context();
	const auto vendetta = branch ? vendettaAI::capture(*branch, attack.attacker, target) : std::nullopt;
	const auto countBefore = vendetta ? target.getCount() : 0;
	int64_t postShieldDamage = 0;
	const auto temporaryBefore = target.getHealth().getTemporaryHitPoints();
	sylvan.damage(world, attack, target, amount, provenance, &postShieldDamage,
		prayerHit.tracked ? &prayerContext : nullptr);
	if(vendetta && target.getCount() < countBefore)
	{
		auto receipt = *vendetta;
		receipt.killedAmount = static_cast<int32_t>(std::min<int64_t>(std::numeric_limits<int32_t>::max(), countBefore - target.getCount()));
		vendettaCasualties.push_back(receipt);
	}
	consecrated.record(hit, target, std::move(prayerHit));
	inspiration.record(reprisal, postShieldDamage);
	if(branch && pain)
		if(const auto reflected = tentRidersAI::completePain(*pain, target, amount))
			painReflections.push_back(*reflected);
	if(!branch)
		return;
	if(spending)
	{
		auto recipient = branch->getForUpdate(target.unitId());
		recipient->removeUnitBonus(CSelector(isIronHideSpent));
		recipient->addUnitBonus({*spending}); // Accepted zero/lethal hits also spend.
	}
	if(hit.attacker && !hit.secondaryAttack)
	{
		if(!hit.retaliation && !hit.bracePreemptive && hit.preemptiveDamagePercent == 0
			&& hit.cleaveDamagePercent == 0 && hit.physicalDamage)
			branch->getForUpdate(hit.attacker->unitId())->tentRiders.apothecaryBasisPoints = 0;
		if(hit.equipmentAttackIndex == 0) poisonSpent.erase(hit.attacker->unitId());
		hit.equipmentPoisonAvailable &= !poisonSpent.contains(hit.attacker->unitId());
		const auto prepared = newHorizonsCartEffects::primaryHit(*branch, hit,
			battle::bodyHealthLoss(amount, temporaryBefore));
		if(prepared.poison > 0) poisonSpent.insert(prepared.source);
		if(prepared.hellforge > 0 || prepared.poison > 0 || prepared.capacitorShred > 0)
			cartHits.push_back(prepared);
	}
	if(casualty && attack.attacker && (!target.alive() || target.getCount() < casualty->countBefore))
		deaths.push_back({attack.attacker->unitId(), *casualty});
}

void PhysicalStrikeProjection::finish(uint32_t attackerId)
{
	consecrated.finish(attackerId); // Native Judgment then deferred Redemption precede proc aftermath.
	sylvan.finish(attackerId); // Preserve the existing Sylvan completion order.
	if(!branch) return;
	std::vector<newHorizonsStrongholdCombat::ArmyCasualtyReceipt> casualties;
	for(const auto & receipt : vendettaCasualties)
		if(receipt.sourceUnit == attackerId) casualties.push_back(receipt);
	vendettaAI::apply(*branch, casualties);
	std::erase_if(vendettaCasualties, [attackerId](const auto & receipt) { return receipt.sourceUnit == attackerId; });

	// Earned receipts survive zero damage, lethal hits and subsequent Stasis.
	// They are consumed before the ordinary counterstrike, including on a corpse.
	for(const auto & [actor, plan] : specialtyEvents)
		if(actor == attackerId)
		{
			auto target = branch->getForUpdate(plan.target);
			target->removeUnitBonus(plan.remove);
			target->addUnitBonus(plan.add);
		}
	std::erase_if(specialtyEvents, [attackerId](const auto & pending) { return pending.first == attackerId; });
	std::vector<Destruction> packet;
	for(const auto & death : deaths)
	{
		if(death.actor != attackerId)
			continue;
		packet.push_back(death.victim);
	}
	for(const auto & hit : cartHits)
		if(hit.source == attackerId)
			if(const auto destroyed = cartEffectsAI::applyPrimary(*branch, hit))
				packet.push_back({*destroyed, std::nullopt});
	std::erase_if(cartHits, [attackerId](const auto & hit) { return hit.source == attackerId; });
	for(const auto & reflection : painReflections)
		if(reflection.attacker == attackerId)
			if(const auto dead = tentRidersAI::reflect(*branch, reflection))
				packet.push_back({*dead, std::nullopt});
	std::erase_if(painReflections, [attackerId](const auto & pending) { return pending.attacker == attackerId; });
	completeDamagePacket(*branch, packet);
	std::erase_if(deaths, [attackerId](const Death & death) { return death.actor == attackerId; });
	// Lethal indirect aftermath precedes the surviving primary's exposure.
	for(const auto & [actor, plan] : exposures)
		if(actor == attackerId)
		{
			auto target = branch->getForUpdate(plan.target);
			if(!target || !target->alive()) continue;
			target->removeUnitBonus(plan.remove);
			target->addUnitBonus(plan.add);
		}
	std::erase_if(exposures, [attackerId](const auto & pending) { return pending.first == attackerId; });
	inspiration.finish(attackerId); // Native Reprisal follows primary strike aftermath.
}

std::pair<float, float> PhysicalStrikeProjection::reprisalValue(DamageCache & cache,
	const std::shared_ptr<CBattleInfoCallback> & source, PlayerColor reference) const
{
	auto result = inspiration.value(cache, source, reference);
	const auto prayer = consecrated.value(cache, source, reference);
	result.first += prayer.first;
	result.second += prayer.second;
	return result;
}

void PhysicalStrikeProjection::restoreEffects(HypotheticBattle & destination,
	const HypotheticBattle & captured)
{
	consecratedArmsAI::restoreShieldState(destination, captured);
	const CSelector effects([](const Bonus * bonus)
	{
		return bonus->statusIdentity == "vendetta"
			|| newHorizonsSpecialtyEvents::isReceipt(bonus)
			|| newHorizonsAttackControllers::isCripple(bonus)
			|| arcaneInspiration::isEffect(bonus)
			|| newHorizonsReactiveDefense::isSolidarityProtection(bonus)
			|| newHorizonsReactiveDefense::isIronHideSpent(bonus)
			|| newHorizonsFactionSpellDamage::isExposedWeakness(bonus, BattleSide::ATTACKER)
			|| newHorizonsFactionSpellDamage::isExposedWeakness(bonus, BattleSide::DEFENDER);
	});
	for(const auto * final : captured.battleGetUnitsIf([](const battle::Unit *) { return true; }))
	{
		const auto * current = destination.battleGetUnitByID(final->unitId());
		if(!current)
			continue;
		const auto saved = final->getUnstackedBonuses(effects);
		if(saved->empty() && !current->hasBonus(effects))
			continue;
		std::vector<Bonus> values;
		for(const auto & bonus : *saved)
			values.push_back(*bonus);
		auto recipient = destination.getForUpdate(final->unitId());
		recipient->removeUnitBonus(effects);
		recipient->addUnitBonus(values);
	}
}

bool PhysicalStrikeProjection::needsExposureProjection(const CBattleInfoCallback & battle)
{
	if(vendettaAI::configured(battle)) return true;
	for(const auto side : {BattleSide::ATTACKER, BattleSide::DEFENDER})
		if(const auto * hero = battle.battleGetFightingHero(side); hero
			&& hero->hasActivePerk("new-horizons:shroudOfMalassa", "new-horizons:shroudOfMalassa.exposedWeakness"))
			return true;
	return false;
}
