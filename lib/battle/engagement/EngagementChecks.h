/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "Engagement.h"

VCMI_LIB_NAMESPACE_BEGIN

/// What the melee and the ranged builders both ask before describing an attack.
namespace battle::engagement::checks
{
/// Why the server might strike either kind of attack differently from its plain blows;
/// empty when nothing does.
std::string sharedUnsupported(const CBattleInfoCallback & battle, const Unit & attacker, const Unit & defender,
	const BattleAttackInfo & opening);
/// Whether `defender` answers before the first blow of this kind.
bool strikesFirst(const Unit & defender, bool ranged, bool feathered);
}

VCMI_LIB_NAMESPACE_END
