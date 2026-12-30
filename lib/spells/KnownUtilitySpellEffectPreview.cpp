/*
 * KnownUtilitySpellEffectPreview.cpp, part of VCMI / New Horizons
 * License: GNU General Public License v2.0 or later; see license.txt.
 */
#include "StdInc.h"
#include "../entities/hero/NewHorizonsDungeonSpecialties.h"
#include "KnownUtilitySpellEffectPreview.h"
#include "HeroSpellCastContext.h"
#include "NewHorizonsTimedUtility.h"
#include "NewHorizonsMagic.h"
#include "NewHorizonsSorcery.h"
#include "NewHorizonsSorceryRevision.h"
#include "NewHorizonsShadowMagnitudes.h"
#include "NewHorizonsSpellAvailability.h"
#include "BuffSpellEffectPreview.h"
#include "NatureSummonSpellEffectPreview.h"
#include "RestorationSpellEffectPreview.h"
#include "CSpell.h"
#include "../mapObjects/CGHeroInstance.h"
#include "../battle/NewHorizonsFocusMagic.h"
#include "../battle/NewHorizonsSoulChain.h"
namespace newHorizonsMagic
{
namespace
{
SpellEffectPreview utilityQuantity(const std::string & label, int64_t value, int32_t scale = 1)
{
	return {"new-horizons.spellbook.effect." + label, "new-horizons.spellbook.effect." + label + ".short",
		SpellEffectPreview::Quantity{value, scale, "new-horizons.spellbook.unit.number"}, {},
		"new-horizons.spellbook.targetUnknown"};
}
}
std::optional<SpellEffectPreview> knownUtilitySpellEffectPreview(const CGHeroInstance & hero, const CSpell & spell,
	const CBattleInfoCallback * callback, const JsonNode & rules, int32_t power, int32_t coefficient, int32_t empower, int32_t additionalComponentPercent)
{
	if(const auto summoned = natureSummonSpellEffectPreview(hero, spell, power, coefficient, empower))
		return summoned;
	if(const auto restored = restorationSpellEffectPreview(hero, spell, rules, power, coefficient, empower))
		return restored;
	const auto family = spellVariantBase(rules, spell.getId());
	if(family == SpellID::SLOW || family == SpellID::HASTE || family == SpellID::FORTUNE)
		return buffSpellEffectPreview(hero, spell, rules, power, coefficient, empower);
	if(spell.getJsonKey() == newHorizonsSorcery::FOCUS_MAGIC_SPELL)
	{
		if(!newHorizonsSorceryRevision::usesFocusEnchantment(rules)) return SpellEffectPreview{};
		const int rank = hero.getEffectLevel(&spell);
		auto result = utilityQuantity("focusConverted", newHorizonsFocusMagic::ammoForRank(rank));
		result.secondary = SpellEffectPreview::Quantity{
			newHorizonsSorceryRevision::focusRangedAttack(&hero, spell.getId(), rank), 1, "new-horizons.spellbook.unit.number"};
		result.qualificationKey = "new-horizons.spellbook.focusRecipient";
		return result;
	}
	if(spell.getJsonKey() == "new-horizons:summonLivingArmor")
	{
		const auto pool = newHorizonsSorceryRevision::livingArmorPool(rules, power,
			std::max(1, hero.getEffectPowerDivisor(&spell)), coefficient, empower);
		return pool > 0 ? utilityQuantity("livingArmor", pool) : SpellEffectPreview{};
	}
	if(spell.getJsonKey() == SHADOW_VAMPIRISM_SPELL)
		return utilityQuantity("vampirism", vampirismHealBasisPoints(power, coefficient, empower,
			hero.hasActivePerk(std::string(SHADOW_MAGIC_SKILL), std::string(SHADOW_NIGHT_FEEDER_PERK))), 100);
	if(spell.getJsonKey() == newHorizonsSoulChain::SPELL_ID)
	{
		const int64_t base = newHorizonsSoulChain::echoPercentBasisPoints(
			std::max<int32_t>(0, power), coefficient,
			hero.hasActivePerk(std::string(SHADOW_MAGIC_SKILL), "new-horizons:shadowMagic.soulBinder"));
		const int growth = newHorizonsHeroes::soulBinderEchoPercent(&hero);
		// Retain the ordinary basis-point quantity; only the captured specialty
		// needs the additional precision of a percentage applied to that value.
		auto result = utilityQuantity("soulChain", growth == 0 ? base : base * (100 + growth), growth == 0 ? 100 : 10000);
		result.qualificationKey = "new-horizons.spellbook.soulChainRecipient";
		return result;
	}
	if(spell.getJsonKey() == SHADOW_DOOM_SPELL)
	{
		auto result = utilityQuantity("doom", doomCripplingPenaltyPercent(power, coefficient, empower));
		result.qualificationKey = "new-horizons.spellbook.doomRecipient";
		return result;
	}
	if(const auto count = quicksandPatchCount(rules, &hero, spell.getId(), power,
		std::max(1, hero.getEffectPowerDivisor(&spell)), empower, additionalComponentPercent, coefficient))
		return utilityQuantity("patches", *count);
	if(const auto morale = sorrowMoralePenalty(rules, &hero, spell.getId(), power, empower, additionalComponentPercent, coefficient))
		return utilityQuantity("morale", *morale);
	if(const auto duration = curseDurationRounds(rules, &hero, spell.getId()))
	{
		// The authoritative Curse path adds Extend only; it does not call the
		// general duration adjustment.
		const int32_t extraRounds = heroCastExtraRounds(hero, spell, callback);
		return utilityQuantity("curse", *duration + extraRounds);
	}
	if(const auto pool = reanimateBaseHealingPool(rules, &hero, spell.getId(),
		std::max(hero.getEffectPower(&spell), 0), additionalComponentPercent, coefficient))
	{
		auto result = utilityQuantity("restoration", *pool);
		result.qualificationKey = "new-horizons.spellbook.reanimateRecipient";
		return result;
	}
	if(spell.getJsonKey() == newHorizonsSorcery::PHANTOM_ARMY_SPELL)
	{
		const bool illusionist = hero.hasActivePerk("new-horizons:sorceryMagic", "new-horizons:sorceryMagic.illusionist");
		auto result = utilityQuantity("phantom", newHorizonsSorcery::phantomArmyPool(rules, 10000, power,
			illusionist, coefficient, empower, hero.getNonDamageSpellSpecialtyBonusPercent(spell.getId())), 100);
		result.qualificationKey = "new-horizons.spellbook.phantomRecipient";
		return result;
	}
	return std::nullopt;
}
}
