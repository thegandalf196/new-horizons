/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "../../bonuses/BonusSelector.h"
#include "../../constants/EntityIdentifiers.h"

VCMI_LIB_NAMESPACE_BEGIN

class CBonusSystemNode;
class IBonusBearer;
class JsonNode;

/// Creatures have two Attack Skills. Both are PRIMARY_SKILL/ATTACK bonuses; a
/// creature's own base is one bonus limited to melee and one limited to ranged
/// combat, and an unlimited bonus (hero Attack, artifacts, experience) feeds
/// both. A reader must therefore always name the mode: selecting
/// PRIMARY_SKILL/ATTACK without an effect range on a creature, an army stack
/// or a battle unit adds the two bases together.
namespace creatureAttackSkill
{
struct Base
{
	int32_t melee = 0;
	int32_t ranged = 0;

	bool operator==(const Base &) const = default;
};

/// Every Attack bonus that counts in the given mode, whatever its source.
DLL_LINKAGE const CSelector & selector(bool ranged);
/// Cache key that belongs to selector(ranged).
DLL_LINKAGE const std::string & cachingKey(bool ranged);
/// Attack Skill of any bonus bearer in the given mode.
DLL_LINKAGE int32_t value(const IBonusBearer & bearer, bool ranged);

/// "meleeAttack" and "rangedAttack"; "attack" stands for whichever is absent.
DLL_LINKAGE Base baseFromJson(const JsonNode & creature);
/// Creates or updates the creature definition's two base bonuses.
DLL_LINKAGE void setBase(CBonusSystemNode & definition, CreatureID creature, const Base & base);
/// What the creature definition itself contributes in the given mode.
DLL_LINKAGE int32_t base(const CBonusSystemNode & definition, bool ranged);
}

VCMI_LIB_NAMESPACE_END
