/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "ResistanceTypes.h"

#include <functional>
#include <string_view>

VCMI_LIB_NAMESPACE_BEGIN

class CBattleInfoCallback;
namespace battle { class Unit; }

/// The sources of Magic Resistance that do not arrive as bonuses: what an
/// Order, a perk, a specialty or the position on the battlefield gives a stack
/// at the moment a magical hit lands. Each row has a stable name, the key of
/// the source in CI/magic_resistance_sources.json and in the text identifier
/// `newHorizons.resistance.source.<name>`, and its final value under the
/// Resistance rules. A game without the rules reads none of this.
///
/// Hardened is not here: it protects against creature attacks, Melee and
/// Ranged, and gives nothing against spells.
namespace resistance
{
enum class MagicSource : uint8_t
{
	HOLD_THE_LINE,
	SPELLWARD,
	WARDED_RANKS,
	WATER_VEIL,
	BONEWARD,
	UNBROKEN_RANKS,
	AURA_OF_RESISTANCE,
	STEADFAST_SOUL,
	COUNT
};

struct MagicSourceRow
{
	MagicSource id;
	std::string_view name;
	/// English name, shown until a translation of the text identifier exists.
	std::string_view label;
};

DLL_LINKAGE const MagicSourceRow & row(MagicSource source);

using MagicSourceVisitor = std::function<void(MagicSource, int32_t basisPoints)>;

/// Calls the visitor once for each row that gives the target more than
/// nothing, in table order, with its final value in basis points.
DLL_LINKAGE void visitMagicSources(const CBattleInfoCallback & battle, const battle::Unit & target,
	const MagicSourceVisitor & visitor);

/// Sum of the rows for the target. Builds no list and names nothing.
DLL_LINKAGE int64_t magicSituationalBasisPoints(const CBattleInfoCallback & battle, const battle::Unit & target);

/// The same rows as named sources, for the interface and the log.
DLL_LINKAGE void appendMagicSituationalSources(const CBattleInfoCallback & battle, const battle::Unit & target,
	std::vector<Source> & sources);

/// Player-facing name of a row.
DLL_LINKAGE std::string magicSourceLabel(MagicSource source);
}

VCMI_LIB_NAMESPACE_END
