/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "SpellHitNotes.h"
#include "CSpell.h"
#include "ISpellMechanics.h"
#include "IncomingMagicalDamage.h"
#include "MagicHitForCast.h"
#include "../battle/CBattleInfoCallback.h"
#include "../battle/Unit.h"
#include "../bonuses/Bonus.h"
#include "../bonuses/BonusSelector.h"
#include "../texts/MetaString.h"

namespace spellHitNotes
{
namespace
{
const char * hitNoteElementName(SpellDamageElement element)
{
	switch(element)
	{
		case SpellDamageElement::AIR: return "Air";
		case SpellDamageElement::FIRE: return "Fire";
		case SpellDamageElement::WATER: return "Water";
		case SpellDamageElement::EARTH: return "Earth";
		default: return "";
	}
}

int32_t hitNoteGroundingLevel(const battle::Unit & target)
{
	// Several sources do not add up: the highest grounded level applies.
	int32_t level = 0;
	for(const auto bonuses = target.getBonusesOfType(BonusType::SPELL_GROUNDING); const auto & bonus : *bonuses)
		level = std::max(level, bonus->val);
	return level;
}
}

ZeroDamage zeroDamage(const spells::Mechanics & cast, const battle::Unit & target)
{
	ZeroDamage result;
	const auto * spell = dynamic_cast<const CSpell *>(cast.getSpell());
	const auto * battle = cast.battle();
	if(!spell || !battle || !spell->isDamage())
		return result;
	const auto element = spell->getDamageElement();
	if(!spell->piercesImmunities() && spells::immuneToElementDamage(target, element))
	{
		result.kind = ZeroDamage::Kind::ELEMENT;
		result.element = element;
		return result;
	}
	const auto hit = resistance::magicHitFor(*battle, *spell, cast, target);
	if(hit && hit->grounded)
	{
		result.kind = ZeroDamage::Kind::GROUNDING;
		result.groundingLevel = hitNoteGroundingLevel(target);
	}
	return result;
}

std::string hoverNote(const ZeroDamage & reason)
{
	if(reason.kind == ZeroDamage::Kind::GROUNDING)
		return "no damage: Spell Grounding " + std::to_string(reason.groundingLevel);
	if(reason.kind == ZeroDamage::Kind::ELEMENT)
		return std::string("no damage: immune to ") + hitNoteElementName(reason.element) + " damage";
	return {};
}

MetaString logLine(const ZeroDamage & reason, const battle::Unit & target)
{
	MetaString line;
	if(reason.kind == ZeroDamage::Kind::GROUNDING)
	{
		line.appendRawString("The Spell Grounding of the %s stopped the damage (Spell Grounding %d).");
		target.addNameReplacement(line, target.getCount());
		line.replaceNumber(reason.groundingLevel);
	}
	else if(reason.kind == ZeroDamage::Kind::ELEMENT)
	{
		line.appendRawString("The %s are immune to %s damage and take none.");
		target.addNameReplacement(line, target.getCount());
		line.replaceRawString(hitNoteElementName(reason.element));
	}
	return line;
}
}
