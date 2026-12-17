/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "EngagementCache.h"

VCMI_LIB_NAMESPACE_BEGIN

/// What the melee and the ranged builders both ask before describing an attack.
namespace battle::engagement::checks
{
/// What describing an attack of this kind reads whatever the hex: the causes a hex cannot
/// change, the after-hit spells and whether they can be followed.
cache::PairFacts pairFacts(const CBattleInfoCallback & battle, const Unit & attacker, const Unit & defender, bool ranged);
/// Why the server might strike either kind of attack differently from its plain blows;
/// empty when nothing does.
std::string sharedUnsupported(const CBattleInfoCallback & battle, const BattleAttackInfo & opening,
	const cache::PairFacts & facts);
/// Whether `defender` answers before the first blow of this kind.
bool strikesFirst(const Unit & defender, bool ranged, bool feathered);
}

VCMI_LIB_NAMESPACE_END
