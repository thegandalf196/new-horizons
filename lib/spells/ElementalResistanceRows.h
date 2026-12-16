/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "../constants/EntityIdentifiers.h"
#include "../constants/Enumerations.h"

#include <array>

VCMI_LIB_NAMESPACE_BEGIN

class IBonusBearer;
struct Bonus;

/// What the creature window's Elemental Resistances panel shows, one row per
/// element in the order Water, Fire, Air, Earth.
namespace elementalResistance
{
enum class Standing : int8_t
{
	NONE,
	PROTECTION,
	WEAKNESS,
	IMMUNE
};

struct Row
{
	SpellDamageElement element = SpellDamageElement::NONE;
	Standing standing = Standing::NONE;
	/// The protection (limited to the Magic Resistance cap) or the weakness,
	/// as a positive percent; 0 for none and for immunity.
	int32_t percent = 0;
	/// The spells of a weakness that is held against single spells rather
	/// than the element; empty for an element weakness.
	std::vector<SpellID> weakSpells;
};

inline constexpr std::array<SpellDamageElement, 4> PANEL_ORDER{
	SpellDamageElement::WATER, SpellDamageElement::FIRE, SpellDamageElement::AIR, SpellDamageElement::EARTH};

/// Immunity is an element total of -100% or less; protection a total between
/// -100% and 0. A weakness is a positive total, or a damage weakness against
/// more than half of the spells that deal damage of the element (a weakness to
/// one spell of many is not a weakness to the element).
DLL_LINKAGE std::array<Row, 4> rowsFor(const IBonusBearer & bearer);

/// An immunity a spell can pierce: by spell level, Spell Grounding, or an element.
DLL_LINKAGE bool pierceableImmunity(const Bonus & bonus);

/// The one sentence every pierceable immunity explains itself with, naming
/// the Magic Resistance cap a pierced immunity still gives.
DLL_LINKAGE std::string piercedImmunityNote();
}

VCMI_LIB_NAMESPACE_END
