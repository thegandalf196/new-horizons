/*
 * AfflictionSpellEffectPreview.cpp, part of VCMI / New Horizons
 * License: GNU General Public License v2.0 or later; see license.txt.
 */
#include "StdInc.h"
#include "SpellDamageBonuses.h"
#include "AfflictionSpellEffectPreview.h"
#include "NewHorizonsTimedUtility.h"
#include "NewHorizonsMagic.h"
#include "CSpell.h"
#include "../mapObjects/CGHeroInstance.h"
namespace newHorizonsMagic
{
SpellEffectPreview afflictionSpellEffectPreview(const CGHeroInstance & hero, const CSpell & spell,
	const JsonNode & rules, int32_t power, int32_t damageCoefficient, int32_t empower)
{
	const auto specialty = hero.getDamageSpellSpecialtyBonusPercent(spell.getId());
	const auto withFaction = [&](int64_t raw, int64_t listed)
	{
		const auto added = newHorizonsSpellDamage::previewBonuses(rules, hero, spell, raw - listed);
		return added ? newHorizonsSpellDamage::increased(raw, *added) : raw;
	};
	if(spell.getJsonKey() == "new-horizons:hexOfPain")
	{
		const bool painweaver = hero.hasActivePerk("new-horizons:shadowMagic", "new-horizons:shadowMagic.painweaver");
		const auto bonuses = newHorizonsSpellDamage::powerBonuses(rules, damageCoefficient,
			painweaver ? PAINWEAVER_POWER_PERCENT : 0, empower, specialty);
		return {"new-horizons.spellbook.effect.hex", "new-horizons.spellbook.effect.hex.short",
			SpellEffectPreview::Quantity{withFaction(hexOfPainFlatDamage(power, bonuses.coefficientBasisPoints,
				bonuses.empowerPercent, bonuses.specialtyPercent, false), hexOfPainFlatDamage(power, newHorizonsSpellDamage::BASIS_POINTS, 0, 0, false)),
				1, "new-horizons.spellbook.unit.number"},
			SpellEffectPreview::Quantity{hexOfPainDamageSharePercent(), 1, "new-horizons.spellbook.unit.number"},
			"new-horizons.spellbook.hexTrigger"};
	}
	if(spell.getJsonKey() == "new-horizons:plague")
	{
		const auto bonuses = newHorizonsSpellDamage::powerBonuses(rules, damageCoefficient, 0, 0, specialty);
		return {"new-horizons.spellbook.effect.plague", "new-horizons.spellbook.effect.plague.short",
			SpellEffectPreview::Quantity{withFaction(plagueTickDamage(power, bonuses.coefficientBasisPoints, bonuses.specialtyPercent),
				plagueTickDamage(power, newHorizonsSpellDamage::BASIS_POINTS, 0)),
				1, "new-horizons.spellbook.unit.number"}, {}, "new-horizons.spellbook.plagueSnapshot"};
	}
	return {};
}
}
