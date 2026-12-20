/*
 * UnitStateJsonSerialization.cpp, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#include "StdInc.h"
#include "CUnitState.h"
#include "UnitStateEffectReceipts.h"
#include "PhysicalPoisonSpellOrigin.h"
#include "NewHorizonsBloodrage.h"
#include "../json/JsonNode.h"
#include "../serializer/JsonSerializeFormat.h"
#include "../spells/NewHorizonsMagic.h"

namespace battle
{
void CUnitState::serializeJsonActivationState(JsonSerializeFormat & handler)
{
	if(heroicSpiritMoralePending && !heroicSpiritRetaliation)
		throw std::runtime_error("Invalid pending Heroic Spirit receipt");
	JsonNode dreadCavalry;
	if(handler.saving)
		dreadCavalry = dreadCavalryState.toJson();
	if(!handler.saving || dreadCavalryState.hasState())
		handler.serializeRaw("dreadCavalry", dreadCavalry, std::nullopt);
	if(!handler.saving)
		dreadCavalryState = DreadCavalryState::fromJson(dreadCavalry);
	JsonNode confusion;
	if(handler.saving)
		confusion = confusionState.toJson();
	handler.serializeRaw("confusion", confusion, std::nullopt);
	if(!handler.saving)
		confusionState = ConfusionState::fromJson(confusion);
	serializePassiveFactionUnitState(handler, demonicGateOpened, physicalPoisonSpellSide);
	handler.serializeBool("cloned", cloned);
	handler.serializeBool("defending", defending);
	handler.serializeBool("movedDefendStance", movedDefendStance);
	handler.serializeBool("movedThisActivation", movedThisActivation);
	handler.serializeInt("opportunityAttacksUsed", opportunityAttacksUsed, 0);
	handler.serializeBool("drainedMana", drainedMana);
	handler.serializeBool("fear", fear);
	handler.serializeBool("hadMorale", hadMorale);
	handler.serializeBool("moraleExtraActivation", moraleExtraActivation);
	handler.serializeBool("heroicSpiritRetaliation", heroicSpiritRetaliation);
	handler.serializeBool("heroicSpiritMoralePending", heroicSpiritMoralePending);
	handler.serializeBool("castSpellThisTurn", castSpellThisTurn);
	handler.serializeBool("ghost", ghost);
	handler.serializeBool("ghostPending", ghostPending);
	handler.serializeBool("moved", movedThisRound);
	handler.serializeInt("pursuitMovementRemaining", pursuitMovementRemaining, 0);
	if(pursuitMovementRemaining < 0)
		throw std::runtime_error("Invalid negative Pursuit movement allowance");
	handler.serializeBool("luckyOwnAttackSequence", luckyOwnAttackSequence);
	handler.serializeBool("cleaveUsedThisActivation", cleaveUsedThisActivation);
	handler.serializeInt("rangedFollowUpDamagePercent", rangedFollowUpDamagePercent, 0);
	handler.serializeBool("sparePartReady", sparePartReady);
	handler.serializeInt("capacitorShredBasisPoints", capacitorShredBasisPoints, 0);
	if(capacitorShredBasisPoints < 0 || capacitorShredBasisPoints > 10000)
		throw std::runtime_error("Invalid Arcane Capacitor shred");
	if(rangedFollowUpDamagePercent < 0 || rangedFollowUpDamagePercent > 100)
		throw std::runtime_error("Invalid saved ranged follow-up state");
	handler.serializeInt("archeryCounterfireRound", archeryCounterfireRound, -1);
	handler.serializeInt("aerialRetaliationRound", aerialRetaliationRound, -1);
	if(aerialRetaliationRound < -1)
		throw std::runtime_error("Invalid Aerial Supremacy round marker");
	handler.serializeInt("archeryDeadeyeRound", archeryDeadeyeRound, -1);
	handler.serializeInt("archerySuppressionActivationSerial", archerySuppressionActivationSerial, -1);
	handler.serializeInt("archeryRainOfArrowsActivationSerial", archeryRainOfArrowsActivationSerial, -1);
	handler.serializeInt("archeryCrossfireRound", archeryCrossfireRound, -1);
	handler.enterArray("archeryCrossfireAttackers").serializeArray(archeryCrossfireAttackers);
	handler.enterArray("archeryCrossfireDefenders").serializeArray(archeryCrossfireDefenders);
	handler.serializeInt("noQuarterMoraleActivationsRemaining", noQuarterMoraleActivationsRemaining, 0);
	if(noQuarterMoraleActivationsRemaining < 0 || noQuarterMoraleActivationsRemaining > 2)
		throw std::runtime_error("Invalid No Quarter morale lifetime");
	handler.serializeInt("personalBloodrageIncrement", personalBloodrageIncrement, 0);
	handler.serializeBool("veteranCohesionEarned", veteranCohesionEarned);
	if(!newHorizonsBloodrage::isValidPersonalIncrement(personalBloodrageIncrement))
		throw std::runtime_error("Invalid personal Bloodrage increment");
	handler.serializeInt("capacityRegenerationRemainderTenths", capacityRegenerationRemainderTenths, 0);
	if(capacityRegenerationRemainderTenths < 0 || capacityRegenerationRemainderTenths > 9)
		throw std::runtime_error("Invalid capacity regeneration remainder");
	handler.serializeInt("regenerationRateMillionths", regenerationRateMillionths, 0);
	handler.serializeInt("regenerationPendingMicroHealth", regenerationPendingMicroHealth, 0);
	if(regenerationRateMillionths < 0
		|| regenerationRateMillionths > newHorizonsMagic::REGENERATION_MAX_RATE_MILLIONTHS
		|| regenerationPendingMicroHealth < 0)
		throw std::runtime_error("Invalid saved Regeneration state");
	handler.serializeBool("summoned", summoned);
	handler.serializeBool("natureSummoned", natureSummoned);
}

void CUnitState::serializeJsonDefenseState(JsonSerializeFormat & handler)
{
	serializeWaitActionState(handler);
	serializeJsonRoundReceipts(handler);
	handler.serializeInt("activationMovementBonus", activationMovementBonus, 0);
	handler.serializeInt("frozenAppliedRound", frozenAppliedRound, -1);
	if(frozenAppliedRound < -1)
		throw std::runtime_error("Invalid Frozen application round");
	if(activationMovementBonus < 0)
		throw std::runtime_error("Invalid negative activation movement bonus");
	handler.serializeInt("defensiveStanceMeleeBonus", defensiveStanceMeleeBonus, 0);
	handler.serializeInt("defensiveStanceRangedBonus", defensiveStanceRangedBonus, 0);
	handler.serializeBool("battlecraftDefendMasteryDoubled", battlecraftDefendMasteryDoubled);
	handler.serializeBool("armorerLastStandEndedActivation", armorerLastStandEndedActivation);
	handler.serializeBool("armorerLastStandDefending", armorerLastStandDefending);
	handler.serializeBool("bulwarkPreemptiveUsed", bulwarkPreemptiveUsed);
	handler.serializeBool("bulwarkMireGripApplied", bulwarkMireGripApplied);
	handler.serializeInt("bulwarkDefendPhysicalDamage", bulwarkDefendPhysicalDamage, 0);
	if(bulwarkDefendPhysicalDamage < 0)
		throw std::runtime_error("Invalid negative Bulwark damage accumulator");
	handler.serializeInt("veteranPhysicalDamageSinceActivation", veteranPhysicalDamageSinceActivation, 0);
	if(veteranPhysicalDamageSinceActivation < 0)
		throw std::runtime_error("Invalid negative Veteran damage accumulator");
	handler.serializeInt("bulwarkImmovableRound", bulwarkImmovableRound, -1);
	if(bulwarkImmovableRound < -1)
		throw std::runtime_error("Invalid Bulwark perk round marker");
	handler.serializeInt("armorerBastionRound", armorerBastionRound, -1);
	if(armorerBastionRound < -1)
		throw std::runtime_error("Invalid Armorer Bastion round marker");
	handler.serializeInt("bulwarkToxicSpinesRound", bulwarkToxicSpinesRound, -1);
	if(bulwarkToxicSpinesRound < -1)
		throw std::runtime_error("Invalid Toxic Spines round marker");
}

void CUnitState::serializeJsonRecoveryState(JsonSerializeFormat & handler)
{
	handler.serializeBool("equipmentPoison", equipmentPoison);
	handler.serializeInt("physicalPoisonBaseDamage", physicalPoisonBaseDamage, 0);
	handler.serializeInt("physicalPoisonActivationsRemaining", physicalPoisonActivationsRemaining, 0);
	handler.serializeInt("physicalPoisonSourceStackId", physicalPoisonSourceStackId, -1);
	if(!validPhysicalPoisonSpellOrigin(physicalPoisonSpellSide)
		|| (physicalPoisonSpellSide != BattleSide::NONE && physicalPoisonBaseDamage == 0)
		|| (equipmentPoison && (physicalPoisonSpellSide != BattleSide::NONE || physicalPoisonActivationsRemaining > 2 || physicalPoisonBaseDamage == 0))
		|| physicalPoisonBaseDamage < 0 || physicalPoisonActivationsRemaining < 0
		|| physicalPoisonActivationsRemaining > 3
		|| ((physicalPoisonBaseDamage == 0) != (physicalPoisonActivationsRemaining == 0)))
		throw std::runtime_error("Invalid physical Poison state");
	serializePhysicalPoisonDescriptor(handler, *this);
	redemptionShield.serializeJson(handler);
	arcaneWard.serializeJson(handler);
	tentRiders.serializeJson(handler);
	cartIgnition.serializeJson(handler);
	handler.serializeBool("completedActionThisRound", completedActionThisRound);
	handler.serializeInt("guardianSpiritHitPoints", guardianSpiritHitPoints, 0);
	handler.serializeInt("guardianSpiritRoundsRemaining", guardianSpiritRoundsRemaining, 0);
	if(guardianSpiritHitPoints < 0 || guardianSpiritRoundsRemaining < 0
		|| ((guardianSpiritHitPoints == 0) != (guardianSpiritRoundsRemaining == 0)))
		throw std::runtime_error("Invalid Guardian Spirit state");
	handler.serializeInt("summonRoundsRemaining", summonRoundsRemaining, 0);
	if(summonRoundsRemaining < 0 || (summonRoundsRemaining > 0 && (!summoned || cloned)))
		throw std::runtime_error("Invalid saved temporary summon lifetime");
	handler.serializeInt("phantomInitialIntegrity", phantomInitialIntegrity, 0);
	handler.serializeInt("phantomIntegrity", phantomIntegrity, 0);
	handler.serializeInt("phantomRoundsRemaining", phantomRoundsRemaining, 0);
	handler.serializeInt("phantomShadowGiftMaximumHealthLost", phantomShadowGiftMaximumHealthLost, 0);
	if(phantomShadowGiftMaximumHealthLost < 0
		|| phantomShadowGiftMaximumHealthLost > phantomInitialIntegrity)
		throw std::runtime_error("Invalid Phantom Army Shadow Gift cap loss");
}

void CUnitState::serializeJsonBodyState(JsonSerializeFormat & handler)
{
	handler.serializeStruct("casts", casts);
	handler.serializeStruct("counterAttacks", counterAttacks);
	handler.serializeStruct("shots", shots);
	handler.serializeInt("capacityHealthReferenceMax", capacityHealthReferenceMax, 0);
	handler.serializeInt("cloneID", cloneID);
	serializeStateCreature(handler, "battleFormCreature", battleFormCreatureId);
	serializeStateCreature(handler, "battleFormOriginalCreature", battleFormOriginalCreatureId);
	handler.serializeInt("battleFormRoundsRemaining", battleFormRoundsRemaining, 0);
	handler.serializeBool("battleFormRestorationPending", battleFormRestorationPending, false);
	handler.serializeInt("battleFormOriginalMaxHealth", battleFormOriginalMaxHealth, 0);
	handler.serializeInt("battleFormOriginalCount", battleFormOriginalCount, 0);
	handler.serializeInt("battleFormInitiativeSnapshot", battleFormInitiativeSnapshot, 0);
	handler.serializeBool("battleFormInitiativeSnapshotActive", battleFormInitiativeSnapshotActive, false);
	handler.serializeInt("battleFormOriginalCapacityHealthReferenceMax", battleFormOriginalCapacityHealthReferenceMax, 0);
	handler.serializeInt("battleFormOriginalCapacityRegenerationRemainderTenths", battleFormOriginalCapacityRegenerationRemainderTenths, 0);
	handler.serializeStruct("battleFormOriginalHealth", battleFormOriginalHealth);
	if(!handler.saving && hasBattleFormState())
		onBattleFormChanged();
	handler.serializeStruct("health", health);
	if(capacityHealthReferenceMax < 0
		|| (capacityHealthReferenceMax > 0 && !health.isCapacityHealthTracking())
		|| (capacityHealthReferenceMax == 0 && capacityRegenerationRemainderTenths != 0))
		throw std::runtime_error("Invalid capacity health reference state");
	if(battleFormRoundsRemaining < 0 || battleFormOriginalMaxHealth < 0 || battleFormOriginalCount < 0
		|| battleFormOriginalCapacityHealthReferenceMax < 0
		|| battleFormOriginalCapacityRegenerationRemainderTenths < 0
		|| battleFormOriginalCapacityRegenerationRemainderTenths > 9)
		throw std::runtime_error("Invalid battle-form metadata");
	if(hasBattleForm())
	{
		if((battleFormRestorationPending && battleFormRoundsRemaining != 1)
			|| !battleFormOriginalCreatureId.hasValue()
			|| battleFormOriginalMaxHealth <= 0 || battleFormOriginalCount != unitBaseAmount()
			|| !battleFormOriginalHealth.isBattleFormProvenance()
			|| battleFormOriginalHealth.getTemporaryHitPoints() != 0
			|| capacityHealthReferenceMax != 0 || capacityRegenerationRemainderTenths != 0
			|| health.total() != battleFormOriginalHealth.total()
			|| health.getCreatureHealthAvailable() != battleFormOriginalHealth.getCreatureHealthAvailable())
			throw std::runtime_error("Invalid active battle-form health state");
	}
	else if(battleFormCreatureId.hasValue() || battleFormRoundsRemaining != 0
		|| battleFormRestorationPending
		|| battleFormInitiativeSnapshotActive
		|| battleFormOriginalMaxHealth != 0 || battleFormOriginalCount != 0
		|| battleFormOriginalCapacityHealthReferenceMax != 0
		|| battleFormOriginalCapacityRegenerationRemainderTenths != 0
		|| battleFormOriginalHealth.isBattleFormProvenance()
		|| health.getTotalHealthOverride() != 0)
		throw std::runtime_error("Invalid inactive battle-form state");

	si16 posValue = position.toInt();
	handler.serializeInt("position", posValue);
	if(!handler.saving) setPosition(posValue); // JSON load ends with a revision bump.
}

void CUnitState::serializeJson(JsonSerializeFormat & handler)
{
	// Keep the established field and validation order for historical JSON.
	serializeJsonActivationState(handler);
	serializeJsonDefenseState(handler);
	serializeJsonRecoveryState(handler);
	serializeJsonBodyState(handler);
}
}
