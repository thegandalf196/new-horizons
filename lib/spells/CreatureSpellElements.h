/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

class IBonusBearer;
enum class SpellDamageElement : int8_t;

namespace spells
{
/// Whether the creature casts, as an action or with its attack, a damage spell of this element.
DLL_LINKAGE bool castsDamageOfElement(const IBonusBearer & creature, SpellDamageElement element);
}
