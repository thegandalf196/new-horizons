/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "CreatureSupplementalStats.h"
#include "../../lib/CStack.h"
#include "../../lib/battle/BattleInfo.h"
#include "../../lib/battle/ArcaneInspiration.h"
#include "../../lib/battle/NewHorizonsCombatSkills.h"
#include "../../lib/battle/NewHorizonsCommandResources.h"
#include "../../lib/battle/NewHorizonsElementalAttunement.h"
#include "../../lib/battle/UnitMagicResistanceQuery.h"
#include "../../lib/battle/resistance/ResistanceAttack.h"
#include "../../lib/battle/resistance/ResistanceBonusBridge.h"
#include "../../lib/battle/resistance/ResistanceCollect.h"
#include "../../lib/combatScripts/IDamageCalculatorScript.h"
#include "../../lib/combatScripts/NativePhysicalProtection.h"
#include "../../lib/entities/hero/NewHorizonsNecromancyPolicy.h"
#include "../../lib/entities/hero/NewHorizonsNecromancy.h"
#include "../../lib/nativeRules/PreparedPilotRules.h"
#include "../../lib/entities/hero/NewHorizonsNecropolisCombatSpecialties.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/spells/NewHorizonsMagic.h"
#include "../../lib/spells/MagicalDamageReduction.h"
#include "../../lib/spells/MagicHitForCast.h"
#include <algorithm>
#include <cmath>
#include <limits>

