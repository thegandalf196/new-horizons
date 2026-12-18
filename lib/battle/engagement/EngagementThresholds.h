/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "Engagement.h"

#include <functional>

VCMI_LIB_NAMESPACE_BEGIN

/// Where the attacker's first blow, within its range, kills one more creature of any unit it or
/// what it sends back strikes (Fire Shield, Bulwark, Arcane Reprisal): the blows after it can
/// turn there. Each walk's thresholds are found in its own state, on walks that end with the blow.
namespace battle::engagement::thresholds
{
/// A walk at one end of the rolls, and the range its first blow struck within (none: no first blow).
struct Ended
{
	Roll roll;
	uint32_t landing;
	std::optional<DamageRange> first;
};

/// The range of the attacker's first blow in `walked`; empty when it struck none.
std::optional<DamageRange> firstBlowRange(const Engagement & engagement, const Outcome & walked);

/// Whether any health-fraction rule (No Quarter, Blood Scent, Rage Through Pain, Executioner,
/// Veteran Cohesion) can flip on the first blow and be read by a later blow.
bool hasHealthRule(const CBattleInfoCallback & battle, const Engagement & engagement, const Unit & attacker,
	const Unit & defender);

/// Walks each of `ended` again with its first blow at each of its thresholds and one below,
/// found in that walk's own state, and gives every walk to `widen`. False: more thresholds or
/// walks than a forecast makes (MAX_THRESHOLDS, MAX_THRESHOLD_WALKS), and none is walked.
bool walkAt(const CBattleInfoCallback & battle, const Engagement & engagement, const Unit & attacker, const Unit & defender,
	const std::vector<Ended> & ended, const std::function<void(const Outcome &)> & widen);
}

VCMI_LIB_NAMESPACE_END
