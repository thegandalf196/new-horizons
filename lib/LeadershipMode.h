/*
 * LeadershipMode.h, part of VCMI / New Horizons
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#pragma once

#include <cstdint>
#include <string>

/// Match-wide Leadership rule, chosen before a fresh world starts and captured
/// by the authoritative host. Wire values are stable save data.
/// Players see the modes as Unlimited (NO), Restrained (SOFT) and Capped (HARD); the
/// enum names, keys ("no", "soft", "hard") and wire values are stable and unchanged.
enum class LeadershipMode : int8_t
{
	NO = 0,   ///< Leadership has no gameplay effect; every stack fights at full strength.
	SOFT = 1, ///< Oversized stacks keep their troops; extra creatures attack at square-root efficiency.
	HARD = 2  ///< Leadership caps the creatures a hero may admit to each stack; only that many of a stack go into battle, at full strength.
};

namespace leadershipModes
{
/// Default for fresh worlds (owner decision 2026-12-21; it was Soft). Every loadable save
/// stores its own mode, so changing this never changes a running match.
constexpr LeadershipMode DEFAULT = LeadershipMode::HARD;

constexpr int32_t toWire(LeadershipMode mode) { return static_cast<int32_t>(mode); }
/// Throws std::runtime_error for values outside the three supported modes.
DLL_LINKAGE LeadershipMode fromWire(int32_t value);

/// Stable lower-case key ("no", "soft", "hard") used by text IDs and logs.
DLL_LINKAGE const char * key(LeadershipMode mode);
/// Localized name text ID, for example "vcmi.optionsTab.leadershipMode.soft".
DLL_LINKAGE std::string nameTextId(LeadershipMode mode);
/// Localized one-line rule description text ID.
DLL_LINKAGE std::string descriptionTextId(LeadershipMode mode);

/// Named outcomes. Callers ask what the rule does, never compare modes themselves,
/// so Soft threshold arithmetic cannot be read as a Hard cap by accident.

/// Square-root damage efficiency above the full-efficiency threshold (Soft only).
constexpr bool appliesEfficiencyPenalty(LeadershipMode mode) { return mode == LeadershipMode::SOFT; }
/// Leadership ratings, Requirements and capacities have gameplay meaning and are shown.
constexpr bool hasLeadership(LeadershipMode mode) { return mode != LeadershipMode::NO; }
/// Authority may be offered, taught or granted.
constexpr bool offersAuthority(LeadershipMode mode) { return mode != LeadershipMode::NO; }
/// Hero Leadership limits the creatures admitted to each stack (phase 2 enforces it).
constexpr bool capsStackAdmission(LeadershipMode mode) { return mode == LeadershipMode::HARD; }
/// Necromancy and Lord of the Dead discount the Skeleton-family Requirement.
constexpr bool discountsSkeletonRequirement(LeadershipMode mode) { return mode != LeadershipMode::NO; }
/// Governor Develop Dwelling work includes the administrator's Leadership rating.
constexpr bool developsWithAdministrativeLeadership(LeadershipMode mode) { return mode != LeadershipMode::NO; }
}
