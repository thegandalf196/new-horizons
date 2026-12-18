/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "Engagement.h"

#include <functional>

VCMI_LIB_NAMESPACE_BEGIN

namespace battle::engagement
{
/// While one lives on this thread, describing and walking attacks keep what they read that
/// does not depend on the destination hex: one AI decision, or one hovered target. Entries
/// are keyed by the units with their state and bonus versions and by the battle's round and
/// activation, so a unit that changed is read again.
class DLL_LINKAGE DescriptionScope
{
public:
	DescriptionScope();
	~DescriptionScope();
	DescriptionScope(const DescriptionScope &) = delete;
	DescriptionScope & operator=(const DescriptionScope &) = delete;
};

namespace cache
{
/// What a pair of units gives for one kind of attack, whatever the hex.
struct PairFacts
{
	/// Why the attack is not described, judged without the hex; empty when nothing is found.
	std::string unsupported;
	bool actsBeforeFirstBlow = false;
	/// The after-hit spells of the attacker's blows, then of the defender's.
	std::array<std::vector<AfterHitSpell>, 2> afterHit;
};

/// What a walk asks of one unit before its first blow.
struct UnitFacts
{
	bool endable = false; ///< holds an effect a blow can end
	bool gaze = false; ///< a Paralyzing Gaze token waits on it
	bool reacts = false; ///< holds an attack-event reaction the walk follows
	std::string unfollowed; ///< names an attack-event reaction it holds that the walk does not follow
};

PairFacts pair(const CBattleInfoCallback & battle, const Unit & attacker, const Unit & defender, bool ranged,
	const std::function<PairFacts()> & read);
UnitFacts unit(const CBattleInfoCallback & battle, const Unit & unit, const std::function<UnitFacts()> & read);
}
}

VCMI_LIB_NAMESPACE_END
