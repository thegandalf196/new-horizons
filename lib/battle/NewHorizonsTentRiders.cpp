/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "NewHorizonsTentRiders.h"
#include "NewHorizonsSupportEquipment.h"
#include "FirstAidTreatment.h"
#include "CBattleInfoCallback.h"
#include "CUnitState.h"
#include "BattleAttackInfo.h"
#include "NewHorizonsCombatSkills.h"
#include "../bonuses/BonusParameters.h"
#include "../bonuses/BonusList.h"
#include "../mapObjects/CGHeroInstance.h"
#include "../entities/hero/NewHorizonsCapabilityRules.h"
#include <algorithm>
#include <limits>
#include <stdexcept>

namespace newHorizonsEquipment
{
bool isTentRiderBonus(const Bonus * bonus)
{
	return bonus && bonus->source == BonusSource::OTHER
		&& bonus->sid == BonusSourceID(ArtifactID(ArtifactID::FIRST_AID_TENT))
		&& (bonus->stacking == "new-horizons:equipment.hut" || bonus->stacking == "new-horizons:equipment.sanctuary"
			|| bonus->stacking == "fireShield")
		&& bonus->parameters && bonus->parameters->toCustom<JsonNode>()["equipmentTentRider"].isString();
}

const battle::TentRiderState & tentRiders(const battle::Unit & unit)
{
	static const battle::TentRiderState absent;
	const auto * state = dynamic_cast<const battle::CUnitState *>(&unit);
	return state ? state->tentRiders : absent;
}

battle::TentRiderState tentRiderGrant(FactionID faction, int siege)
{
	if(siege < 0)
		throw std::invalid_argument("Negative Siege for Tent rider");
	battle::TentRiderState result;
	const auto bounded = [](int64_t value, int limit = std::numeric_limits<int>::max())
	{
		return static_cast<int>(std::min<int64_t>(value, limit));
	};
	if(faction == FactionID::RAMPART)
		result.grovePendingHP = 10 + int64_t{3} * siege / 10;
	else if(faction == FactionID::TOWER)
		result.wardRemainingHP = 20 + int64_t{8} * siege / 10;
	else if(faction == FactionID::INFERNO)
		result.painReturnBasisPoints = bounded(1000 + int64_t{15} * siege);
	else if(faction == FactionID::DUNGEON)
		result.apothecaryBasisPoints = bounded(1000 + int64_t{20} * siege, 10000);
	else if(faction == FactionID::STRONGHOLD)
		result.yurtBasisPoints = bounded(500 + int64_t{20} * siege);
	else if(faction == FactionID::FORTRESS)
		result.hutReductionBasisPoints = bounded(800 + int64_t{12} * siege, 10000);
	else if(faction == FactionID::CONFLUX)
		result.sanctuaryBasisPoints = bounded(1000 + int64_t{20} * siege, 7500);
	return result;
}

bool grantTentRider(battle::TentRiderState & current, const battle::TentRiderState & grant)
{
	const auto before = current;
	current.grovePendingHP = std::max(current.grovePendingHP, grant.grovePendingHP);
	current.wardRemainingHP = std::max(current.wardRemainingHP, grant.wardRemainingHP);
	current.painReturnBasisPoints = std::max(current.painReturnBasisPoints, grant.painReturnBasisPoints);
	current.apothecaryBasisPoints = std::max(current.apothecaryBasisPoints, grant.apothecaryBasisPoints);
	current.yurtBasisPoints = std::max(current.yurtBasisPoints, grant.yurtBasisPoints);
	current.hutReductionBasisPoints = std::max(current.hutReductionBasisPoints, grant.hutReductionBasisPoints);
	current.sanctuaryBasisPoints = std::max(current.sanctuaryBasisPoints, grant.sanctuaryBasisPoints);
	return current != before;
}

bool tentRiderUseful(const CBattleInfoCallback & battle, const battle::Unit * healer, const battle::Unit * patient)
{
	if(!eligibleTentPatient(battle, healer, patient) || battle.battleGetActivationOutputPercent(healer) != 100)
		return false;
	const auto * hero = battle.battleGetOwnerHero(healer);
	const auto siege = hero ? hero->getSiegeCapabilities() : std::nullopt;
	const auto grant = tentRiderGrant(manufacture(hero, ArtifactPosition::MACH3), siege ? std::max(0, siege->siegeRating) : 0);
	const auto & current = tentRiders(*patient);
	const bool attacker = newHorizonsCombatSkills::isOrdinaryCreatureAttacker(patient);
	return (patient->getSurvivingMissingHealth() > 0 && grant.grovePendingHP > current.grovePendingHP)
		|| grant.wardRemainingHP > current.wardRemainingHP
		|| grant.painReturnBasisPoints > current.painReturnBasisPoints
		|| (attacker && grant.apothecaryBasisPoints > current.apothecaryBasisPoints)
		|| (attacker && grant.yurtBasisPoints > current.yurtBasisPoints)
		|| grant.hutReductionBasisPoints > current.hutReductionBasisPoints
		|| grant.sanctuaryBasisPoints > current.sanctuaryBasisPoints;
}

namespace
{
bool chosenPrimary(const CBattleInfoCallback & battle, const BattleAttackInfo & attack)
{
	if(!attack.attacker || !attack.defender || attack.secondaryAttack
		|| attack.retaliation || attack.bracePreemptive || attack.cleaveDamagePercent > 0
		|| !newHorizonsCombatSkills::isOrdinaryCreatureAttacker(attack.attacker))
		return false;
	const auto & state = tentRiders(*attack.attacker);
	return state.normalActivation && state.outgoingArmed
		&& (!state.selectedAttack || state.primaryTarget == attack.defender->unitId())
		&& battle.battleGetActivationOutputPercent(attack.attacker) == 100;
}
}
int tentAttackPenetrationBasisPoints(const CBattleInfoCallback & battle, const BattleAttackInfo & attack)
{
	return chosenPrimary(battle, attack) && attack.physicalDamage && attack.ordinaryAttackIndex == 0
		? tentRiders(*attack.attacker).apothecaryBasisPoints : 0;
}
int tentAttackDamageBasisPoints(const CBattleInfoCallback & battle, const BattleAttackInfo & attack)
{
	return chosenPrimary(battle, attack) ? tentRiders(*attack.attacker).yurtBasisPoints : 0;
}

int64_t tentPainReturnDamage(int64_t lost, int64_t rate)
{
	if(lost <= 0 || rate <= 0)
		return 0;
	const auto maximum = std::numeric_limits<int64_t>::max();
	const auto whole = lost / 10000;
	if(whole > maximum / rate)
		return maximum;
	const auto residue = lost % 10000;
	const auto remainder = residue * (rate / 10000) + residue * (rate % 10000) / 10000;
	const auto integral = whole * rate;
	return integral > maximum - remainder ? maximum : integral + remainder;
}

TentFireShieldProfile captureTentFireShield(const battle::Unit & bearer)
{
	TentFireShieldProfile profile;
	profile.equipmentBasisPoints = tentRiders(bearer).painReturnBasisPoints;
	const auto script = ScriptID(ScriptID::decode("core:fireShield"));
	const auto bonuses = bearer.getUnstackedBonuses(Selector::typeSubtype(BonusType::COMBAT_EVENT_TRIGGER,
		BonusSubtypeID(script)));
	for(const auto & bonus : *bonuses)
		if(!isTentRiderBonus(bonus.get()))
			profile.ordinaryBasisPoints = std::max(profile.ordinaryBasisPoints, int64_t{bonus->val} * 100);
	return profile;
}

int64_t tentFireShieldReturnDamage(const TentFireShieldProfile & profile, int64_t bodyLoss,
	int64_t damageBeforeDefense, int64_t healthBeforeAttack, bool primary)
{
	const auto ordinary = tentPainReturnDamage(std::min(damageBeforeDefense, healthBeforeAttack), profile.ordinaryBasisPoints);
	const auto equipment = primary ? tentPainReturnDamage(bodyLoss, profile.equipmentBasisPoints) : 0;
	return std::max(ordinary, equipment);
}

int64_t tentFireShieldReturnDamage(const battle::Unit & bearer, int64_t bodyLoss,
	int64_t damageBeforeDefense, int64_t healthBeforeAttack, bool primary)
{
	return tentFireShieldReturnDamage(captureTentFireShield(bearer), bodyLoss, damageBeforeDefense, healthBeforeAttack, primary);
}
}
