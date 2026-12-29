/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "../../../lib/battle/BattleInfo.h"
#include "../../../lib/battle/CObstacleInstance.h"
#include "../../../lib/spells/CSpell.h"

/// Obstacles as Land Mine and Quicksand leave them: their owner sees them, the other side does not.
namespace hiddenObstacles
{
inline constexpr int MINE_DAMAGE = 107;

inline std::shared_ptr<SpellCreatedObstacle> place(BattleInfo & battle, SpellID spell, BattleSide owner, const BattleHex & hex)
{
	const bool mine = spell == SpellID(SpellID::LAND_MINE);
	auto obstacle = std::make_shared<SpellCreatedObstacle>();
	obstacle->uniqueID = battle.nextObstacleId();
	obstacle->ID = spell.getNum();
	obstacle->casterSide = owner;
	obstacle->pos = hex;
	obstacle->customSize.insert(hex);
	obstacle->hidden = true;
	obstacle->nativeVisible = false;
	obstacle->passable = true;
	obstacle->trap = !mine;
	obstacle->removeOnTrigger = mine;
	obstacle->trigger = mine ? SpellID(SpellID::decode("core:landMineTrigger")) : SpellID(SpellID::NONE);
	obstacle->minimalDamage = mine ? MINE_DAMAGE : 0;
	obstacle->damageSnapshot = mine;
	battle.obstacles.push_back(obstacle);
	return obstacle;
}

inline bool present(const BattleInfo & battle, const std::shared_ptr<SpellCreatedObstacle> & obstacle)
{
	return std::ranges::any_of(battle.obstacles, [&](const auto & candidate) { return candidate->uniqueID == obstacle->uniqueID; });
}
}
