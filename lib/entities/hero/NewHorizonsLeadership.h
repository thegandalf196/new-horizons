/*
 * NewHorizonsLeadership.h, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#pragma once

#include "../../GameConstants.h"
#include "NewHorizonsCommandArmy.h"
#include "LeadershipComposition.h"
#include "../../constants/EntityIdentifiers.h"
#include "../../LeadershipMode.h"
#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <string>

class CArmedInstance;
class CCreatureSet;
class CGHeroInstance;
class JsonNode;

namespace newHorizonsHeroes
{
struct LeadershipSlotCapacity;

/// Transient read-only modifier input for actual and hypothetical skill choices.
/// Authority perk names are the short keys of the captured efficiency policy.
struct DLL_LINKAGE LeadershipModifiers
{
	int authorityRank = 0;
	int necromancyRank = 0;
	bool lordOfTheDead = false;
	std::array<std::string, 3> authorityPerks;
	std::optional<int64_t> flatLeadership;
};

struct DLL_LINKAGE LeadershipHeroReadout
{
	int64_t baseLeadership = 0;
	int64_t effectiveLeadership = 0;
	int authorityBonusPercent = 0;
};

struct DLL_LINKAGE LeadershipStackReadout
{
	/// Leadership has meaning for this stack; never true in No mode.
	bool active = false;
	/// The separate nhnoleadership test override is on.
	bool bypassed = false;
	/// Captured match rule that produced this readout.
	LeadershipMode mode = leadershipModes::DEFAULT;
	int64_t count = 0;
	int64_t baseLeadership = 0;
	int64_t effectiveLeadership = 0;
	int64_t requirement = 0;
	int64_t capacity = 1;
	double efficiency = 1.0;
	double effectiveCount() const { return static_cast<double>(count) * efficiency; }
	/// The square-root attack penalty applies above `capacity` (Soft, no bypass).
	/// Every consumer that re-derives efficiency from capacity must use this,
	/// so No, Hard and the bypass never apply the factor.
	bool penaltyApplies() const
	{
		return active && !bypassed && leadershipModes::appliesEfficiencyPenalty(mode);
	}
};

DLL_LINKAGE bool usesLeadershipEfficiency(const JsonNode & rules);
DLL_LINKAGE bool leadershipBypassed(const CGHeroInstance * hero);
/// Captured match Leadership mode seen by this hero; Soft without a world.
DLL_LINKAGE LeadershipMode matchLeadershipMode(const CGHeroInstance * hero);
DLL_LINKAGE LeadershipModifiers captureLeadershipModifiers(const CGHeroInstance & hero);
DLL_LINKAGE LeadershipHeroReadout leadershipHeroReadout(const CGHeroInstance & hero);
DLL_LINKAGE LeadershipComposition captureLeadershipComposition(const CGHeroInstance & hero,
	const CCreatureSet * armyContext = nullptr);
/// The same composition for a projected army: one entry per occupied stack.
DLL_LINKAGE LeadershipComposition captureLeadershipComposition(const CGHeroInstance & hero,
	std::span<const CreatureID> stacks);
DLL_LINKAGE LeadershipStackReadout leadershipStackReadout(const CGHeroInstance * hero,
	CreatureID creature, int64_t count, const LeadershipComposition * composition = nullptr,
	const CCreatureSet * armyContext = nullptr, const LeadershipModifiers * projection = nullptr);
DLL_LINKAGE int64_t leadershipWithBonusPercent(int64_t base, int bonusPercent);
/// Capacity arithmetic and the read-only result for a saved-capability hero.
/// The primitive never mutates an army or movement budget.  `movementPercent`
/// is retained as an inspectable over-capacity diagnostic for saved views; it
/// is not a shared New Horizons movement multiplier.
struct DLL_LINKAGE LeadershipCapacity
{
	int64_t capacity;
	uint64_t used;
	int movementPercent;

	bool overCapacity() const { return used > static_cast<uint64_t>(capacity); }
};

/// Class base + (level - 1) * class growth, followed by the skill percentage.
/// No primary rating, creature tier or random roll participates. Inputs are
/// bounded to keep every intermediate representable. Used capacity is supplied
/// by authoritative army accounting; this function never changes an army.
/// Above capacity, the result exposes the proportional diagnostic bounded by
/// the declared minimum. It neither refuses acquisition nor removes creatures,
/// and it does not alter the hero's daily movement pool.
DLL_LINKAGE LeadershipCapacity leadershipCapacity(int classBase, int classPerLevel,
	int level, int skillBonusPercent, uint64_t used, int minimumMovementPercent);

/// Legacy arithmetic retained for compatibility with saved-view/unit tests.
/// New Horizons authoritative TurnInfo/pathfinding deliberately does not call
/// this helper: Leadership is per-stack capacity, never a shared movement
/// budget. Changing armies must not award fresh movement points.
DLL_LINKAGE int leadershipMovement(int unscaledMovement, int movementPercent);

/// Hero-owned captured capacity plus trained Leadership and applicable creature
/// policy. Shared admission callers continue to use the hero's public method.
DLL_LINKAGE std::optional<LeadershipSlotCapacity> heroLeadershipSlotCapacity(
	const CGHeroInstance & hero, CreatureID creature);

/// Computes effective Hero Leadership for commanding a specific creature stack,
/// applying Authority rank and applicable Authority perks according to the formula:
/// L_effective = floor(L_hero * (1 + A + P_B + P_A + P_E)).
DLL_LINKAGE int64_t stackEffectiveLeadership(const CGHeroInstance & hero, CreatureID creature,
	const CCreatureSet * armyContext = nullptr);

/// Computes effective Creature Leadership Requirement, applying Necromancy rank
/// and Lord of the Dead discounts for Skeletons/Skeleton Warriors:
/// R_effective = max(1, ceil(R_base * (1 - d))).
DLL_LINKAGE int64_t stackEffectiveRequirement(const CGHeroInstance * hero, CreatureID creature);

/// Computes full-efficiency capacity from numerical ratings:
/// C = max(1, floor(L_effective / R_effective)).
DLL_LINKAGE int64_t computeFullEfficiencyCapacity(int64_t effectiveLeadership, int64_t effectiveRequirement);

/// Computes full-efficiency capacity for a creature stack:
/// C = max(1, floor(L_effective / R_effective)).
DLL_LINKAGE int64_t stackFullEfficiencyCapacity(const CGHeroInstance * hero, CreatureID creature,
	const CCreatureSet * armyContext = nullptr);

/// Square-root Leadership Efficiency for a stack of count creatures against capacity.
/// When count <= capacity, returns 1.0.
/// When count > capacity, returns (capacity + (count - capacity) * sqrt(capacity / count)) / count.
DLL_LINKAGE double squareRootLeadershipEfficiency(int64_t count, int64_t capacity);

/// Computes stack Leadership Efficiency for an army stack in [0.0, 1.0].
/// Hero-less armies and neutral armies return 1.0.
DLL_LINKAGE double stackLeadershipEfficiency(const CGHeroInstance * hero, CreatureID creature,
	int64_t count, const CCreatureSet * armyContext = nullptr);

/// Read-only occupied slot for recruitment forecasting; counts stay wide across
/// repeated purchases. This is transient input, not saved army state.

/// Shared matching/empty/best-headroom resolver. Slots must be valid and unique;
/// row order is immaterial. An absent maximum preserves getSlotFor ordering.
DLL_LINKAGE SlotID recruitmentSlot(std::span<const RecruitmentSlot> slots,
	CreatureID creature, int64_t requestedAmount, std::optional<int64_t> maximum);

/// Select the single recruitment destination for one request without splitting
/// that request across stacks. Uncapped/legacy armies preserve getSlotFor.
DLL_LINKAGE SlotID recruitmentSlot(const CArmedInstance * army, CreatureID creature,
	int64_t requestedAmount = 1);

/// Predict full atomic army admission with moveArmy's matching, empty-slot and
/// duplicate-consolidation order. No splitting, partial transfer or mutation.
/// Shared by client preflight and AI; authoritative validation remains required.
DLL_LINKAGE bool canMergeArmies(const CArmedInstance * source, const CArmedInstance * destination);
/// The same deterministic merge for projected slots, with the real destination hero's saved capacity policy.
DLL_LINKAGE bool canMergeArmies(const CCreatureSet * source, const CCreatureSet * destination,
	const CGHeroInstance * destinationHero);
}
