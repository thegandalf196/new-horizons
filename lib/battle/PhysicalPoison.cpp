/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "PhysicalPoison.h"

#include "AfflictionDamage.h"
#include "CUnitState.h"

namespace physicalPoison
{
int64_t baseFromHealthLoss(int64_t actualHealthLoss)
{
	if(actualHealthLoss <= 0)
		return 0;
	return std::max<int64_t>(1, actualHealthLoss / 4);
}

bool apply(battle::CUnitState * target, int64_t baseDamage, int32_t sourceStackId)
{
	if(!target || baseDamage <= 0 || baseDamage < target->physicalPoisonBaseDamage)
		return false;
	target->equipmentPoison = false;
	target->physicalPoisonBaseDamage = baseDamage;
	target->physicalPoisonActivationsRemaining = 3;
	target->physicalPoisonSourceStackId = sourceStackId;
	target->physicalPoisonSpellSide = BattleSide::NONE;
	target->physicalPoisonDescriptor.reset();
	return true;
}

namespace
{
int64_t fullTickDamage(const battle::CUnitState * target)
{
	if(!target || target->physicalPoisonBaseDamage <= 0
		|| target->physicalPoisonActivationsRemaining <= 0)
		return 0;
	if(target->equipmentPoison) return target->physicalPoisonBaseDamage;
	const int activationIndex = 3 - target->physicalPoisonActivationsRemaining;
	const int64_t base = target->physicalPoisonBaseDamage;
	if(activationIndex == 1)
		return base > std::numeric_limits<int64_t>::max() - base / 2
			? std::numeric_limits<int64_t>::max() : base + base / 2;
	if(activationIndex >= 2)
		return base > std::numeric_limits<int64_t>::max() / 2
		? std::numeric_limits<int64_t>::max() : base * 2;
	return base;
}
}

int64_t tickDamage(const battle::CUnitState * target)
{
	const auto damage = fullTickDamage(target);
	return damage > 0 ? afflictionDamage::received(*target, damage) : damage;
}

void advance(battle::CUnitState * target)
{
	if(!target || target->physicalPoisonActivationsRemaining <= 0)
		return;
	--target->physicalPoisonActivationsRemaining;
	if(target->physicalPoisonActivationsRemaining == 0)
		clear(target);
}

void clear(battle::CUnitState * target)
{
	if(!target)
		return;
	target->equipmentPoison = false;
	target->physicalPoisonBaseDamage = 0;
	target->physicalPoisonActivationsRemaining = 0;
	target->physicalPoisonSourceStackId = -1;
	target->physicalPoisonSpellSide = BattleSide::NONE;
	target->physicalPoisonDescriptor.reset();
}
}
