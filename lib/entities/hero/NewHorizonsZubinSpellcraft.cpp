/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "NewHorizonsZubinSpellcraft.h"
#include "NewHorizonsStrongholdSpecialties.h"
#include "../../spells/NewHorizonsMagic.h"
#include "../../spells/NewHorizonsMagicInternal.h"
#include "../../spells/NewHorizonsSpellAvailability.h"
#include "../../spells/CSpell.h"
#include "../../mapObjects/CGHeroInstance.h"
namespace newHorizonsHeroes
{
int zubinFireballPowerPermille(const CGHeroInstance * hero)
{
	const auto * rules = strongholdRules(hero, "core:zubin");
	return rules && rules->fireballPower ? rules->fireballPower->at(static_cast<int>(hero->level)) : 0;
}
SpellcraftCastContext captureZubinSpellcraftContext(const JsonNode & magic,
	const CGHeroInstance * hero, SpellID spell, SpellcraftCastContext result)
{
	const int permille = zubinFireballPowerPermille(hero);
	if(!result.originalHero || permille <= 0 || spell != SpellID::FIREBALL
		|| !newHorizonsMagic::rulesActive(magic)
		|| magic["rulesetVersion"].Integer() != newHorizonsMagic::SCHOOL_RANK_POWER_COEFFICIENT_RULESET_VERSION
		|| !newHorizonsMagic::spellAllowedBySavedRoster(magic, spell))
		return result;
	SpellcraftSpecialtyFactors factors;
	factors.schoolPercent = newHorizonsMagic::spellPowerCoefficientPercent(magic, hero, spell);
	factors.ordinaryEfficiencyPercent = newHorizonsMagic::spellcraftEfficiencyPercent(
		magic, newHorizonsMagic::detail::registeredSpellcraftRank(hero));
	// Permille retains the half-percentage-point contribution on every second level.
	factors.enhancedEfficiencyBasisPoints = factors.ordinaryEfficiencyPercent * (1000 + permille) / 10;
	factors.specialtyBonusBasisPoints = 10 * permille;
	factors.scope = SpellcraftSpecialtyScope::DAMAGE;
	result.factors = factors;
	return result;
}
}
