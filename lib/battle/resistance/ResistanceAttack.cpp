/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "ResistanceAttack.h"

#include "DamageClassification.h"
#include "ResistanceBonusBridge.h"
#include "ResistanceSources.h"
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
Source resistancePayloadSource(PhysicalSource id, int32_t basisPoints)
{
	Source source;
	source.sourceType = BonusSource::OTHER;
	source.sourceId = sourceIdOf(id);
	if(id == PhysicalSource::ARMORER)
	{
		source.sourceType = BonusSource::SECONDARY_SKILL;
		source.sourceId = BonusSourceID(SecondarySkill(SecondarySkill::ARMORER));
	}
	source.label = payloadSourceLabel(id);
	source.basisPoints = basisPoints;
	source.situational = true;
	return source;
}

bool resistancePenetrationIgnored(const DamageAttackInfo & attack)
{
	return attack.defender && ignoresPenetration(*attack.defender);
}
}

bool rulesActive(const JsonNode & magicRules)
{
	// The block first: a game without it, which is every shipped game, answers after one lookup.
	const auto & block = magicRules["resistance"];
	if(!block.isStruct() || !newHorizonsMagic::rulesActive(magicRules)
		|| magicRules["rulesetVersion"].Integer() != newHorizonsMagic::CURRENT_RULESET_VERSION)
		return false;
	return block["rulesetVersion"].isNumber() && block["rulesetVersion"].Integer() == RULES_VERSION;
}

int summonHealthFactor(const JsonNode & magicRules)
{
	return rulesActive(magicRules) ? 2 : 1;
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
	visitPayloadSources(attack, kind, SourceRole::RESISTANCE, [&result](PhysicalSource id, int32_t basisPoints)
	{
		result.push_back(resistancePayloadSource(id, basisPoints));
	});
	if(attack.defender)
		appendBridgedSources(*attack.defender, kind, result, attack.resistanceFacts.defenderHeroLevel);
	return result;
}

std::vector<Source> attackPenetrationSources(const DamageAttackInfo & attack, Kind kind)
{
	std::vector<Source> result;
	visitPayloadSources(attack, kind, SourceRole::PENETRATION, [&result](PhysicalSource id, int32_t basisPoints)
	{
		result.push_back(resistancePayloadSource(id, basisPoints));
	});
	return result;
}

int64_t attackBasisPoints(const DamageAttackInfo & attack, Kind kind)
{
	return payloadBasisPoints(attack, kind, SourceRole::RESISTANCE)
		+ (attack.defender ? bridgedBasisPoints(*attack.defender, kind, attack.resistanceFacts.defenderHeroLevel) : 0);
}

std::optional<Breakdown> forAttack(const DamageAttackInfo & attack, const Rules & rules)
{
	const auto kind = kindOfAttack(attack);
	if(!kind || !attack.defender)
		return std::nullopt;
	// A stack that ignores penetration meets none, whatever the attacker carries.
	const auto penetration = resistancePenetrationIgnored(attack) ? Penetration{}
		: collectPenetration(attack.attacker, *kind, rules, attackPenetrationSources(attack, *kind));
	return resolveFor(*attack.defender, *kind, penetration, attackSources(attack, *kind));
}

int32_t usedForAttack(const DamageAttackInfo & attack, const Rules & rules)
{
	const auto kind = kindOfAttack(attack);
	if(!kind || !attack.defender)
		return -1;
	const int32_t penetration = resistancePenetrationIgnored(attack) ? 0 : penetrationBasisPointsOf(attack.attacker, *kind,
		rules, payloadBasisPoints(attack, *kind, SourceRole::PENETRATION));
	return usedBasisPointsOf(*attack.defender, *kind, penetration, attackBasisPoints(attack, *kind));
}

int32_t usedForAttack(const DamageAttackInfo & attack, const JsonNode & magicRules)
{
	// The preparation step asked the rules for this attack; only a payload
	// assembled by hand makes the calculator ask them again.
	if(attack.resistanceFacts.rulesChecked ? !attack.resistanceFacts.prepared : !rulesActive(magicRules))
		return -1;
	// A physical payload that did not pass the ordinary preparation has neither a
	// kind nor its facts; resolving it would quietly fall back to the older
	// protection, so it is refused instead.
	if(attack.physicalDamage && !attack.resistanceFacts.prepared)
		throw std::logic_error("Damage payload was not prepared for the Resistance rules");
	const auto kind = kindOfAttack(attack);
	if(!kind || !attack.defender)
		return -1;
	// The cap is read from the rules and the attacker's list is asked for only
	// when something may pierce; a stack that ignores penetration meets none.
	const int64_t ofTheBlow = payloadBasisPoints(attack, *kind, SourceRole::PENETRATION);
	const bool carried = attack.attacker && attack.attacker->mayHaveBonusType(BonusType::RESISTANCE_PENETRATION);
	const int32_t penetration = (ofTheBlow > 0 || carried) && !resistancePenetrationIgnored(attack)
		? penetrationBasisPointsOf(carried ? attack.attacker : nullptr, *kind, Rules::fromCapturedRules(magicRules), ofTheBlow) : 0;
	const int64_t ofTheAttack = attackBasisPoints(attack, *kind);
	if(!attack.defender->mayHaveBonusType(BonusType::RESISTANCE))
		return usedBasisPoints(effectiveBasisPoints(ofTheAttack), penetration);
	return usedBasisPointsOf(*attack.defender, *kind, penetration, ofTheAttack);
}
}

VCMI_LIB_NAMESPACE_END
