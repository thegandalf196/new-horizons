/*
 * DirectSpellEffectPreview.cpp, part of VCMI / New Horizons
 * License: GNU General Public License v2.0 or later; see license.txt.
 */
#include "StdInc.h"
#include "SpellDamageBonuses.h"
#include "../entities/hero/NewHorizonsNecropolisCombatSpecialties.h"
#include "DirectSpellEffectPreview.h"
#include "CSpell.h"
#include "NewHorizonsMagic.h"
#include "NewHorizonsShadowMagnitudes.h"
#include "NewHorizonsImplosion.h"
#include "ConditionalSpellEffectPreview.h"
#include "ISpellMechanics.h"
#include "../mapObjects/CGHeroInstance.h"
namespace newHorizonsMagic
{
namespace
{
// These families need dedicated target/count dispatch; a generic raw pool is
// insufficient even when a saved directDamage record happens to exist.
bool needsFamilyResolver(const CSpell & spell, const JsonNode & rules)
{
	if(newHorizonsImplosion::rulesFor(rules, spell.getId()) || earthquakeRulesEnabled(rules, spell.getId()))
		return true;
	static const std::set<std::string> families{
		"new-horizons:stormOfDaggers", "new-horizons:soulReaper", "new-horizons:handOfFate",
		"new-horizons:holyWrath", "new-horizons:vengefulVines", "new-horizons:naturesWrath"};
	return families.contains(spell.getJsonKey());
}
}
std::optional<int64_t> directSpellRawPotential(const CGHeroInstance & hero, const CSpell & spell,
	const JsonNode & rules, int32_t power, int32_t directCoefficient, int32_t empower, int64_t * counted)
{
	const int divisor = std::max(1, hero.getEffectPowerDivisor(&spell));
	const auto bonuses = newHorizonsSpellDamage::powerBonuses(rules, directCoefficient,
		spellPowerDamagePerkBonusPercent(rules, &hero, &spell), empower, hero.getDamageSpellSpecialtyBonusPercent(spell.getId()));
	int64_t raw;
	int64_t listed;
	if(const auto overrideValue = hero.getEffectValue(&spell); overrideValue != 0)
		raw = listed = overrideValue;
	else if(const auto formula = spellDirectDamage(rules, spell.getJsonKey()))
	{
		raw = formula->evaluateBasisPoints(power, divisor, bonuses.coefficientBasisPoints, bonuses.empowerPercent, bonuses.specialtyPercent);
		listed = formula->evaluateBasisPoints(power, divisor);
	}
	else
	{
		if(!spell.getJsonKey().starts_with("core:"))
			return std::nullopt; // No generic base-to-effect assumption for custom families.
		const int64_t fixed = spell.getLevelPower(std::clamp(hero.getEffectLevel(&spell), 0, 3));
		const int64_t numerator = static_cast<int64_t>(spell.getBasePower()) * power;
		raw = fixed + spells::scaleSpellPowerComponentWithCoefficientBasisPoints(numerator, divisor,
			bonuses.coefficientBasisPoints, bonuses.empowerPercent, bonuses.specialtyPercent);
		listed = fixed + numerator / divisor;
	}
	if(counted)
		*counted = std::max<int64_t>(0, raw - listed);
	return std::max<int64_t>(0, raw);
}
SpellEffectPreview directSpellEffectPreview(const CGHeroInstance & hero, const CSpell & spell,
	const JsonNode & rules, int32_t power, int32_t directCoefficient,
	int32_t empower, int32_t numericalCoefficient, const PreviewDamageCoefficients & other, const CBattleInfoCallback * callback)
{
	if(const auto conditional = conditionalSpellEffectPreview(hero, spell, rules, power,
		directCoefficient, numericalCoefficient, empower, other, callback))
		return *conditional;
	if(!spell.isDamage() || needsFamilyResolver(spell, rules))
		return {};
	int64_t counted = 0;
	const auto raw = directSpellRawPotential(hero, spell, rules, power, directCoefficient, empower, &counted);
	if(!raw)
		return {};
	auto added = newHorizonsSpellDamage::previewBonuses(rules, hero, spell, counted);
	if(added && spell.getJsonKey() == SHADOW_LIFE_DRAIN_SPELL)
		added->basisPoints += 100 * newHorizonsHeroes::earthboundDrainPercent(&hero);

	SpellEffectPreview result{"new-horizons.spellbook.effect.damage", "new-horizons.spellbook.effect.damage.short",
		SpellEffectPreview::Quantity{newHorizonsSpellDamage::previewDamage(hero, spell, *raw, added),
			1, "new-horizons.spellbook.unit.number"}, {}, {}};
	result.qualificationKey = "new-horizons.spellbook.beforeDefenses";
	if(spell.getJsonKey() == SHADOW_LIFE_DRAIN_SPELL)
	{
		result.labelKey = "new-horizons.spellbook.effect.lifeDrain";
		result.compactLabelKey = "new-horizons.spellbook.effect.lifeDrain.short";
		result.secondary = SpellEffectPreview::Quantity{lifeDrainHealingPercent(&hero),
			1, "new-horizons.spellbook.unit.number"};
		result.qualificationKey = "new-horizons.spellbook.lifeDrainHealing";
	}
	return result;
}
}
