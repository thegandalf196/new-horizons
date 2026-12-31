/*
 * NewHorizonsMagicReadouts.cpp, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#include "StdInc.h"
#include "SpellDamageBonuses.h"
#include "../entities/hero/NewHorizonsSchoolSpellcraft.h"
#include "NewHorizonsMagicPresentation.h"
#include "NewHorizonsMagicInternal.h"
#include "NewHorizonsMagic.h"
#include "NewHorizonsBlessDuration.h"
#include "HeroSpellCastContext.h"
#include "NewHorizonsCureHealing.h"
#include "NewHorizonsTheChosen.h"
#include "../entities/hero/NewHorizonsChosenSpecialties.h"
#include "../entities/hero/CHero.h"
#include "../entities/hero/NewHorizonsAdditionalSpecialties.h"
#include "NewHorizonsSpellAvailability.h"
#include "NewHorizonsSorcery.h"
#include "../battle/NewHorizonsFocusMagic.h"
#include "NewHorizonsSorceryRevision.h"
#include "CSpell.h"
#include "ISpellMechanics.h"
#include "../bonuses/BonusEnum.h"
#include "../entities/hero/HeroAttributeScale.h"
#include "../mapObjects/CGHeroInstance.h"

#include <array>

namespace newHorizonsMagic::presentation
{
using detail::registeredSpellcraftRank;
using detail::NATURE_MIRE_SHAPER;

namespace
{
void describeResurrection(std::string & result, const CGHeroInstance * hero, const spells::Spell * spell)
{
	if(hero && resurrectionRestorationEnabled(hero->getMagicRules(), spell->getId()))
	{
		const auto & rules = hero->getMagicRules();
		result = "Heal one friendly stack and permanently restore its fallen creatures, up to its battle-start capacity. "
			"The wounded surviving creature is healed first. Summoned, cloned, and Phantom stacks are ineligible.\n\n"
			"Base restoration pool: " + std::to_string(RESURRECTION_BASE_POOL_HP)
			+ " + " + std::to_string(RESURRECTION_SPELL_POWER_HP_PER_POINT * heroAttributes::RATING_PER_POINT)
			+ " HP per Spell Power. School and Spellcraft strengthen only the Spell Power part ("
			+ percentFromBasisPoints(spellPowerCoefficientBasisPoints(rules, hero, spell->getId()))
			+ " of normal strength). Empower may further strengthen that part; "
			"other spell bonuses may modify the resulting pool.";
		if(hero->hasActivePerk("new-horizons:lightMagic", "new-horizons:lightMagic.miracleWorker"))
			result += " Miracle Worker adds 25% to the HP available for restoring casualties, rounded down after reserving the healing for the wounded survivor. Wound healing is unchanged.";
	}
}

void describeQuicksand(std::string & result, const CGHeroInstance * hero, const spells::Spell * spell)
{
	if(hero && spell->getId() == SpellID(SpellID::QUICKSAND)
		&& rulesActive(hero->getMagicRules())
		&& hero->getMagicRules()["rulesetVersion"].Integer() == SCHOOL_RANK_POWER_COEFFICIENT_RULESET_VERSION)
	{
		const auto & rules = hero->getMagicRules();
		const int empowerBonusPercent = empowerSpellBonusPercent(rules, hero, spell->getId());
		const auto patchCount = quicksandPatchCount(rules, hero, spell->getId(),
			std::max<int32_t>(0, hero->getEffectPower(spell)),
			std::max<int32_t>(1, hero->getEffectPowerDivisor(spell)), empowerBonusPercent);
		if(patchCount)
		{
			const int32_t powerStep = detail::quicksandSpellPowerStep(rules,
				std::max<int32_t>(1, hero->getEffectPowerDivisor(spell)));
			result = "Places " + std::to_string(*patchCount)
				+ " concealed Quicksand patches on legal empty ground hexes. Walking creatures stop when entering a patch; flying creatures ignore it.\n\nBase count: min(5, "
				+ "2 + floor(Spell Power / " + std::to_string(powerStep / heroAttributes::RATING_PER_POINT)
				+ ")). Nature rank, Spellcraft, and Empower strengthen only the Spell Power part. "
				+ "The displayed count includes those bonuses.";
			if(hero->hasActivePerk(std::string(NATURE_MAGIC_SKILL), std::string(NATURE_MIRE_SHAPER)))
				result += " Mire Shaper adds one patch after the ordinary five-patch cap, allowing up to six patches.";
		}
	}
}

void describeCure(std::string & result, const CGHeroInstance * hero, const spells::Spell * spell)
{
	if(hero && cureEnabled(hero->getMagicRules(), spell->getId()))
	{
		const auto & rules = hero->getMagicRules();
		const int coefficientBasisPoints = spellPowerCoefficientBasisPoints(rules, hero, spell->getId());
		const int empowerBonusPercent = empowerSpellBonusPercent(rules, hero, spell->getId());
		int64_t coefficientTenThousandths = 15'000LL * heroAttributes::RATING_PER_POINT * coefficientBasisPoints
			* (100 + empowerBonusPercent) / (SPELL_POWER_COEFFICIENT_BASIS_POINTS * 100LL);
		if(hero->hasActivePerk("new-horizons:lightMagic", "new-horizons:lightMagic.healer"))
			coefficientTenThousandths = coefficientTenThousandths * 120 / 100;
		const std::string spellPowerCoefficient = fixedPointFromScaledValue(coefficientTenThousandths, 4);
		result = "Remove one eligible physical affliction at random from a friendly surviving stack. Then heal wounds first and permanently "
			"restore eligible original casualties with any remaining HP.\n\nBase healing: 25 + "
			+ spellPowerCoefficient + " \u00d7 Spell Power HP.";
		if(newHorizonsHeroes::fieldPhysicianHealingPercent(hero) > 0)
		{
			const auto healing = hero->getSpellBonus(spell, cureHealingBudget(hero, std::max<int32_t>(0, hero->getEffectPower(spell)),
				coefficientBasisPoints, empowerBonusPercent), nullptr);
			result = "Remove one eligible physical affliction at random from a friendly surviving stack. Then heal wounds first and permanently "
				"restore eligible original casualties with any remaining HP.\n\nOrdinary healing budget: " + std::to_string(healing)
				+ " HP before battle-only and target-specific bonuses. Field Physician is included in both the fixed healing "
				"and the Spell Power part. Healer, when present, strengthens only the Spell Power part.";
		}
	}
}

void describeBlessDuration(std::string & result, const CGHeroInstance * hero, const spells::Spell * spell)
{
	if(hero && rulesActive(hero->getMagicRules())
		&& hero->getMagicRules()["rulesetVersion"].Integer() == SCHOOL_RANK_POWER_COEFFICIENT_RULESET_VERSION
		&& spellVariantBase(hero->getMagicRules(), spell->getId()) == SpellID::BLESS)
	{
		const auto & rules = hero->getMagicRules();
		const int coefficientBasisPoints = spellPowerCoefficientBasisPoints(rules, hero, spell->getId());
		const int empowerBonusPercent = empowerSpellBonusPercent(rules, hero, spell->getId());
		const int64_t power = std::max<int32_t>(0, hero->getEffectPower(spell));
		const int specialtyPercent = hero->getNonDamageSpellSpecialtyBonusPercent(SpellID(SpellID::BLESS));
		const int ordinaryDuration = blessOrdinaryDuration(power, coefficientBasisPoints,
			empowerBonusPercent, specialtyPercent);
		const int64_t spellDurationModifier = static_cast<int64_t>(hero->valOfBonuses(
			BonusType::SPELL_DURATION, BonusSubtypeID()))
			+ hero->valOfBonuses(BonusType::SPELL_DURATION, BonusSubtypeID(SpellID(SpellID::BLESS)))
			+ spellDurationBonus(hero, SpellID::BLESS);
		const bool benediction = hasBenedictionPerk(hero);
		const int itemRounds = itemDurationRounds(*hero, *spell->getId().toSpell(), std::clamp(hero->getEffectLevel(spell), 0, 3));
		const int totalDuration = blessCasterDuration(*hero, ordinaryDuration) + itemRounds;
		result += "\n\nCurrent ordinary duration: " + std::to_string(ordinaryDuration)
			+ (ordinaryDuration == 1 ? " round" : " rounds") + " (combined Spell Power coefficient: "
			+ percentFromBasisPoints(coefficientBasisPoints) + "). Current total before battle-only adjustments: "
			+ std::to_string(totalDuration) + (totalDuration == 1 ? " round." : " rounds.");
		if(spellDurationModifier != 0)
			result += " SPELL_DURATION modifier: " + std::to_string(spellDurationModifier) + ".";
		if(itemRounds != 0)
			result += " Items add " + std::to_string(itemRounds) + (itemRounds == 1 ? " round." : " rounds.");
		if(benediction)
			result += " Benediction adds 1 round.";
	}
}

void describeChainRetention(std::string & result, const CGHeroInstance * hero, const spells::Spell * spell)
{
	if(hero && rulesActive(hero->getMagicRules())
		&& spell->getJsonKey() == "new-horizons:masterChainLightning")
	{
		// Keep the translated base description complete for hero-independent help
		// surfaces, then add the live value only where a hero context exists.
		result += "\n\nCurrent retention: "
			+ std::to_string(masterChainLightningRetentionPercent(hero->level)) + "%.";
	}
}

void describeSpellcraft(std::string & result, const CGHeroInstance * hero, const spells::Spell * spell)
{
	if(hero && rulesActive(hero->getMagicRules())
		&& hero->getMagicRules()["rulesetVersion"].Integer() == SCHOOL_RANK_POWER_COEFFICIENT_RULESET_VERSION
		&& hero->getMagicRules().Struct().contains("spellcraftEfficiencyPercent")
		&& registeredSpellcraftRank(hero) > MasteryLevel::NONE
		&& spell->getJsonKey() != newHorizonsSorcery::FOCUS_MAGIC_SPELL
		&& spell->isCommonHeroSpell() && spellAllowedBySavedRoster(hero->getMagicRules(), spell->getId())
		&& !isAdventureSpell(hero->getMagicRules(), spell->getId())
		&& !spellSchoolSkills(hero->getMagicRules(), spell->getId()).empty())
	{
		const int efficiencyPercent = spellcraftEfficiencyPercent(hero->getMagicRules(), registeredSpellcraftRank(hero));
		result += "\n\nSpellcraft: " + std::to_string(efficiencyPercent)
			+ "% of normal strength from Spell Power, applied after School rank.";
		const int ordinary = newHorizonsSpellDamage::bonusesAdd(hero->getMagicRules())
			? addedDamageCoefficientBasisPoints(hero->getMagicRules(), hero, spell->getId(),
				newHorizonsHeroes::captureSpellcraftContext(hero->getMagicRules(), hero, spell->getId(), true).factors,
				newHorizonsHeroes::SpellcraftComponent::NUMERICAL)
			: spellPowerCoefficientBasisPoints(hero->getMagicRules(), hero, spell->getId());
		const int direct = directDamageSpellPowerCoefficientBasisPoints(hero->getMagicRules(), hero, spell->getId());
		if(direct != ordinary)
			result += " Your specialty changes damage from Spell Power to "
				+ percentFromBasisPoints(direct)
				+ " of normal strength after School and Spellcraft. Other effects keep their usual strength.";
	}
}

void appendCapturedReadouts(std::string & result, const CGHeroInstance * hero, const spells::Spell * spell,
	const JsonNode & savedMagicRules, int coefficientBasisPoints, bool hasSavedSchoolRankCoefficient,
	bool phantomCoefficient)
{
	const auto rawPower = std::max(0, hero->getEffectPower(spell));
	if(phantomCoefficient)
		result += "\nCurrent ordinary Integrity per 10,000 source current HP: "
			+ std::to_string(newHorizonsSorcery::phantomArmyPool(savedMagicRules, 10000, rawPower,
				hero->hasActivePerk("new-horizons:sorceryMagic", "new-horizons:sorceryMagic.illusionist"),
				coefficientBasisPoints, empowerSpellBonusPercent(savedMagicRules, hero, spell->getId()),
				hero->getNonDamageSpellSpecialtyBonusPercent(spell->getId())))
			+ " (real HP floors only after the capped fraction and Illusionist).";
	const auto damageBonuses = [&](int32_t perkPercent, int32_t empowerPercent)
	{
		return newHorizonsSpellDamage::powerBonuses(savedMagicRules, damageSpellPowerCoefficientBasisPoints(savedMagicRules, hero, spell->getId()),
			perkPercent, empowerPercent, hero->getDamageSpellSpecialtyBonusPercent(spell->getId()));
	};
	if(spell->getJsonKey() == "new-horizons:hexOfPain")
	{
		const bool painweaver = hasSavedSchoolRankCoefficient
			&& hero->hasActivePerk("new-horizons:shadowMagic", "new-horizons:shadowMagic.painweaver");
		const auto bonuses = damageBonuses(painweaver ? PAINWEAVER_POWER_PERCENT : 0, empowerSpellBonusPercent(savedMagicRules, hero, spell->getId()));
		result += "\nCurrent ordinary captured flat damage: "
			+ std::to_string(hexOfPainFlatDamage(rawPower, bonuses.coefficientBasisPoints,
				bonuses.empowerPercent, bonuses.specialtyPercent, false))
			+ ". Each trigger adds the unchanged 10% damage share.";
	}
	if(spell->getJsonKey() == "new-horizons:plague")
	{
		const auto bonuses = damageBonuses(0, 0);
		result += "\nCurrent captured raw tick damage: "
			+ std::to_string(plagueTickDamage(rawPower, bonuses.coefficientBasisPoints, bonuses.specialtyPercent))
			+ ". Later ticks and child infections reuse this snapshot.";
	}
	if(phantomCoefficient && hero->getNonDamageSpellSpecialtyBonusPercent(spell->getId()) > 0)
		result += "\nAstral specialty: +20% to the Spell Power-derived Integrity fraction before its cap and the doubling; "
			"the fixed 20%, Illusionist multiplier and duration are unchanged.";
	if((spell->getJsonKey() == "new-horizons:hexOfPain" || spell->getJsonKey() == "new-horizons:plague")
		&& hero->getDamageSpellSpecialtyBonusPercent(spell->getId()) > 0)
		result += "\nSpecialty: +15% to the initial Spell Power-derived flat damage only; "
			"the fixed term and subsequent damage-share/spread snapshot are unchanged.";
}

void appendFocusReadout(std::string & result, const CGHeroInstance * hero, const spells::Spell * spell)
{
	const int rank = hero->getEffectLevel(spell);
	result += "\n\nAt your rank: +" + std::to_string(newHorizonsSorceryRevision::focusRangedAttack(hero, spell->getId(), rank))
		+ " Ranged Attack and +" + std::to_string(newHorizonsFocusMagic::ammoForRank(rank))
		+ " ammo. Casting it again on the same stack refills the ammo from this spell; it does not add more.";
}

void appendPowerCoefficientReadout(std::string & result, const CGHeroInstance * hero, const spells::Spell * spell)
{
	if(!hero || !rulesActive(hero->getMagicRules()))
		return;
	const auto & savedMagicRules = hero->getMagicRules();
	const bool focusMagicCoefficient = spell->getJsonKey() == newHorizonsSorcery::FOCUS_MAGIC_SPELL;
	const bool hasSavedSchoolRankCoefficient = savedMagicRules["rulesetVersion"].Integer()
		>= SCHOOL_RANK_POWER_COEFFICIENT_RULESET_VERSION;
	if((!hasSavedSchoolRankCoefficient && !focusMagicCoefficient)
		|| spellSchoolSkills(savedMagicRules, spell->getId()).empty())
		return;

	const int coefficientPercent = spellPowerCoefficientPercent(savedMagicRules, hero, spell->getId());
	const int coefficientBasisPoints = spellPowerCoefficientBasisPoints(savedMagicRules, hero, spell->getId());
	const bool cureCoefficient = cureEnabled(hero->getMagicRules(), spell->getId());
	const bool transfigureCoefficient = spell->getJsonKey() == "new-horizons:transfigureMatter";
	const bool phantomCoefficient = spell->getJsonKey() == "new-horizons:phantomArmy";
	appendCapturedReadouts(result, hero, spell, savedMagicRules, coefficientBasisPoints,
		hasSavedSchoolRankCoefficient, phantomCoefficient);
	const auto formula = spellDirectDamage(hero->getMagicRules(), spell->getJsonKey());
	const bool damageCoefficient = spell->isDamage()
		&& (spell->getBasePower() != 0 || (formula && formula->powerCoefficient != 0));
	if(!focusMagicCoefficient && !cureCoefficient && !transfigureCoefficient && !phantomCoefficient && !damageCoefficient)
		return;

	constexpr std::array<std::string_view, 4> rankNames{
		"No School Rank", "Basic School", "Advanced School", "Expert School"};
	if(focusMagicCoefficient)
	{
		appendFocusReadout(result, hero, spell);
		return;
	}

	const auto rankIndex = detail::schoolCoefficientRankIndex(coefficientPercent);
	if(!rankIndex)
		return;
	result += "\n\n" + std::string(rankNames[*rankIndex]) + ": "
		+ std::to_string(coefficientPercent)
		+ (transfigureCoefficient ? "% of normal golem HP from Spell Power."
			: phantomCoefficient ? "% of normal Phantom Integrity from Spell Power."
			: cureCoefficient ? "% of normal healing from Spell Power."
			: "% of normal damage from Spell Power.");
	return;
}
}

void applyContextualOverrides(std::string & result, const CGHeroInstance * hero, const spells::Spell * spell)
{
	if(hero && spell->getJsonKey() == newHorizonsTheChosen::SPELL_KEY)
	{
		if(const auto rules = newHorizonsTheChosen::rulesFor(hero->getMagicRules()))
		{
			const int schoolPercent = spellPowerCoefficientPercent(hero->getMagicRules(), hero, spell->getId());
			const int nominal = newHorizonsTheChosen::nominalDuration(*rules,
				hero->getEffectPower(spell), schoolPercent);
			const int exalted = newHorizonsTheChosen::exaltedChampionDurationBonus(*rules, hero);
			const int specialty = hero->compiledDevelopment()->chosenDurationBonus(hero->getHeroTypeID(), spell->getId());
			const int duration = nominal + exalted + specialty;
			result += "\n\nCurrent duration: " + std::to_string(duration)
				+ " rounds (capped ordinary duration " + std::to_string(nominal)
				+ "; Exalted Champion +" + std::to_string(exalted) + "; Inteus +" + std::to_string(specialty)
				+ "). Battle-only Extend Spell may add a round after the ordinary cap. "
				"Only one stack per army; a successful recast replaces the previous recipient.";
		}
		return;
	}
	describeResurrection(result, hero, spell);
	describeQuicksand(result, hero, spell);
	describeCure(result, hero, spell);
	describeBlessDuration(result, hero, spell);
	describeChainRetention(result, hero, spell);
	describeSpellcraft(result, hero, spell);
	appendPowerCoefficientReadout(result, hero, spell);
}
}
