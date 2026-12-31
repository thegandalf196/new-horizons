/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "../constants/EntityIdentifiers.h"

class CBattleInfoCallback;
class CSpell;
class JsonNode;
namespace battle { class Unit; }

/// The spells a random creature caster (RANDOM_SPELLCASTER, the Genies) draws from.
namespace creatureWishes
{
enum class Kind
{
	BLESSING,
	CURSE
};

/// A single-creature enchantment of this kind that heroes can still obtain under the saved rules.
/// Damage, healing, removal, summoning, relocation and taking control are not enchantments.
DLL_LINKAGE bool inPool(const JsonNode & magicRules, const CSpell & spell, Kind kind, int32_t effectLevel);

/// The pool, reduced to what this caster can cast on this creature with some use. In spell order.
DLL_LINKAGE std::vector<SpellID> available(const CBattleInfoCallback & battle, const battle::Unit & caster,
	const battle::Unit & subject, Kind kind);

/// Whether a creature's named SPELLCASTER ability takes priority on a plain battlefield click.
/// Iona's Wheel of Fortune options (Bestow Luck and Turn of Fate) are explicit action-bar choices
/// so Genies and Master Genies still cast random Wishes by default.
DLL_LINKAGE bool isDefaultClickCreatureSpell(const battle::Unit & caster, SpellID spell);
}
