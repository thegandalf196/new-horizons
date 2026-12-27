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
/// Whether `actor`, just struck by a pre-emptive strike, still makes the blow it was about to:
/// an answer needs a retaliation left, a blow of its own a stack that can act.
DLL_LINKAGE bool stillStrikes(const Unit & actor, bool answering);
/// The pre-emptive strikes makeAttack makes before `provoking`, a melee blow of `actor` on
/// `victim`, in its order: Battlecraft's against any blow but a pre-emptive strike, Brace's
/// against the actor's own blow. Protect's redirect is the caller's to apply.
std::vector<Blow> preempts(const CBattleInfoCallback & battle, const Unit & actor, const Unit & victim, const Blow & provoking);
}

VCMI_LIB_NAMESPACE_END
