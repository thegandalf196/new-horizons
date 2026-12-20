/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "../../lib/battle/BattleSide.h"
#include "../../lib/battle/BeastAbility.h"
#include "../../lib/constants/EntityIdentifiers.h"

VCMI_LIB_NAMESPACE_BEGIN
class CBattleInfoCallback;
namespace battle { class Unit; }
VCMI_LIB_NAMESPACE_END
class CGameHandler;

/// Broods of Handling of Hazardous Beasts (Oviposition's hatched Wyverns, Parasitism's flies):
/// temporary stacks that leave with the battle. A brood is found by a hidden record, its marker
/// and key (the parent's unit id, or the side), and later arrivals merge into the living one.
namespace battleBroodArrival
{
struct Brood
{
	beastAbility::Ability marker;
	uint32_t key = 0;
	CreatureID creature;
	BattleSide side = BattleSide::NONE;
};

const battle::Unit * living(const CBattleInfoCallback & battle, beastAbility::Ability marker, uint32_t key);
/// Adds `count` creatures to the living brood, or forms it in the first free hex beside `anchor`.
/// False, with nothing sent, when there is no living brood and no free hex.
bool arrive(CGameHandler & handler, const CBattleInfoCallback & battle, const Brood & brood,
	const battle::Unit & anchor, int64_t count);
}
