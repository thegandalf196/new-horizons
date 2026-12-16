/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "ResistanceMagicPenetration.h"

#include "../Unit.h"
#include "../../bonuses/BonusList.h"
#include "../../mapObjects/CGHeroInstance.h"
#include "../../spells/CSpell.h"
#include "../../spells/NewHorizonsMagic.h"
#include "../../spells/NewHorizonsWisdom.h"

VCMI_LIB_NAMESPACE_BEGIN

namespace resistance
{
int64_t heroCastPenetrationBasisPoints(const CGHeroInstance * hero, const JsonNode & magicRules, SpellID spell)
{
	if(!hero || !newHorizonsMagic::rulesActive(magicRules))
		return 0;
	int64_t result = 0;
	if(hero->hasActivePerk(std::string(newHorizonsMagic::SPELLCRAFT_SKILL), "new-horizons:spellcraft.spellPenetration"))
		result += SPELL_PENETRATION_BASIS_POINTS;
	if(newHorizonsWisdom::archmagePenetrationPercent(hero, magicRules, spell) > 0)
		result += ARCHMAGE_PENETRATION_BASIS_POINTS;
	if(spell.hasValue() && newHorizonsMagic::hasAnnihilatorPerk(hero, spell.toSpell()))
		result += ANNIHILATOR_PENETRATION_BASIS_POINTS;
	return result;
}

int64_t storedPenetrationBasisPoints(const battle::Unit & target)
{
	int64_t result = std::clamp<int64_t>(target.magicalProtectionShredBasisPoints(), 0, CAPACITOR_PENETRATION_CEILING_BASIS_POINTS);
	if(target.mayHaveBonusType(BonusType::TARGET_MAGICAL_DAMAGE_REDUCTION_PENETRATION))
	{
		// The older mark removed a share of the protection; its number is read as points.
		const auto marks = target.getBonusesOfType(BonusType::TARGET_MAGICAL_DAMAGE_REDUCTION_PENETRATION);
		for(const auto & mark : *marks)
			result += std::clamp(mark->val, 0, 100) * int64_t{100};
	}
	return result;
}
}

VCMI_LIB_NAMESPACE_END
