/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "NewHorizonsMagicPresentation.h"
#include "NewHorizonsMagic.h"
#include "NewHorizonsDirectDamage.h"
#include "NewHorizonsSpellAvailability.h"
#include "CSpell.h"
#include "../mapObjects/CGHeroInstance.h"

namespace newHorizonsMagic::presentation
{
namespace
{
/// The original texts of these spells promise more damage at higher rank, which the saved
/// formula does not give: rank strengthens the Spell Power part alone. "%DAMAGE%" stands for
/// that formula and "%STRUCTURE%" for the share of it fortifications suffer.
constexpr std::pair<std::string_view, std::string_view> damageSpells[] = {
	{"core:magicArrow", "Deals %DAMAGE% magical damage to one enemy stack."},
	{"core:iceBolt", "Deals %DAMAGE% cold damage to one enemy stack."},
	{"core:lightningBolt", "Deals %DAMAGE% lightning damage to one enemy stack."},
	{"core:fireball", "Deals %DAMAGE% fire damage to every creature on the selected hex and the six hexes around it, including allies."},
	{"core:frostRing", "Deals %DAMAGE% cold damage to every creature on the six hexes around the selected hex, including allies. "
		"The selected hex itself is spared."},
	{"core:inferno", "Deals %DAMAGE% fire damage to every creature within two hexes of the selected hex, including allies."},
	{"core:meteorShower", "Deals %DAMAGE% damage to every creature on the selected hex and the six hexes around it, including allies. "
		"Destroys ordinary obstacles there; fortifications there suffer %STRUCTURE%% of that damage."},
	{"core:armageddon", "Deals %DAMAGE% damage to every creature on the battlefield, including allies. "
		"Destroys all ordinary obstacles; every fortification section suffers %STRUCTURE%% of that damage."},
	{"core:landMine", "Place concealed mines on the hexes you select: two, three from 100 scaled Spell Power, four from 200. "
		"A mine deals %DAMAGE% fire damage to an enemy stack that steps on it, and is then spent."},
	{"core:fireWall", "Place fire on three hexes you select. It burns for three rounds before duration bonuses "
		"and deals %DAMAGE% fire damage to creatures that cross it or stand in it."},
};

bool usesCurrentRules(const CGHeroInstance * hero, const spells::Spell * spell)
{
	return hero && rulesActive(hero->getMagicRules())
		&& hero->getMagicRules()["rulesetVersion"].Integer() == SCHOOL_RANK_POWER_COEFFICIENT_RULESET_VERSION
		&& spellAllowedBySavedRoster(hero->getMagicRules(), spell->getId());
}

bool describeDamage(std::string & result, const JsonNode & rules, const spells::Spell * spell)
{
	const std::string key = spell->getJsonKey();
	for(const auto & [identity, text] : damageSpells)
	{
		if(identity != key)
			continue;
		const auto formula = spellDirectDamage(rules, key);
		if(!formula)
			return false;
		result = std::string(text);
		boost::replace_first(result, "%DAMAGE%", std::to_string(formula->base) + " + "
			+ fixedPointFromScaledValue(formula->powerCoefficient, 1) + " x scaled Spell Power");
		boost::replace_first(result, "%STRUCTURE%", std::to_string(havocFortificationDamagePercent(rules, spell->getId())));
		result += " School rank strengthens only the Spell Power part.";
		return true;
	}
	return false;
}
}

bool describeCoreSpell(std::string & result, const CGHeroInstance * hero, const spells::Spell * spell)
{
	if(!usesCurrentRules(hero, spell))
		return false;
	const auto & rules = hero->getMagicRules();
	if(spell->getId() == SpellID::BLESS)
	{
		result = "Target one friendly stack. It always rolls the maximum value of its normal creature damage range. "
			"School rank neither raises that maximum nor makes the ordinary cast affect more stacks.";
		return true;
	}
	if(spell->getId() == SpellID::TELEPORT && rules["spells"]["core:teleport"]["ignoreInterveningBarriers"].Bool())
	{
		result = "Move one friendly stack to any free hex where it fits. At every rank it passes walls, moats and other "
			"barriers on the way. It does not gain another activation.";
		return true;
	}
	return describeDamage(result, rules, spell);
}
}
