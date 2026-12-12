/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "NewHorizonsCartEffects.h"
#include "BattleAttackInfo.h"
#include "BodyHealthLoss.h"
#include "CBattleInfoCallback.h"
#include "CUnitState.h"
#include "NewHorizonsCombatSkills.h"
#include "NewHorizonsMagicalAbilityDamage.h"
#include "NewHorizonsToxicSting.h"
#include "NewHorizonsBulwark.h"
#include <algorithm>

namespace newHorizonsCartEffects
{
PrimaryHit primaryHit(const CBattleInfoCallback & battle, const BattleAttackInfo & attack, int64_t appliedDamage, int64_t temporaryHealthBefore)
{
	PrimaryHit result;
	if(appliedDamage <= 0 || !attack.equipmentChosenAttack || !attack.attacker || !attack.defender || attack.retaliation
		|| attack.secondaryAttack || attack.bracePreemptive || attack.preemptiveDamagePercent > 0
		|| attack.cleaveDamagePercent > 0 || !newHorizonsCombatSkills::isOrdinaryCreatureAttacker(attack.attacker)
		|| battle.battleGetOwner(attack.attacker) == battle.battleGetOwner(attack.defender))
		return result;
	result.source = attack.attacker->unitId();
	result.target = attack.defender->unitId();
	const auto * hero = commander(battle, attack.attacker);
	const auto lost = battle::bodyHealthLoss(appliedDamage, temporaryHealthBefore);
	if(attack.shooting && hellforgeShooter(*attack.attacker)
		&& !attack.defender->isClone() && attack.defender->getPosition().isAvailable()
		&& equipped(battle, hero, FactionID::INFERNO))
	{
		result.hellforge = fraction(lost, hellforgeBasisPoints(cartScaling(hero)));
		result.ignitionHex = attack.defender->getPosition();
	}
	if(attack.equipmentPoisonAvailable && attack.shooting && attack.physicalDamage
		&& venomShooter(*attack.attacker) && equipped(battle, hero, FactionID::FORTRESS))
		result.poison = fraction(lost, venomBasisPoints(cartScaling(hero)));
	if(attack.shooting && capacitorShooter(*attack.attacker) && !attack.defender->hasBonusOfType(BonusType::SIEGE_WEAPON)
		&& !attack.defender->isTurret() && equipped(battle, hero, FactionID::TOWER))
		result.capacitorShred = capacitorShredBasisPoints(cartScaling(hero));
	return result;
}
bool applyIgnition(battle::CUnitState & target, const PrimaryHit & prepared)
{
	if(prepared.hellforge <= 0 || target.unitId() != prepared.target || !target.alive()
		|| target.isGhost() || target.isClone())
		return false;
	return target.cartIgnition.apply(prepared.ignitionHex, prepared.hellforge, prepared.source);
}
bool applyCapacitor(battle::CUnitState & target, const PrimaryHit & prepared)
{
	if(prepared.capacitorShred <= 0 || target.unitId() != prepared.target || !target.alive()
		|| target.capacitorShredBasisPoints >= 10000)
		return false;
	target.capacitorShredBasisPoints = static_cast<int32_t>(std::min<int64_t>(10000,
		int64_t{target.capacitorShredBasisPoints} + prepared.capacitorShred));
	return true;
}
int64_t hellforgeDamage(const CBattleInfoCallback & battle, const battle::Unit & target, int64_t raw)
{
	return raw > 0 ? newHorizonsMagicalAbilityDamage::adjustFireDamage(battle, target, raw) : 0;
}
bool applyPoison(battle::CUnitState & target, const PrimaryHit & prepared, PlayerColor sourceOwner)
{
	if(prepared.poison <= 0 || target.unitId() != prepared.target || !newHorizonsToxicSting::livingTarget(target)
		|| prepared.poison < newHorizonsBulwark::physicalPoisonTickDamage(&target))
		return false;
	if(prepared.source > static_cast<uint32_t>(std::numeric_limits<int32_t>::max()))
		throw std::runtime_error("Equipment Poison source exceeds unit identity range");
	target.physicalPoisonBaseDamage = prepared.poison;
	target.physicalPoisonActivationsRemaining = 2;
	target.physicalPoisonSourceStackId = static_cast<int32_t>(prepared.source);
	target.physicalPoisonSpellSide = BattleSide::NONE;
	target.equipmentPoison = true;
	target.physicalPoisonDescriptor = creatureAbility::nativeAffliction(creatureAbility::Native::PHYSICAL_POISON,
		creatureAbility::Family::BATTLEFIELD, sourceOwner);
	return true;
}
}
