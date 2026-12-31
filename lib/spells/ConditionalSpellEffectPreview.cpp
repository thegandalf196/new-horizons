/*
 * ConditionalSpellEffectPreview.cpp, part of VCMI / New Horizons
 * License: GNU General Public License v2.0 or later; see license.txt.
 */
#include "StdInc.h"
#include "SpellDamageBonuses.h"
#include "ConditionalSpellEffectPreview.h"
#include "DirectSpellEffectPreview.h"
#include "PlacementSpellEffectPreview.h"
#include "NewHorizonsTimedBuffMagnitude.h"
#include "NewHorizonsLightDamage.h"
#include "NewHorizonsMagic.h"
#include "NewHorizonsImplosion.h"
#include "NewHorizonsNaturesWrath.h"
#include "NewHorizonsPandemonium.h"
#include "../battle/NewHorizonsShadowGift.h"
#include "CSpell.h"
#include "../mapObjects/CGHeroInstance.h"
namespace newHorizonsMagic
{
namespace
{
SpellEffectPreview value(const std::string & label, int64_t first, int32_t scale,
	const std::string & qualifier, std::optional<int64_t> second = std::nullopt)
{
	SpellEffectPreview result{"new-horizons.spellbook.effect." + label,
		"new-horizons.spellbook.effect." + label + ".short",
		SpellEffectPreview::Quantity{first, scale, "new-horizons.spellbook.unit.number"}, {},
		qualifier};
	if(second)
		result.secondary = SpellEffectPreview::Quantity{*second, scale, "new-horizons.spellbook.unit.number"};
	return result;
}
}
std::optional<SpellEffectPreview> conditionalSpellEffectPreview(const CGHeroInstance & hero, const CSpell & spell,
	const JsonNode & rules, int32_t power, int32_t directCoefficient, int32_t numericalCoefficient, int32_t empower,
	const PreviewDamageCoefficients & other, const CBattleInfoCallback * callback)
{
	if(!rulesActive(rules) || rules["rulesetVersion"].Integer() != SCHOOL_RANK_POWER_COEFFICIENT_RULESET_VERSION)
		return std::nullopt;
	if(const auto placed = placementSpellEffectPreview(hero, spell, callback, rules, power,
		directCoefficient, numericalCoefficient, empower))
		return *placed;
	if(spell.getJsonKey() == newHorizonsShadowGift::SPELL_ID)
		return value("shadowGift", newHorizonsShadowGift::getDamageBonusBasisPoints(10, power,
			numericalCoefficient, empower), 100, "new-horizons.spellbook.shadowGiftChoice",
			newHorizonsShadowGift::getDamageBonusBasisPoints(30, power, numericalCoefficient, empower));
	const bool add = newHorizonsSpellDamage::bonusesAdd(rules);
	const auto landed = [&](int64_t raw, int64_t listed, int32_t extraPercent = 0, int32_t finalPercent = 100)
	{
		auto added = newHorizonsSpellDamage::previewBonuses(rules, hero, spell, raw - listed);
		if(added)
			added->basisPoints += 100 * extraPercent;
		return newHorizonsSpellDamage::previewDamage(hero, spell, raw, added, finalPercent);
	};
	if(const auto profile = newHorizonsImplosion::rulesFor(rules, spell.getId()))
	{
		const auto bonuses = newHorizonsSpellDamage::powerBonuses(rules, directCoefficient, 0, empower, 0);
		return value("implosion", landed(
			newHorizonsImplosion::damage(*profile, 10000, power, bonuses.coefficientBasisPoints, bonuses.empowerPercent),
			newHorizonsImplosion::damage(*profile, 10000, power, newHorizonsSpellDamage::BASIS_POINTS, 0)),
			100, "new-horizons.spellbook.healthRate");
	}
	if(spell.getJsonKey() == newHorizonsNaturesWrath::SPELL_KEY)
	{
		const bool worldroot = newHorizonsNaturesWrath::hasWorldroot(&hero);
		const auto healing = newHorizonsNaturesWrath::hopPower(power, other.healingByDamageSpell, empower, worldroot, 0);
		const auto damage = add ? newHorizonsNaturesWrath::hopPowerWithCoefficient(power, directCoefficient
			+ 100 * (empower + (worldroot ? newHorizonsNaturesWrath::WORLDROOT_POWER_PERCENT : 0)), 0) : healing;
		return value("naturesWrath", landed(damage,
			newHorizonsNaturesWrath::hopPowerWithCoefficient(power, newHorizonsSpellDamage::BASIS_POINTS, 0)),
			1, "new-horizons.spellbook.naturesWrathRoute", hero.getSpellBonus(&spell, healing, nullptr));
	}
	if(spell.getJsonKey() == newHorizonsPandemonium::SPELL_KEY)
	{
		const bool master = newHorizonsPandemonium::hasMaster(&hero);
		const auto bonuses = newHorizonsSpellDamage::powerBonuses(rules, other.statusDamage, 0, empower, 0);
		return value("pandemonium", landed(
			newHorizonsPandemonium::rawPower(power, bonuses.coefficientBasisPoints, bonuses.empowerPercent, master && !add, 1),
			newHorizonsPandemonium::rawPower(power, newHorizonsSpellDamage::BASIS_POINTS, 0, false, 1),
			master ? newHorizonsPandemonium::MASTER_DAMAGE_PERCENT : 0),
			1, "new-horizons.spellbook.pandemoniumCount");
	}
	if(spell.getJsonKey() != SHADOW_SOUL_REAPER_SPELL && spell.getJsonKey() != "new-horizons:handOfFate"
		&& spell.getJsonKey() != "new-horizons:holyWrath" && spell.getJsonKey() != "new-horizons:vengefulVines")
		return std::nullopt;
	int64_t counted = 0;
	const auto raw = directSpellRawPotential(hero, spell, rules, power, directCoefficient, empower, &counted);
	if(!raw)
		return SpellEffectPreview{};
	const auto ordinary = landed(*raw, *raw - counted);
	if(spell.getJsonKey() == "new-horizons:vengefulVines")
	{
		auto result = value("damage", ordinary, 1, "new-horizons.spellbook.vinesShape");
		if(const auto movement = configuredAdditiveTimedValue(spell, hero.getEffectLevel(&spell), BonusType::STACKS_MOVEMENT_RANGE))
		{
			result.labelKey = "new-horizons.spellbook.effect.vines";
			result.compactLabelKey = "new-horizons.spellbook.effect.vines.short";
			result.secondary = SpellEffectPreview::Quantity{static_cast<int64_t>(*movement), 1, "new-horizons.spellbook.unit.number"};
		}
		return result;
	}
	if(spell.getJsonKey() == "new-horizons:holyWrath")
		return value("holyWrath", ordinary, 1, "new-horizons.spellbook.holyWrathRecipient",
			landed(*raw, *raw - counted, 0, holyWrathRecipientMultiplier(rules, spell.getId(), true)));
	if(spell.getJsonKey() == "new-horizons:handOfFate")
		return value("handOfFate", ordinary, 1, "new-horizons.spellbook.handOfFateSpill");
	const auto missing = soulReaperMissingHealthDamage(rules, spell.getId(), 10000, 0);
	auto result = value("soulReaper", ordinary, 1, "new-horizons.spellbook.soulReaperHealth");
	if(missing)
		result.secondary = SpellEffectPreview::Quantity{landed(*missing, *missing), 100,
			"new-horizons.spellbook.unit.number"};
	return result;
}
}
