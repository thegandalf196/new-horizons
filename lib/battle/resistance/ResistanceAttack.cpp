/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "ResistanceAttack.h"

#include "DamageClassification.h"
#include "ResistanceValue.h"
#include "../Unit.h"
#include "../../GameLibrary.h"
#include "../../bonuses/Bonus.h"
#include "../../bonuses/BonusList.h"
#include "../../bonuses/BonusSelector.h"
#include "../../combatScripts/IDamageCalculatorScript.h"
#include "../../CSkillHandler.h"
#include "../../json/JsonNode.h"
#include "../../spells/NewHorizonsMagic.h"

VCMI_LIB_NAMESPACE_BEGIN

namespace resistance
{
namespace
{
constexpr int BASIS_POINTS_PER_PERCENT = 100;

/// The defender's bonuses of the older physical protection type that hold for
/// this attack's range, already in basis points.
TConstBonusListPtr resistanceMappedProtection(const IBonusBearer & defender, Kind kind)
{
	static const auto type = Selector::type()(BonusType::PHYSICAL_DAMAGE_REDUCTION_BASIS_POINTS);
	static const CSelector melee = type.And(Selector::effectRange()(BonusLimitEffect::NO_LIMIT)
		.Or(Selector::effectRange()(BonusLimitEffect::ONLY_MELEE_FIGHT)));
	static const CSelector ranged = type.And(Selector::effectRange()(BonusLimitEffect::NO_LIMIT)
		.Or(Selector::effectRange()(BonusLimitEffect::ONLY_DISTANCE_FIGHT)));
	return kind == Kind::RANGED
		? defender.getBonuses(ranged, "resistance_mapped_physical_protection_ranged")
		: defender.getBonuses(melee, "resistance_mapped_physical_protection_melee");
}

bool resistanceMappedBonusCounts(const Bonus & bonus)
{
	return bonus.valType == BonusValueType::ADDITIVE_VALUE && bonus.val != 0;
}

int32_t resistanceArmorerPoints(const DamageAttackInfo & attack)
{
	return std::max(0, attack.newHorizonsArmorerReductionPercent) * BASIS_POINTS_PER_PERCENT;
}

int32_t resistancePavisePoints(const DamageAttackInfo & attack, Kind kind)
{
	return kind == Kind::RANGED ? std::max(0, attack.paviseDamageReductionPercent) * BASIS_POINTS_PER_PERCENT : 0;
}

Source resistanceArmorerSource(int32_t basisPoints)
{
	Source source;
	source.sourceType = BonusSource::SECONDARY_SKILL;
	source.sourceId = BonusSourceID(SecondarySkill(SecondarySkill::ARMORER));
	if(const auto * skill = SecondarySkill(SecondarySkill::ARMORER).toEntity(LIBRARY))
		source.label = skill->getNameTranslated();
	source.basisPoints = basisPoints;
	source.situational = true;
	return source;
}
}

bool rulesActive(const JsonNode & magicRules)
{
	if(!newHorizonsMagic::rulesActive(magicRules)
		|| magicRules["rulesetVersion"].Integer() != newHorizonsMagic::CURRENT_RULESET_VERSION)
		return false;
	const auto & block = magicRules["resistance"];
	return block.isStruct() && block["rulesetVersion"].isNumber() && block["rulesetVersion"].Integer() == RULES_VERSION;
}

void validateRules(const JsonNode & magicRules)
{
	if(!magicRules.isStruct() || !magicRules.Struct().contains("resistance"))
		return;
	// No game saved before this block existed carries it, so the ruleset
	// requirement cannot refuse an existing save.
	if(!magicRules["rulesetVersion"].isNumber()
		|| magicRules["rulesetVersion"].Integer() != newHorizonsMagic::CURRENT_RULESET_VERSION)
		throw std::runtime_error("Unsupported New Horizons magic rules: Resistance requires magic rules v3");
	const auto & block = magicRules["resistance"];
	if(!block.isStruct())
		throw std::runtime_error("Invalid Resistance rules block");
	for(const auto & [key, value] : block.Struct())
		if(key != "rulesetVersion" && key != "penetrationCapBasisPoints")
			throw std::runtime_error("Unknown Resistance rule: " + key);
	const auto wholeNumber = [](const JsonNode & node, int64_t minimum, int64_t maximum)
	{
		return node.getType() == JsonNode::JsonType::DATA_INTEGER && node.Integer() >= minimum && node.Integer() <= maximum;
	};
	if(!wholeNumber(block["rulesetVersion"], RULES_VERSION, RULES_VERSION))
		throw std::runtime_error("Resistance rules need rulesetVersion 1");
	if(!wholeNumber(block["penetrationCapBasisPoints"], 0, EFFECTIVE_CAP_BASIS_POINTS))
		throw std::runtime_error("Resistance rules need an integer penetrationCapBasisPoints in [0,5000]");
}

std::optional<Kind> kindOfAttack(const DamageAttackInfo & attack)
{
	const auto kind = kindFor(attack.damageKind);
	if(!attack.physicalDamage || !kind || *kind == Kind::MAGIC)
		return std::nullopt;
	return kind;
}

std::vector<Source> attackSources(const DamageAttackInfo & attack, Kind kind)
{
	std::vector<Source> result;
	if(const auto armorer = resistanceArmorerPoints(attack))
		result.push_back(resistanceArmorerSource(armorer));
	if(const auto pavise = resistancePavisePoints(attack, kind))
	{
		// Pavise is a perk of the Armorer Skill and has no identifier of its own
		// here; the interface names it from the Skill's perk text.
		Source source = resistanceArmorerSource(pavise);
		source.label.clear();
		result.push_back(std::move(source));
	}
	if(attack.defender)
	{
		const auto mapped = resistanceMappedProtection(*attack.defender, kind);
		for(const auto & bonus : *mapped)
			if(resistanceMappedBonusCounts(*bonus))
				result.push_back(Source{bonus->source, bonus->sid, sourceLabel(*bonus), bonus->val, true});
	}
	return result;
}

int64_t attackBasisPoints(const DamageAttackInfo & attack, Kind kind)
{
	int64_t result = resistanceArmorerPoints(attack) + resistancePavisePoints(attack, kind);
	if(attack.defender && attack.defender->mayHaveBonusType(BonusType::PHYSICAL_DAMAGE_REDUCTION_BASIS_POINTS))
	{
		const auto mapped = resistanceMappedProtection(*attack.defender, kind);
		for(const auto & bonus : *mapped)
			if(resistanceMappedBonusCounts(*bonus))
				result += bonus->val;
	}
	return result;
}

std::optional<Breakdown> forAttack(const DamageAttackInfo & attack, const Rules & rules)
{
	const auto kind = kindOfAttack(attack);
	if(!kind || !attack.defender)
		return std::nullopt;
	return resolveFor(*attack.defender, *kind, collectPenetration(attack.attacker, *kind, rules),
		attackSources(attack, *kind));
}

int32_t usedForAttack(const DamageAttackInfo & attack, const Rules & rules)
{
	const auto kind = kindOfAttack(attack);
	if(!kind || !attack.defender)
		return -1;
	return usedBasisPointsOf(*attack.defender, *kind, penetrationBasisPointsOf(attack.attacker, *kind, rules),
		attackBasisPoints(attack, *kind));
}

int32_t usedForAttack(const DamageAttackInfo & attack, const JsonNode & magicRules)
{
	if(!rulesActive(magicRules))
		return -1;
	const auto kind = kindOfAttack(attack);
	if(!kind || !attack.defender)
		return -1;
	const int32_t penetration = attack.attacker && attack.attacker->mayHaveBonusType(BonusType::RESISTANCE_PENETRATION)
		? penetrationBasisPointsOf(attack.attacker, *kind, Rules::fromCapturedRules(magicRules)) : 0;
	const int64_t ofTheAttack = attackBasisPoints(attack, *kind);
	if(!attack.defender->mayHaveBonusType(BonusType::RESISTANCE))
		return usedBasisPoints(effectiveBasisPoints(ofTheAttack), penetration);
	return usedBasisPointsOf(*attack.defender, *kind, penetration, ofTheAttack);
}
}

VCMI_LIB_NAMESPACE_END
