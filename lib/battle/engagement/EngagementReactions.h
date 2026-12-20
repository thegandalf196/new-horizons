/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "Engagement.h"

VCMI_LIB_NAMESPACE_BEGIN

class CBattleInfoCallback;

namespace battle
{
class Unit;
}

/// What a struck stack answers with from inside the blow, judged on the two units as they
/// are: the server asks before it strikes, the walk before each blow it plays.
namespace battle::engagement::reactions
{
/// Battlecraft's Pre-emptive Strike of `defender` against a melee blow of `attacker`: its
/// damage percent, 0 when it does not strike.
DLL_LINKAGE int battlecraftPreemptive(const CBattleInfoCallback & battle, const Unit & attacker, const Unit & defender);
/// Bulwark's pre-emptive strike of a Defending `defender` against `attacker`'s own melee blow:
/// its damage percent, 0 when it does not strike.
DLL_LINKAGE int bulwarkPreemptive(const CBattleInfoCallback & battle, const Unit & attacker, const Unit & defender);
/// The part of the health a Defending `defender` loses to `attacker`'s blow that Bulwark sends
/// back, in basis points.
DLL_LINKAGE int bulwarkReflection(const CBattleInfoCallback & battle, const Unit & attacker, const Unit & defender,
	bool ranged);
/// The pre-emptive strikes makeAttack makes before `provoking`, a melee blow of `actor` on
/// `victim`, in its order: Battlecraft's against any blow but a pre-emptive strike, Brace's and
/// Bulwark's against the actor's own blow. Protect's redirect is the caller's to apply.
std::vector<Blow> preempts(const CBattleInfoCallback & battle, const Unit & actor, const Unit & victim, const Blow & provoking);
}

VCMI_LIB_NAMESPACE_END
