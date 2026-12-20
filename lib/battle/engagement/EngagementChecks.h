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
/// Whether `defender` answers before the first blow of this kind.
bool strikesFirst(const Unit & defender, bool ranged, bool feathered);
/// The attack-event reactions of the units the described attack may strike: the first that
/// the walk does not follow, by name, or empty. Also marks the engagement `coupled` when a
/// side's blows may come back to it or heal it.
std::string reactions(const CBattleInfoCallback & battle, Engagement & engagement);
/// What the hero's Orders do between the blows that the walk does not follow, by name, or
/// empty: Divine Fury's Holy Wrath after a blow, and a Charge the first blow spends.
std::string orders(const CBattleInfoCallback & battle, const Engagement & engagement);
}

VCMI_LIB_NAMESPACE_END
