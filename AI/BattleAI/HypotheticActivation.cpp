/*
 * HypotheticActivation.cpp, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#include "StdInc.h"
#include "../../lib/battle/NewHorizonsHydraKeeper.h"
#include "HypotheticTentRiders.h"
#include "ForecastNativeAdapter.h"
#include "../../lib/battle/TimedEffectValueTransitions.h"
#include "ActivationForfeit.h"
#include "../../lib/battle/NewHorizonsSpecialtyProcs.h"
#include "../../lib/battle/NewHorizonsSpecialtyRoundEffects.h"
#include "../../lib/spells/NewHorizonsMetamagicEffects.h"
#include "../../lib/spells/ArcaneInspirationCompletion.h"
#include "../../lib/networkPacks/PacksForClientBattle.h"
#include "PrismaticVanguardProjection.h"
#include "PhysicalStrikeProjection.h"
#include "DreadCavalryProjection.h"
#include "../../lib/battle/NewHorizonsForestAmbush.h"
#include "../../lib/battle/NewHorizonsSylvanAmbush.h"
#include "HypotheticBattle.h"
#include "../../lib/battle/CUnitState.h"
#include "../../lib/battle/ArcaneInspiration.h"
#include "../../lib/battle/NewHorizonsMaintenanceSpecialties.h"
#include "../../lib/entities/hero/NewHorizonsOrdinaryCreatureSpecialties.h"
#include "../../lib/battle/NewHorizonsSerpentsEmbrace.h"
#include "InitialExportBattleSubject.h"
#include "../../lib/battle/RoundBonusDuration.h"
#include "../../lib/spells/HydrasVitalityIdentity.h"
#include "HypotheticLifecycleTimingScope.h"
#include "../../lib/battle/BattleForm.h"
#include "../../lib/battle/CObstacleInstance.h"
#include "../../lib/battle/NewHorizonsBattlecraft.h"
#include "../../lib/battle/NewHorizonsBulwark.h"
#include "../../lib/battle/NewHorizonsCombatSkills.h"
#include "../../lib/battle/NewHorizonsCrisisCommand.h"
#include "../../lib/battle/NewHorizonsDivineMandate.h"
#include "../../lib/battle/ConsecratedArmsOrder.h"
#include "../../lib/battle/NewHorizonsFrozen.h"
#include "../../lib/battle/NewHorizonsHeroicSpirit.h"
#include "../../lib/battle/NewHorizonsOffense.h"
#include "../../lib/mapObjects/CGHeroInstance.h"

using hypotheticLifecycleDiagnostics::LifecycleTimingScope;

void HypotheticBattle::nextRound()
{
	nextRound(nullptr);
}

void HypotheticBattle::nextRound(HypotheticLifecycleTiming * timing)
{
	if(usesOwnedFrameQueries()) throw std::logic_error("Owned lifecycle needs its captured context/raw-duration transaction");
	if(deploymentState.independent && deploymentState.activeSide() != BattleSide::NONE)
		throw std::runtime_error("Cannot advance a battle round with unresolved deployment phase");
	if(projectedRound == std::numeric_limits<int32_t>::max()) throw std::overflow_error("Forecast round exhausted");
	BattleSideArray<std::optional<forecast::SideReceipt>> sideRoundReceipts;
	for(const auto side : {BattleSide::ATTACKER, BattleSide::DEFENDER})
	{
		sideRoundReceipts.at(side) = forecast::SideTransitions::advanceRound(forecastSide(side), projectedRound + 1, searchBudget().get());
		if(!sideRoundReceipts.at(side)) throw std::invalid_argument("Unsupported forecast side round");
	}
	auto compactRound = forecast::NativeAdapter::prepareRound(*this, sideRoundReceipts);
	if(compactRound)
	{
		forecast::NativeAdapter::commitRound(*this, std::move(compactRound));
		return;
	}
	for(const auto side : {BattleSide::ATTACKER, BattleSide::DEFENDER})
	{
		advanceRoundSideFacts(side, projectedRound + 1);
		const auto & orders = localHeroOrderStates(side);
		if(std::any_of(orders.begin(), orders.end(), [this](const HeroOrderState & order)
			{ return !order.hasScheduledRecipients(projectedRound + 1); }))
		{
			auto remaining = orders;
			std::erase_if(remaining, [this](const HeroOrderState & order)
				{ return !order.hasScheduledRecipients(projectedRound + 1); });
			setHeroOrderStates(side, remaining);
		}
	}
	for(auto & [side, state] : focusFireStates)
		if(!getHeroOrderState(side, HeroCommand::FOCUS_FIRE))
			state.reset();
	++bonusTreeVersion;
	// BattleInfo grants opening effects their full duration in round one.
	const bool firstRound = projectedRound == 0;
	++projectedRound;
	forfeitedActivations.clear();
	arcaneInspiration::advanceRound(*this, projectedRound);
	seizeInitiative.nextRound(projectedRound);
	for(const auto side : {BattleSide::ATTACKER, BattleSide::DEFENDER})
	{
		const auto committed = commitForecastSide(side, *sideRoundReceipts.at(side));
		if(!committed) throw std::logic_error("Stale synchronous side round receipt");
	}
	std::vector<uint32_t> pendingRemoval;
	std::vector<uint32_t> pendingFormRestoration;
	const auto owned = initialExportSubject();
	const auto ownedRoundSelector = owned ? battle::roundTimedBonuses(getMagicRules()) : CSelector();
	for(const auto * unit : getUnitsIf([](const battle::Unit *) { return true; }))
	{
		auto forUpdate = getForUpdate(unit->unitId());
		// Ordinary forms age on the round clock; opening round keeps full duration.
		if(!firstRound && forUpdate->hasBattleForm()
			&& forUpdate->getBattleFormRoundsRemaining() <= 1)
			pendingFormRestoration.push_back(unit->unitId());
		forUpdate->clearNoQuarterRoundBlocker();
		if(!firstRound)
		{
			LifecycleTimingScope measurement(timing ? &timing->roundTimedUpdates : nullptr);
			if(owned)
				owned->advanceTimedRound(*this, unit->unitId(), ownedRoundSelector);
			else
				forUpdate->advanceTimedRound(timing ? &timing->roundTimedWork : nullptr);
		}
		forUpdate->tentRiders.endRound();
		forUpdate->afterNewRound(firstRound, true);
		consecratedArms::refreshDivinePurpose(*this, *forUpdate);
		if(forUpdate->isGhostPending())
			pendingRemoval.push_back(unit->unitId());
	}
	// The authoritative flow flushes pending ghosts after round updates. This
	// also releases originals whose clones lost their duration marker.
	for(const auto id : pendingRemoval)
		removeUnit(id);
	std::ranges::sort(pendingFormRestoration);
	for(const auto id : pendingFormRestoration)
	{
		const auto unit = getForUpdate(id);
		if(!unit->hasBattleForm() || unit->isGhost())
			continue;
		// Each successful return can occupy a new footprint. Recompute from the
		// updated branch before restoring the next canonical-ID recipient.
		if(battle::endBattleFormAtNearestLegalPosition(*unit, getAccessibility(unit.get())))
			unit->removeUnitBonus(CSelector(battle::isPolymorphMarker));
	}
	// Match the authoritative post-BattleNextRound health phase: timed expiry,
	// pending ghosts and form restoration are already resolved; no activation occurs.
	for(const auto * unit : getUnitsIf([](const battle::Unit *) { return true; }))
	{
		if(newHorizonsSpecialtyEvents::needsRoundEffects(*this, *unit, projectedRound))
			newHorizonsSpecialtyEvents::applyRound(*this, *getForUpdate(unit->unitId()), projectedRound);
	}
	for(const auto * unit : getUnitsIf([](const battle::Unit *) { return true; }))
	{
		auto amount = newHorizonsHydraKeeper::healing(*this, *unit);
		if(amount > 0) getForUpdate(unit->unitId())->heal(amount, EHealLevel::RESURRECT, EHealPower::PERMANENT);
	}
	advanceRoundObstacles();
	if(owned)
		owned->captureBranchValues(*this);
}

bool HypotheticBattle::projectEarnedMoraleActivation(uint32_t unitId)
{
	if(usesOwnedFrameQueries()) throw std::logic_error("Owned lifecycle needs its captured context/raw-duration transaction");
	// Native CStack, SWB and owning detached readers expose these exact native
	// activation flags. An unknown Unit cannot prove an earned Morale grant.
	const auto * unit = dynamic_cast<const battle::CUnitState *>(battleGetUnitByID(unitId));
	if(!unit || !unit->alive() || !unit->canMove() || unit->hadMorale || unit->defending
		|| unit->waited() || unit->fear || battleGetMorale(unit) <= 0)
		return false;
	const bool forfeits = activationForfeit::pending(*this, *unit, BattleUnitTurnReason::MORALE);
	nextTurn(unitId, BattleUnitTurnReason::MORALE);
	return !forfeits;
}

void HypotheticBattle::nextTurn(uint32_t unitId, BattleUnitTurnReason reason)
{
	nextTurn(unitId, reason, nullptr);
}

void HypotheticBattle::nextTurn(uint32_t unitId, BattleUnitTurnReason reason, HypotheticLifecycleTiming * timing)
{
	if(forecast::NativeAdapter::lifecycle(*this, unitId, reason, forecast::LifecyclePhase::Begin, timing)) return;
	forecast::NativeAdapter::reserveReceipt(*this);
	if(usesOwnedFrameQueries()) throw std::logic_error("Owned lifecycle needs its captured context/raw-duration transaction");
	nextTurnImpl(unitId, reason, false, timing);
	forecast::NativeAdapter::importReceipt(*this, *getForUpdate(unitId));
}

void HypotheticBattle::nextTurnPreservingFrozenForfeit(uint32_t unitId, BattleUnitTurnReason reason,
	HypotheticLifecycleTiming * timing)
{
	nextTurnPreservingForfeit(unitId, reason, timing);
}

void HypotheticBattle::applyProjectedPoison(const std::shared_ptr<StackWithBonuses> & unit)
{
	const auto poisonOrigin = unit->physicalPoisonSpellOrigin();
	const auto rawPoisonDamage = newHorizonsBulwark::physicalPoisonTickDamage(unit.get());
	auto poisonDamage = rawPoisonDamage;
	if(poisonOrigin == BattleSide::ATTACKER || poisonOrigin == BattleSide::DEFENDER)
		poisonDamage = newHorizonsMetamagic::spellDamage(poisonDamage, nullptr, *this, unit.get(),
			sideToPlayer(poisonOrigin), false);
	poisonDamage = newHorizonsElementalAttunement::stoneboundPhysicalDamage(poisonDamage,
		unit->elementalAttunementPassives().physicalReductionBasisPoints);
	if(rawPoisonDamage > 0)
	{
		const bool wasAlive = unit->alive();
		const auto destroyed = PhysicalStrikeProjection::captureForecastDamage(*this, *unit);
		unit->damage(poisonDamage, false, battle::DamageProvenance::PHYSICAL_CREATURE);
		if(wasAlive && !unit->alive())
			releaseSerpentBindingsForDeath(*unit);
		if(destroyed) PhysicalStrikeProjection::completeDamagePacket(*this, std::span(&*destroyed, 1));
		newHorizonsBulwark::advancePhysicalPoison(unit.get());
		if(!unit->alive()) newHorizonsBulwark::clearPhysicalPoison(unit.get());
		BattleStackAttacked injury;
		injury.stackAttacked = unit->unitId();
		injury.damageAmount = poisonDamage;
		arcaneInspiration::publishSpellDamage(*getServerCallback(), *this, poisonOrigin,
			std::span(&injury, 1));
	}
}

void HypotheticBattle::applyProjectedActivationStartEffects(uint32_t unitId,
	const std::shared_ptr<StackWithBonuses> & unit, BattleUnitTurnReason reason,
	HypotheticLifecycleTiming * timing)
{
	tentRidersAI::begin(*unit, reason);
	// Owned expiry journals serialize before afterGetsTurn. MORALE is already
	// the accepted activation reason, so retain its earned receipt with the marker.
	if(reason == BattleUnitTurnReason::MORALE)
		unit->hadMorale = true;
	const bool resumingMorale = reason == BattleUnitTurnReason::TURN_QUEUE && unit->moraleExtraActivation && !unit->movedThisRound;
	unit->moraleExtraActivation = getMoraleExtraDamagePercent() != 100 && (reason == BattleUnitTurnReason::MORALE || resumingMorale);
	const bool redeploy = unit->defended() && !unit->armorerLastStandDefending;
	const bool waited = unit->waited();
	prismaticVanguardAI::begin(*this, *unit, reason);
	{
		LifecycleTimingScope measurement(timing ? &timing->activationExpiryRemoval : nullptr);
		unit->removeUnitBonus(CSelector(Bonus::UntilNextCreatureActivation),
			timing ? &timing->activationExpiryWork : nullptr);
	}

	// STACK_GETS_TURN is deliberately not globally broadened for HERO_COMMAND
	// transitions. Gambler's own penalty ends on every genuine activation,
	// including Second Wind, without expiring unrelated bonuses early.
	{
		LifecycleTimingScope measurement(timing ? &timing->activationGamblerRemoval : nullptr);
		unit->removeGamblerLuckPenalty(timing ? &timing->activationGamblerWork : nullptr);
	}

	const auto activationSide = playerToSide(battleGetOwner(unit.get()));
	const auto * veteranHero = activationSide == BattleSide::ATTACKER || activationSide == BattleSide::DEFENDER
		? battleGetFightingHero(activationSide) : nullptr;
	newHorizonsCombatSkills::applyVeteran(unit.get(), veteranHero);

	// Match the authoritative BattleFlowProcessor activation-start order:
	// Regeneration spends the marks already recorded for this stack (wounds,
	// then eligible casualties) before poison or other activation damage.
	if(unit->alive() && unit->regenerationPendingMicroHealth > 0)
		unit->spendRegenerationMarks();
	const auto hydrasVitalityMarker = newHorizonsMagic::hydrasVitalitySource(getMagicRules())
		.And(Selector::type()(BonusType::HP_REGENERATION));
	if(unit->alive() && unit->getCapacityHealthReferenceMax() > 0
		&& unit->getHealth().isCapacityHealthTracking()
		&& unit->hasBonus(hydrasVitalityMarker))
		unit->consumeCapacityRegeneration();

	int64_t maintenanceHealing = newHorizonsMaintenanceSpecialties::activationHealing(*this, *unit, reason);
	if(maintenanceHealing > 0)
		unit->heal(maintenanceHealing, EHealLevel::HEAL, EHealPower::PERMANENT);

	if(!unit->waiting && unit->hasBonusOfType(BonusType::POISON))
	{
		const auto health = unit->getBonus(Selector::source(BonusSource::SPELL_EFFECT,
			BonusSourceID(SpellID(SpellID::POISON))).And(Selector::type()(BonusType::STACK_HEALTH)));
		if(health)
		{
			auto next = *health;
			next.val = newHorizonsSpecialtyProcs::poisonRampValue(*unit, *health);
			if(next.val < health->val)
			{
				unit->removeUnitBonus(std::vector<Bonus>{*health});
				unit->addUnitBonus({next});
			}
		}
	}
	applyProjectedPoison(unit);
	if(unit->bulwarkMireGripApplied)
	{
		const int bulwarkSkillId = SecondarySkill::decode(std::string(newHorizonsBulwark::SKILL_ID));
		if(bulwarkSkillId >= 0)
			unit->removeUnitBonus(Selector::source(BonusSource::OTHER,
				BonusSourceID(SecondarySkill(bulwarkSkillId))));
		unit->bulwarkMireGripApplied = false;
	}
	if(unit->alive())
		newHorizonsBulwark::applySwampRenewal(unit.get(), battleGetOwnerHero(unit.get()));
	const auto side = playerToSide(battleGetOwner(unit.get()));
	for(auto owner : {BattleSide::ATTACKER, BattleSide::DEFENDER})
		fortuneStates.at(owner).beginActivation(unitId, side == owner, redeploy, waited);
}

void HypotheticBattle::nextTurnImpl(uint32_t unitId, BattleUnitTurnReason reason, bool deferFrozenThaw,
	HypotheticLifecycleTiming * timing)
{
	if(reason == BattleUnitTurnReason::CRISIS_ORDER || reason == BattleUnitTurnReason::CRISIS_RESUME)
	{
		dreadCavalryAI::retireForActorHandoff(*this, unitId, reason);
		activeUnitId = static_cast<int32_t>(unitId);
		return;
	}
	auto unit = getForUpdate(unitId);
	bool extra = reason == BattleUnitTurnReason::MORALE
		|| reason == BattleUnitTurnReason::REDUCED_EXTRA_ACTIVATION;
	if(reason == BattleUnitTurnReason::HERO_COMMAND)
	{
		const auto side = playerToSide(battleGetOwner(unit.get()));
		if(side == BattleSide::ATTACKER || side == BattleSide::DEFENDER)
		{
			const auto secondWind = getHeroOrderState(side, HeroCommand::SECOND_WIND);
			extra = secondWind && secondWind->secondWindActive && secondWind->primaryTargetUnitId == unitId;
		}
	}
	if(reason == BattleUnitTurnReason::TURN_QUEUE || reason == BattleUnitTurnReason::AUTOMATIC_ACTION)
		seizeInitiative.begin(unitId, true);
	if(reason == BattleUnitTurnReason::TURN_QUEUE)
		for(const auto side : {BattleSide::ATTACKER, BattleSide::DEFENDER})
		{
			if(newHorizonsRapidResponse::pendingWaiter(*this, side) == unit.get())
				setRapidResponseState(side, newHorizonsRapidResponse::resolve(*this, side, true));
			else if(getRapidResponseState(side).pending() && !newHorizonsRapidResponse::pendingWaiter(*this, side))
				setRapidResponseState(side, newHorizonsRapidResponse::resolve(*this, side, false));
		}
	dreadCavalryAI::retireForActorHandoff(*this, unitId, reason);
	activeUnitId = unitId;
	if(extra)
		seizeInitiative.begin(unitId, false);
	const bool frozenNormalSlot = newHorizonsFrozen::forfeitsNormalActivation(*unit, reason);
	const bool forfeits = activationForfeit::pending(*this, *unit, reason);
	if(battleBeginsActivation(unit.get(), reason))
	{
		forfeitedActivations.erase(unitId);
		if(forfeits) forfeitedActivations.emplace(unitId, ForfeitedActivation{projectedRound, reason});
	}
	if(forfeits)
	{
		newHorizonsDivineMandate::completeDisciplineActivation(*this, unitId, forfeits);
	}
	// An extra opportunity cannot spend the normal-slot incapacitation receipt.
	if(newHorizonsFrozen::isFrozen(*unit) && !frozenNormalSlot && !forfeits)
		return;
	if(reason == BattleUnitTurnReason::ACTION_REJECTED
		|| reason == BattleUnitTurnReason::MASTER_GATE_CONTINUATION
		|| reason == BattleUnitTurnReason::PURSUIT_CONTINUATION
		|| reason == BattleUnitTurnReason::DREAD_CAVALRY_CONTINUATION
		|| reason == BattleUnitTurnReason::RANGED_ATTACK_CONTINUATION)
		return;
	if(battleBeginsActivation(unit.get(), reason))
	{
		releaseSerpentBindings(unitId);
		applyProjectedActivationStartEffects(unitId, unit, reason, timing);
	}
	bool newActivation = reason != BattleUnitTurnReason::HERO_SPELLCAST
		&& reason != BattleUnitTurnReason::UNIT_SPELLCAST;
	if(reason == BattleUnitTurnReason::HERO_COMMAND)
	{
		newActivation = false;
		if(unit)
		{
			const auto controllerSide = playerToSide(battleGetOwner(unit.get()));
			if(controllerSide == BattleSide::ATTACKER || controllerSide == BattleSide::DEFENDER)
			{
				const auto orderState = getHeroOrderState(controllerSide, HeroCommand::SECOND_WIND);
				newActivation = orderState
					&& orderState->secondWindActive
					&& orderState->primaryTargetUnitId == unitId;
			}
		}
	}
	if(newActivation)
	{
		newHorizonsSylvanAmbush::beginActivation(*this, *unit, reason == BattleUnitTurnReason::TURN_QUEUE && unit->waiting);
		unit->forestAmbush.beginActivation(reason == BattleUnitTurnReason::TURN_QUEUE && unit->waiting);
		if(reason == BattleUnitTurnReason::HERO_COMMAND)
			unit->castSpellThisTurn = false; // Match the actual armed Second Wind activation, not ordinary Orders.
		// Match the authoritative activation boundary: a rescued unit stops only
		// this activation, and its temporary Last Stand state expires when it
		// genuinely receives another one.
		unit->armorerLastStandEndedActivation = false;
		unit->armorerLastStandDefending = false;
		unit->pursuitMovementRemaining = 0;
		unit->cleaveUsedThisActivation = false;
		unit->dreadCavalryState = {};
		unit->luckyOwnAttackSequence = false;
		const auto side = playerToSide(battleGetOwner(unit.get()));
		const bool ordinaryCreature = unit->alive() && !unit->isGhost() && !unit->isTurret()
			&& !unit->hasBonusOfType(BonusType::SIEGE_WEAPON)
			&& unit->unitSlot() != SlotID::COMMANDER_SLOT_PLACEHOLDER;
		const auto * hero = side == BattleSide::ATTACKER || side == BattleSide::DEFENDER
			? battleGetFightingHero(side) : nullptr;
		if(ordinaryCreature && hero
			&& hero->hasActivePerk(newHorizonsOffense::SKILL, newHorizonsOffense::RELENTLESS_ASSAULT))
			relentlessAssaultStates.at(side).beginActivation();
	}

	if(reason != BattleUnitTurnReason::UNIT_SPELLCAST && reason != BattleUnitTurnReason::HERO_COMMAND)
		unit->removeUnitBonus(CSelector([reason](const Bonus * bonus)
		{
			return battle::timedEffects::activationExpires(*bonus, reason, false,
				newHorizonsCombatSkills::isGamblerLuckPenalty(bonus));
		}));

	if(battleBeginsActivation(unit.get(), reason))
		unit->setActivationMovementBonus(newHorizonsBattlecraft::delayedActivationMovementBonus(
			battleGetOwnerHero(unit.get()), unit.get(), reason));

	unit->afterGetsTurn(reason);
	if(forfeits)
	{
		unit->movedThisRound = true;
		if(!deferFrozenThaw) completeForfeitedActivation(unitId);
	}
	if(const auto owned = initialExportSubject())
		owned->captureBranchValues(*this);
}

void HypotheticBattle::makeWait(const battle::Unit * activeStack)
{
	if(forecast::NativeAdapter::lifecycle(*this, activeStack->unitId(), BattleUnitTurnReason::TURN_QUEUE,
		forecast::LifecyclePhase::Wait)) return;
	forecast::NativeAdapter::reserveReceipt(*this);
	auto unit = getForUpdate(activeStack->unitId());
	resetActiveUnit();
	newHorizonsForestAmbush::acceptWait(*this, *unit);
	unit->tentRiders.completeNormal(true);
	unit->afterWait();
	newHorizonsSylvanAmbush::acceptWait(*this, *unit);
	prismaticVanguardAI::completeWait(*unit);
	for(auto side : {BattleSide::ATTACKER, BattleSide::DEFENDER})
		fortuneStates.at(side).tactics.endActivation();
	if(newHorizonsBattlecraft::hasOverwatch(battleGetOwnerHero(unit.get()))
		&& unit->isShooter() && unit->battlecraftOverwatchUsedRound != getRound())
		unit->battlecraftOverwatchReadyRound = getRound();
	const auto side = playerToSide(battleGetOwner(unit.get()));
	const auto round = getRound();
	if(newHorizonsBattlecraft::canAwardBattlefieldMastery(battleGetOwnerHero(unit.get()), unit.get(),
		round, getBattlecraftMasteryAwardRound(side), BattlecraftMasteryAction::WAIT))
		awardBattlecraftMastery(side, unit->unitId(), round, BattlecraftMasteryAction::WAIT);
	unit->setActivationMovementBonus(newHorizonsBattlecraft::delayedActivationMovementBonus(
		battleGetOwnerHero(unit.get()), unit.get(), BattleUnitTurnReason::TURN_QUEUE));
	forecast::NativeAdapter::importReceipt(*this, *unit);
	if(const auto owned = initialExportSubject())
		owned->captureBranchValues(*this);
}

void HypotheticBattle::completeNormalActivation(uint32_t unitId)
{
	if(forecast::NativeAdapter::lifecycle(*this, unitId, BattleUnitTurnReason::TURN_QUEUE,
		forecast::LifecyclePhase::CompleteNormal)) return;
	forecast::NativeAdapter::completeActivation(*this, unitId);
	// Forecast consumers call this only at a completed activation boundary,
	// never for Wait/continuations; stasis passes use the separate nextTurn path.
	newHorizonsDivineMandate::completeDisciplineActivation(*this, unitId);
	const auto unit = getForUpdate(unitId);
	unit->tentRiders.completeNormal(false);
	unit->forestAmbush.finishActivation();
	unit->sylvanAmbush.finishActivation();
	for(auto side : {BattleSide::ATTACKER, BattleSide::DEFENDER})
		fortuneStates.at(side).tactics.endActivation();

}
