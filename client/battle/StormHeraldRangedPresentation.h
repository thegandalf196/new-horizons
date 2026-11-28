/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "BattleConstants.h"
#include <algorithm>
#include <cstddef>
#include <optional>

class CBattleInfoCallback;
class CStack;
class CreatureAnimation;

namespace stormHeraldRangedPresentation
{
struct Pose
{
	ECreatureAnimType group;
	std::size_t climaxFrame;
};

inline std::optional<Pose> fallbackPose(bool convertedAir, ECreatureAnimType requested,
	std::size_t nativeShootingFrames, std::size_t nativeAttackFrames)
{
	if(!convertedAir || nativeShootingFrames != 0 || nativeAttackFrames == 0)
		return std::nullopt;
	ECreatureAnimType attack;
	switch(requested)
	{
		case ECreatureAnimType::SHOOT_UP: attack = ECreatureAnimType::ATTACK_UP; break;
		case ECreatureAnimType::SHOOT_FRONT: attack = ECreatureAnimType::ATTACK_FRONT; break;
		case ECreatureAnimType::SHOOT_DOWN: attack = ECreatureAnimType::ATTACK_DOWN; break;
		default: return std::nullopt;
	}
	return Pose{attack, std::min<std::size_t>(3, nativeAttackFrames - 1)};
}

bool nativeShot(const CBattleInfoCallback &, const CStack &);
bool convertedAir(const CBattleInfoCallback &, const CStack &);
ECreatureAnimType shootingGroup(const CBattleInfoCallback &, const CStack &,
	const CreatureAnimation &, ECreatureAnimType requested);
std::optional<std::size_t> climaxForShot(const CBattleInfoCallback &, const CStack &,
	const CreatureAnimation &, ECreatureAnimType selected);
}
