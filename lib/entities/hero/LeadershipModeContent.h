/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "../../LeadershipMode.h"
#include "../../constants/EntityIdentifiers.h"

#include <utility>
#include <vector>

class IGameInfoCallback;
class JsonNode;

/// Content consequences of the match Leadership mode. Stable Skill IDs stay
/// registered in every mode; these queries only change eligibility and grants.
namespace leadershipModeContent
{
inline constexpr const char * AUTHORITY_ID = "new-horizons:authority";
/// Legal explicit replacement for an authored Authority start or grant in No mode.
inline constexpr const char * NO_MODE_AUTHORITY_REPLACEMENT_ID = "new-horizons:discipline";
/// Lord of the Dead in No mode: Skeleton-family maximum HP instead of a Requirement discount.
inline constexpr int NO_MODE_LORD_OF_THE_DEAD_HEALTH_PERCENT = 25;
/// Develop Dwelling attribute contribution in No mode, in units of the
/// administrative Leadership rating (rating / 10000). 1200 equals the mean
/// level-1 class Leadership rating, so early-game work keeps its current pace.
inline constexpr int NO_MODE_DWELLING_ATTRIBUTE_RATING = 1200;

/// The skill is unavailable as an offer, teacher or random reward in this mode.
DLL_LINKAGE bool hidesSkill(LeadershipMode mode, SecondarySkill skill);
/// Authored starts and explicit grants of a hidden skill resolve to its replacement.
DLL_LINKAGE SecondarySkill grantedSkill(LeadershipMode mode, SecondarySkill skill);
DLL_LINKAGE SecondarySkill grantedSkill(const IGameInfoCallback * world, SecondarySkill skill);
/// Captured perk catalogue text for this mode. No mode drops the Necromancy
/// Requirement-discount clauses and describes Lord of the Dead's Health bonus.
/// Effect parameters are unchanged; only player-facing text is adapted.
DLL_LINKAGE void adaptPerkCatalogue(LeadershipMode mode, JsonNode & perkRules);
/// Authored starts keep their rank under the replacement, merged by maximum with an existing copy.
DLL_LINKAGE void resolveStartingSkills(LeadershipMode mode, std::vector<std::pair<SecondarySkill, ui8>> & skills);
}