namespace creatureSupplementalStats
{
namespace
{
Retaliations retaliationAllowance(const CStackInstance & armyStack, const CStack * battleStack,
	const CGHeroInstance * hero)
{
	if(battleStack)
		return {std::max(0, battleStack->counterAttacks.available()),
			std::max(0, battleStack->counterAttacks.total()), !battleStack->counterAttacks.isLimited()};
	if(armyStack.hasBonusOfType(BonusType::SIEGE_WEAPON) || armyStack.hasBonusOfType(BonusType::NO_RETALIATION))
		return {};
	const int64_t ordinary = std::max<int64_t>(0, 1LL + armyStack.valOfBonuses(BonusType::ADDITIONAL_RETALIATION));
	const int64_t total = ordinary + newHorizonsNecromancy::tombGuardAdditionalRetaliations(hero, armyStack.getCreatureID());
	const int bounded = static_cast<int>(std::clamp<int64_t>(total, 0, std::numeric_limits<int32_t>::max()));
	return {bounded, bounded, armyStack.hasBonusOfType(BonusType::UNLIMITED_RETALIATIONS)};
}

/// The hero- and stack-borne protection inputs every attack on the stack
/// carries; no attacker, attack admission, projection or battlefield state.
DamageAttackInfo universalProtectionInputs(const CStackInstance & armyStack, const CStack * battleStack,
	const CGHeroInstance * hero)
{
	DamageAttackInfo inputs;
	inputs.newHorizonsArmorerReductionPercent = newHorizonsCombatSkills::armorerReductionPercent(hero);
	inputs.unyieldingBonesReductionBasisPoints = 10 * newHorizonsHeroes::unyieldingBonesPermille(hero);
	const auto * prepared = hero ? hero->getPreparedPilotPerks() : nullptr;
	inputs.intrinsicPhysicalDamageReductionPercent = battleStack
		? battleStack->intrinsicPhysicalDamageReductionPercent()
		: ((prepared && prepared->hasPerkEffects(newHorizonsNecromancy::DEATH_LORD_ID))
			? 0 : newHorizonsNecromancy::graveplatePhysicalReductionPercent(hero, armyStack.getCreatureID()));
	inputs.stoneboundPhysicalReductionBasisPoints = battleStack
		? battleStack->elementalAttunementPassives().physicalReductionBasisPoints
		: newHorizonsElementalAttunement::captureProfile(hero).stoneboundBasisPoints;
	if(battleStack && battleStack->getBattle())
		inputs.arcaneBulwarkReductionPercent = arcaneInspiration::physicalReductionPercent(
			*battleStack, battleStack->getBattle()->battleGetOwner(battleStack));
	inputs.resistanceFacts.defenderHeroLevel = hero ? static_cast<int16_t>(std::min<uint32_t>(hero->level, 1000)) : 0;
	return inputs;
}

std::optional<int> physicalReduction(const CStackInstance & armyStack, const CStack * battleStack,
	const CGHeroInstance * hero, const JsonNode & rules)
{
	const int cap = newHorizonsMagic::physicalDamageReductionCapPercent(rules);
	if(cap < 0)
		return std::nullopt;
	const IBonusBearer & bearer = battleStack ? *battleStack->getBonusBearer() : *armyStack.getBonusBearer();
	// The canonical pure fold reads only these scalar inputs and detached facts.
	auto inputs = universalProtectionInputs(armyStack, battleStack, hero);
	inputs.physicalDamageReductionCapPercent = cap;
	const auto facts = nativeDamage::captureUniversalPhysicalProtection(bearer);
	const double remaining = nativeDamage::physicalDamageReductionFactor(inputs, facts);
	constexpr int64_t precision = 100'000'000;
	int64_t damage = std::llround(std::clamp(remaining, 0.0, 1.0) * precision);
	if(battleStack && battleStack->getBattle())
		damage = newHorizonsCommand::mitigateIncomingDamage(*battleStack->getBattle(), battleStack, damage);
	return static_cast<int>(std::llround((precision - damage) * 10000.0 / precision));
}

std::array<int32_t, 3> shownResistances(const CStackInstance & armyStack, const CStack * battleStack,
	const CGHeroInstance * hero, const JsonNode & rules)
{
	const IBonusBearer & bearer = battleStack ? *battleStack->getBonusBearer() : *armyStack.getBonusBearer();
	const auto inputs = universalProtectionInputs(armyStack, battleStack, hero);
	std::array<int32_t, 3> result{};
	for(const auto kind : {resistance::Kind::MELEE, resistance::Kind::RANGED})
	{
		auto sources = resistance::attackSources(inputs, kind);
		resistance::appendBridgedSources(bearer, kind, sources, inputs.resistanceFacts.defenderHeroLevel);
		result[static_cast<size_t>(kind)] = resistance::resolveFor(bearer, kind, {}, std::move(sources)).effectiveBasisPoints;
	}
	const auto magic = battleStack && battleStack->getBattle()
		? resistance::shownMagicResistance(*battleStack->getBattle(), *battleStack)
		: resistance::shownMagicResistance(rules, bearer);
	result[static_cast<size_t>(resistance::Kind::MAGIC)] = magic.value_or(0);
	return result;
}
}

Readout query(const CStackInstance & armyStack, const CStack * battleStack,
	const CGHeroInstance * hero, const JsonNode & magicRules)
{
	// Live protection follows the current controller, including Hypnotize.
	if(battleStack && battleStack->getBattle())
		hero = battleStack->getBattle()->battleGetOwnerHero(battleStack);
	Readout result;
	result.retaliations = retaliationAllowance(armyStack, battleStack, hero);
	result.physicalReductionBasisPoints = physicalReduction(armyStack, battleStack, hero, magicRules);
	result.magicalReductionBasisPoints = battleStack && battleStack->getBattle()
		? spells::commonMagicalProtectionBasisPoints(*battleStack->getBattle(), *battleStack)
		: spells::commonMagicalProtectionBasisPoints(armyStack, hero, magicRules);
	result.spellMagicalReductionBasisPoints = battleStack && battleStack->getBattle()
		? spells::spellMagicalProtectionBasisPoints(*battleStack->getBattle(), *battleStack)
		: spells::spellMagicalProtectionBasisPoints(armyStack, hero, magicRules);
	const auto * prepared = hero ? hero->getPreparedPilotPerks() : nullptr;
	const int legacyBoneward = (prepared && prepared->hasPerkEffects(newHorizonsNecromancy::DARK_CONVERSION_ID))
		? 0 : newHorizonsNecromancy::bonewardMagicResistancePercent(hero, armyStack.getCreatureID());
	result.magicResistancePercent = battleStack ? battleStack->magicResistance()
		: battle::combinedMagicResistance(armyStack.valOfBonuses(BonusType::MAGIC_RESISTANCE),
			legacyBoneward, 0,
			newHorizonsMagic::rulesActive(magicRules));
	if(resistance::rulesActive(magicRules))
		result.resistanceBasisPoints = shownResistances(armyStack, battleStack, hero, magicRules);
	return result;
}

std::string remainingOfTotal(int64_t available, int64_t total)
{
	if(available == total)
		return std::to_string(total);
	return std::to_string(available) + "/" + std::to_string(total);
}

std::string retaliationText(const Retaliations & value)
{
	if(value.unlimited)
		return "∞";
	return remainingOfTotal(value.available, value.total);
}

std::string percentageText(int basisPoints)
{
	basisPoints = std::clamp(basisPoints, 0, 10'000);
	std::string result = std::to_string(basisPoints / 100);
	const int fraction = std::abs(basisPoints % 100);
	if(fraction != 0)
	{
		result += ".";
		if(fraction < 10)
			result += "0";
		result += std::to_string(fraction);
		if(result.back() == '0')
			result.pop_back();
	}
	return result + "%";
}

bool hasSpellOnlyMagicalProtection(const Readout & readout)
{
	return readout.magicalReductionBasisPoints && readout.spellMagicalReductionBasisPoints
		&& *readout.spellMagicalReductionBasisPoints > *readout.magicalReductionBasisPoints;
}

std::string magicalProtectionText(const Readout & readout)
{
	if(!readout.magicalReductionBasisPoints)
		return "--";
	if(hasSpellOnlyMagicalProtection(readout))
		return percentageText(*readout.spellMagicalReductionBasisPoints) + "*";
	return percentageText(*readout.magicalReductionBasisPoints);
}
}
