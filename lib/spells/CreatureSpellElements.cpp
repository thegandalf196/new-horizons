/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "CreatureSpellElements.h"

#include "CSpellHandler.h"
#include "../bonuses/BonusList.h"
#include "../bonuses/BonusSelector.h"
#include "../bonuses/IBonusBearer.h"

namespace spells
{
bool castsDamageOfElement(const IBonusBearer & creature, SpellDamageElement element)
{
	if(element == SpellDamageElement::NONE)
		return false;
	static const CSelector casts = Selector::type()(BonusType::SPELLCASTER)
		.Or(Selector::type()(BonusType::SPELL_AFTER_ATTACK));
	for(const auto abilities = creature.getBonuses(casts); const auto & ability : *abilities)
		if(const auto * spell = ability->subtype.as<SpellID>().toSpell(); spell && spell->isDamage() && spell->getDamageElement() == element)
			return true;
	return false;
}
}
