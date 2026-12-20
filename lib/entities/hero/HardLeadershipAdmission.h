/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "LeadershipComposition.h"
#include "NewHorizonsCommandArmy.h"

#include <cstdint>
#include <optional>
#include <span>
#include <vector>

class CCreatureSet;
class CGHeroInstance;
class MetaString;

/// Hard Leadership troop-cap admission. Every intake route asks this one rule
/// for the final armies of its complete operation; side effects stay with the
/// route that owns the source, payment or reward.
namespace newHorizonsHeroes::hardLeadership
{
using ArmySlots = std::vector<RecruitmentSlot>;

/// Why a projected army is not admitted. Ordered for presentation only.
enum class Reason : uint8_t
{
	ACCEPTED,
	/// The final maximum for this creature is zero: the hero cannot command one.
	CANNOT_COMMAND,
	/// A new or enlarged stack would exceed the final maximum.
	STACK_LIMIT,
	/// The stack is already over its limit and cannot take in more troops.
	OVER_LIMIT,
	/// The operation changes army composition and lowers another stack's maximum below its count.
	COMPOSITION,
	/// No matching or empty army slot can receive the creatures.
	NO_SLOT,
};

struct DLL_LINKAGE StackLimit
{
	SlotID slot;
	CreatureID creature = CreatureID::NONE;
	int64_t count = 0;
	int64_t maximum = 0;

	bool overLimit() const { return count > maximum; }
	int64_t room() const { return count >= maximum ? 0 : maximum - count; }
};

struct DLL_LINKAGE Verdict
{
	Reason reason = Reason::ACCEPTED;
	/// The offending final stack (or the intake row's best destination) when not accepted.
	StackLimit stack;

	bool accepted() const { return reason == Reason::ACCEPTED; }
};

/// True when the match uses Hard Leadership and the hero commands under the
/// efficiency-era rules. Legacy captures keep their own historical admission.
DLL_LINKAGE bool active(const CGHeroInstance & hero);

DLL_LINKAGE ArmySlots slotsOf(const CCreatureSet & army);
DLL_LINKAGE LeadershipComposition composition(const CGHeroInstance & hero, std::span<const RecruitmentSlot> army);

/// floor(effective Leadership / effective Requirement) for the given final
/// composition. Zero means "cannot command"; a creature without a captured
/// Requirement is never unlimited. War machines stay outside stack admission.
DLL_LINKAGE int64_t maximum(const CGHeroInstance & hero, CreatureID creature, const LeadershipComposition & composition);
DLL_LINKAGE int64_t maximum(const CGHeroInstance & hero, CreatureID creature, std::span<const RecruitmentSlot> army);

/// Every occupied stack of the army with its maximum under that army's own composition.
DLL_LINKAGE std::vector<StackLimit> limits(const CGHeroInstance & hero, std::span<const RecruitmentSlot> army);
/// Stacks of the hero's current army above their current maximum (preserved overflow).
DLL_LINKAGE std::vector<StackLimit> overLimitStacks(const CGHeroInstance & hero);

/// Final-army transition rule. Accepted when every final stack is within its
/// final maximum, or is preserved overflow: it pairs with a distinct stack of
/// the same creature that was already over limit before, with neither its count
/// nor its overage increased. Removals, splits into legal slots and moves to
/// legal recipients therefore stay available for an over-limit army.
DLL_LINKAGE Verdict evaluate(const CGHeroInstance & hero, std::span<const RecruitmentSlot> before,
	std::span<const RecruitmentSlot> after);

struct DLL_LINKAGE IntakeRow
{
	CreatureID creature = CreatureID::NONE;
	int64_t count = 0;
};

struct DLL_LINKAGE IntakePlacement
{
	size_t row = 0;
	SlotID slot;
	int64_t count = 0;
};

enum class IntakeMode : uint8_t
{
	/// Each row is placed completely or not at all.
	ATOMIC,
	/// Each row places as many creatures as legal room allows; the rest is a remainder.
	PARTIAL,
};

enum class Distribution : uint8_t
{
	/// One destination per row: a matching stack with room, else an empty slot (recruitment).
	SINGLE_SLOT,
	/// Matching stacks with room first, then as many empty slots as needed.
	SPREAD,
};

struct DLL_LINKAGE IntakePlan
{
	std::vector<IntakePlacement> placements;
	std::vector<int64_t> accepted;
	ArmySlots finalArmy;
	/// ACCEPTED when every row is placed completely; otherwise the first limit met.
	Verdict verdict;

	bool complete() const { return verdict.accepted(); }
	int64_t total() const;
};

/// Plans the placement of incoming rows into an army against the final
/// composition, without mutation. Rows are placed in order. The result always
/// satisfies evaluate(army, finalArmy); an incomplete ATOMIC plan places nothing.
DLL_LINKAGE IntakePlan planIntake(const CGHeroInstance & hero, std::span<const RecruitmentSlot> army,
	std::span<const IntakeRow> rows, IntakeMode mode, Distribution distribution);

/// Legal room for one more stack of this creature in a single destination of
/// the current army: the most a single recruitment or transfer can add now.
DLL_LINKAGE StackLimit singleDestinationRoom(const CGHeroInstance & hero, std::span<const RecruitmentSlot> army,
	CreatureID creature);

/// The most of `count` one recruitment request can add (one destination), as the server will accept it.
DLL_LINKAGE int64_t admissibleRecruitment(const CGHeroInstance & hero, std::span<const RecruitmentSlot> army,
	CreatureID creature, int64_t count);

/// A paid join (Diplomacy) is all or nothing: the reason, ending in "no Gold
/// was spent", when the whole cohort of `count` per stack cannot be admitted.
DLL_LINKAGE std::optional<MetaString> paidJoinRefusal(const CGHeroInstance & hero, const CCreatureSet & cohort,
	int64_t count);

/// Shared localized player text; every surface uses these instead of its own wording.
DLL_LINKAGE MetaString rejectionMessage(const CGHeroInstance & hero, const Verdict & verdict);
/// "Hero took N of the M creatures. The other K stay where they were."
DLL_LINKAGE MetaString partialMessage(const CGHeroInstance & hero, CreatureID creature, int64_t offered, int64_t accepted);
/// The same for a grant without a source: the remainder is not kept anywhere.
DLL_LINKAGE MetaString forfeitMessage(const CGHeroInstance & hero, CreatureID creature, int64_t offered, int64_t accepted);
/// "You can recruit N into this stack. It will have F of M." plus the dwelling remainder when stock is left.
DLL_LINKAGE MetaString roomMessage(const StackLimit & destination, int64_t accepted, int64_t remainingStock);
DLL_LINKAGE MetaString overLimitDetail(const StackLimit & stack);
}
