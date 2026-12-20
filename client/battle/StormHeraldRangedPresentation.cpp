/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "StormHeraldRangedPresentation.h"
#include "CreatureAnimation.h"
#include "../../lib/CStack.h"
#include "../../lib/battle/NewHorizonsConfluxCombatSpecialties.h"

namespace stormHeraldRangedPresentation
{
namespace
{
std::optional<Pose> stormHeraldPose(const CBattleInfoCallback & callback, const CStack & stack,
	const CreatureAnimation & animation, ECreatureAnimType group)
{
	ECreatureAnimType shoot;
	ECreatureAnimType attack;
	switch(group)
	{
		case ECreatureAnimType::SHOOT_UP:
		case ECreatureAnimType::ATTACK_UP:
			shoot = ECreatureAnimType::SHOOT_UP;
			attack = ECreatureAnimType::ATTACK_UP;
			break;
		case ECreatureAnimType::SHOOT_FRONT:
		case ECreatureAnimType::ATTACK_FRONT:
			shoot = ECreatureAnimType::SHOOT_FRONT;
			attack = ECreatureAnimType::ATTACK_FRONT;
			break;
		case ECreatureAnimType::SHOOT_DOWN:
		case ECreatureAnimType::ATTACK_DOWN:
			shoot = ECreatureAnimType::SHOOT_DOWN;
			attack = ECreatureAnimType::ATTACK_DOWN;
			break;
		default: return std::nullopt;
	}
	return fallbackPose(convertedAir(callback, stack), shoot,
		animation.framesInGroup(shoot), animation.framesInGroup(attack));
}
}

bool nativeShot(const CBattleInfoCallback & callback, const CStack & stack)
{
	return newHorizonsConfluxCombat::stormHeraldJumps(callback, stack) > 0;
}

bool convertedAir(const CBattleInfoCallback &, const CStack & stack)
{
	// Air Elementals shoot natively but have no shooting animation or missile:
	// borrow the attack pose and the Storm Elemental's projectile and sound.
	return stack.creatureId() == CreatureID(CreatureID::AIR_ELEMENTAL) && stack.isShooter();
}

ECreatureAnimType shootingGroup(const CBattleInfoCallback & callback, const CStack & stack,
	const CreatureAnimation & animation, ECreatureAnimType requested)
{
	const auto pose = stormHeraldPose(callback, stack, animation, requested);
	return pose ? pose->group : requested;
}

std::optional<std::size_t> climaxForShot(const CBattleInfoCallback & callback, const CStack & stack,
	const CreatureAnimation & animation, ECreatureAnimType selected)
{
	const auto pose = stormHeraldPose(callback, stack, animation, selected);
	return pose && pose->group == selected ? std::optional<std::size_t>(pose->climaxFrame) : std::nullopt;
}
}
