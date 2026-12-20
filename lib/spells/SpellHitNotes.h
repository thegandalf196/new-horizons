/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "../../Global.h"

class MetaString;
enum class SpellDamageElement : int8_t;
namespace battle { class Unit; }
namespace spells { class Mechanics; }

/// Why a damage spell deals nothing to a stack, in the words the hover and the
/// battle log share: the stack's Spell Grounding stops a hero spell of its
/// level, or the stack is immune to the damage of the spell's element.
namespace spellHitNotes
{
struct ZeroDamage
{
	enum class Kind : uint8_t { NONE, GROUNDING, ELEMENT };
	Kind kind = Kind::NONE;
	/// The stack's Spell Grounding level, for GROUNDING.
	int32_t groundingLevel = 0;
	/// The spell's damage element, for ELEMENT.
	SpellDamageElement element{};

	bool any() const { return kind != Kind::NONE; }
};

/// The reason this cast deals no damage to the target, or NONE. Reads the
/// battle only; a spell that deals no damage has no reason.
DLL_LINKAGE ZeroDamage zeroDamage(const spells::Mechanics & cast, const battle::Unit & target);

/// "no damage: Spell Grounding 2" or "no damage: immune to Fire damage".
DLL_LINKAGE std::string hoverNote(const ZeroDamage & reason);

/// The battle log line naming the stack and what stopped the damage.
DLL_LINKAGE MetaString logLine(const ZeroDamage & reason, const battle::Unit & target);
}
