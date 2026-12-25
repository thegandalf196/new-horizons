/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "../../Global.h"

class CBattleInfoCallback;
class CSpell;
class MetaString;
class ServerCallback;
namespace battle { class Unit; }
namespace spells { class Mechanics; }

/// Mirror Scales under the Resistance rules: a stack with MAGIC_MIRROR turns
/// the first hostile single-target hero spell cast on it in each battle onto
/// the nearest enemy stack. No chance is drawn. A turned spell keeps its level
/// for Spell Grounding, loses the caster's penetration and is never turned
/// again. Without the Resistance rules the older percentage roll is kept.
namespace newHorizonsMirrorScales
{
/// Stacking key of the battle-long marker of a stack that has turned its spell.
inline constexpr auto SPENT_MARKER = "newHorizons.mirrorScales.spent";

/// Stacking key of the marker of the stack for which the item of its hero has turned a spell.
inline constexpr auto ITEM_SPENT_MARKER = "newHorizons.mirrorItem.spent";

/// An item gives the ability to the whole army of a hero, once in a battle for all of them.
DLL_LINKAGE bool itemReady(const CBattleInfoCallback & battle, const battle::Unit & bearer);
/// The stack has Mirror Scales of its own and has not used them in this battle.
DLL_LINKAGE bool ready(const battle::Unit & bearer);
/// Whether a forecast has to reckon with a turned spell: Mirror Scales, used or not, or a ready item.
DLL_LINKAGE bool mayTurn(const CBattleInfoCallback & battle, const battle::Unit & bearer);
/// The nearest living enemy stack of the bearer by hex distance, ties to the
/// lower unit id; war machines are skipped. Null when there is none.
DLL_LINKAGE const battle::Unit * nearestEnemy(const CBattleInfoCallback & battle, const battle::Unit & bearer);
/// Where the Resistance rules turn this cast aimed at the target, or null when
/// the cast lands as aimed. Reads the battle only; spends nothing.
DLL_LINKAGE const battle::Unit * turnedTo(const spells::Mechanics & cast, const battle::Unit & target);
/// Writes the battle-long marker through the server, before the turned cast resolves.
DLL_LINKAGE void spend(ServerCallback & server, const CBattleInfoCallback & battle, const battle::Unit & bearer);
/// "The Mirror Scales of the <bearer> turn <spell> onto the <receiver>."
DLL_LINKAGE MetaString turnedLine(const battle::Unit & bearer, const battle::Unit & receiver, const CSpell & spell);
/// Writes that line to the battle log when the scales turn a cast.
DLL_LINKAGE void announce(ServerCallback & server, const CBattleInfoCallback & battle, const battle::Unit & bearer,
	const battle::Unit & receiver, const CSpell & spell);
}
