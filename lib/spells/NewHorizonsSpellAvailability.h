/*
 * NewHorizonsSpellAvailability.h, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#pragma once

#include "../json/JsonNode.h"
#include "../constants/EntityIdentifiers.h"

class IGameInfoCallback;
class CBattleInfoCallback;
class CGHeroInstance;
class CSpell;
namespace spells { class Mechanics; class Spell; }

namespace newHorizonsMagic
{
/// Given saved rules and an installed spell's scoped identity/kind, decide
/// whether that world includes the spell. In v2 rows, optional `active:false`
/// disables an entry; old rows without the marker remain enabled. This is not
/// a replacement for map bans, targeting, mana or authoritative validation.
DLL_LINKAGE bool spellBelongsToRules(const JsonNode & rules, const std::string & scopedIdentity, bool commonHeroSpell);
/// Saved ordinary-acquisition policy for a common hero spell. Missing
/// ordinaryAcquisition markers preserve old snapshots as eligible; the saved
/// roster's active marker still controls whether the spell exists in that world.
/// Saved paid Adventure unlocks are excluded from ordinary acquisition.
DLL_LINKAGE bool spellAvailableForOrdinaryAcquisition(const JsonNode & rules,
	const std::string & scopedIdentity, bool commonHeroSpell);
/// Copied admission only: no map bans, possession, mana or targeting decisions.
/// Invalid/out-of-range/null definitions fail before dereference. Callers supply
/// validated snapshots; registry content is used only for identity and spell kind.
DLL_LINKAGE bool spellAllowedBySavedRoster(const JsonNode & rules, SpellID spell);
/// Hero access additionally applies the optional saved-v3 per-row heroAccess
/// marker. Missing markers preserve older snapshots; non-hero abilities retain
/// their world-roster behavior.
DLL_LINKAGE bool spellAllowedByHeroRoster(const JsonNode & rules, SpellID spell);
/// The one answer to "is this spell part of the current rules": a spell of the books that heroes can
/// use under the saved roster. Rules that retire a spell (Haste, Weakness) make this false. Every pool
/// that picks spells by itself asks this. Creature and special abilities are not spells of the books.
DLL_LINKAGE bool spellIsCurrent(const JsonNode & rules, SpellID spell);
/// Spell-ID form rejects non-common abilities. It does not replace
/// spellAllowedBySavedRoster for casting or other world membership.
DLL_LINKAGE bool spellAvailableForOrdinaryAcquisition(const JsonNode & rules, SpellID spell);
DLL_LINKAGE bool spellAllowedByWorldRoster(const IGameInfoCallback & world, SpellID spell);
/// No actual battle returns false. An actual absent battle roster uses legacy
/// admission, never the world or installed rules.
DLL_LINKAGE bool spellAllowedByBattleRoster(const CBattleInfoCallback & battle, SpellID spell);
/// Returns the saved v3 family base for an active, well-formed variant row.
/// Older snapshots, inactive entries and entries without saved variant metadata
/// retain their own identity; installed spell data never supplies a fallback.
DLL_LINKAGE SpellID spellVariantBase(const JsonNode & rules, SpellID spell);
/// Resolve the cast's saved effect family; absent battle state retains the cast
/// spell itself. Shared by native script bindings and read-only recipient plans.
DLL_LINKAGE const spells::Spell * effectSpellForCast(const spells::Mechanics & mechanics);
/// Saved, validated variant magnitude; ordinary/old-profile spells return100.
DLL_LINKAGE int spellVariantPowerPercent(const JsonNode & rules, SpellID spell);
/// True only when the saved profile enables the distinct perk-granted Mass Slow.
/// Profiles without that row retain the historical Temporal Field toggle.
DLL_LINKAGE bool hasDistinctMassSlow(const JsonNode & rules);
/// A variant is granted only by its saved active perk mapping and a physical
/// Spellbook, with the corresponding base spell active in the saved roster.
DLL_LINKAGE bool variantGrantAvailable(const JsonNode & rules,
	const CGHeroInstance * hero, SpellID spell);
}
