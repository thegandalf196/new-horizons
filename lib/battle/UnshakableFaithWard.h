/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "../../Global.h"
#include "../bonuses/Bonus.h"
#include "CreatureAbility.h"
#include <vector>

class CBattleInfoCallback;
namespace battle { class Unit; }

/// Unshakable Faith under the Resistance rules: each Steadfast Soul prayer with
/// the perk wards off exactly one hostile creature affliction. Nothing is
/// drawn. A battle-long marker records the spent ward; a fresh Steadfast Soul
/// prayer clears it. Without the Resistance rules the older chance is kept.
namespace unshakableFaithWard
{
inline constexpr auto SPENT_MARKER = "newHorizons.unshakableFaith.wardSpent";

/// The Resistance rules are active, the target's prayer has the perk, the
/// affliction is one the ward covers, and the ward is unspent.
DLL_LINKAGE bool ready(const CBattleInfoCallback & battle, const CreatureAbilityDescriptor & effect,
	const battle::Unit & target);
/// The marker that spends the ward, added through the server's packet.
DLL_LINKAGE Bonus spentMarker();
/// The spent markers a fresh prayer removes.
DLL_LINKAGE std::vector<Bonus> spentMarkers(const battle::Unit & unit);
}
