/*
 * NewHorizonsPerkRules.cpp, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in the main folder
 *
 */
#include "StdInc.h"
#include "../../network/InitializationProfile.h"
#include "../../nativeRules/PreparedPilotRules.h"
#include "NewHorizonsPerkRules.h"
#include "../../mapObjects/NewHorizonsEstatesPolicy.h"
#include "../../battle/NewHorizonsElementalAttunement.h"
#include "../../battle/NewHorizonsWarfare.h"
#include "NewHorizonsNecromancyPolicy.h"
#include "NewHorizonsHeroRules.h"
#include "NewHorizonsRuleValidation.h"

#include <array>
#include <cmath>
#include <cctype>
#include <set>
#include <stdexcept>

namespace newHorizonsHeroes
{
bool crisisCommandProfileActive(const JsonNode &)
{
	return false;
}


namespace
{
void requirePerkRule(bool valid, const std::string & detail)
{
	if(!valid)
		throw std::runtime_error("Invalid New Horizons perk rules: " + detail);
}

void perkRuleFields(const JsonNode & node, std::initializer_list<std::string_view> allowed)
{
	requirePerkRule(node.isStruct(), "object required");
	for(const auto & [key, value] : node.Struct())
		requirePerkRule(std::find(allowed.begin(), allowed.end(), key) != allowed.end(), "unknown field " + key);
}

bool perkRuleInteger(const JsonNode & node, int minimum, int maximum)
{
	return node.isNumber() && std::isfinite(node.Float()) && node.Float() >= minimum && node.Float() <= maximum
		&& std::floor(node.Float()) == node.Float();
}

bool scopedId(std::string_view id)
{
	const auto separator = id.find(':');
	if(separator == std::string_view::npos || separator == 0 || separator + 1 >= id.size()
		|| id.find(':', separator + 1) != std::string_view::npos)
		return false;
	for(size_t i = 0; i < id.size(); ++i)
	{
		if(i == separator)
			continue;
		const auto c = static_cast<unsigned char>(id[i]);
		if(i == 0 || (i == separator + 1))
		{
			if(!std::islower(c))
				return false;
		}
		else if(i < separator)
		{
			if(!(std::islower(c) || std::isdigit(c) || c == '_' || c == '-' || c == '.'))
				return false;
		}
		else if(!(std::isalnum(c) || c == '_' || c == '-' || c == '.'))
			return false;
	}
	return true;
}

void validateEffectParameters(const JsonNode & parameters)
{
	perkRuleFields(parameters, {"commandBonus", "leadershipPercent", "coreLeadershipPercent",
		"eliteChampionLeadershipPercent", "nativeFactionLeadershipPercent", "foreignFactionLeadershipPercent",
		"meleeLeadershipPercent", "rangedLeadershipPercent", "regimentalLeadershipPercent",
		"combinedArmsLeadershipPercent", "allStacksLeadershipPercent", "skeletonRequirementDiscountPercent",
		"orderEfficiencyPercent", "attackEfficiencyBonusPP",
		"defenseEfficiencyBonusPP", "firstOrderEfficiencyBonusPP", "allEfficiencyBonusPP",
		"efficiencyBonusPPPerMorale", "maximumEfficiencyBonusPP", "creatureAttack", "creatureDefense",
		"maximumHealthPercent", "initiative", "battlefieldSpeed", "additionalRetaliations",
		"magicalReductionPercent", "directAttackDamagePercent", "attackAndSpellReductionPercent",
		"focusFireMeleeBonusPercent", "feintReductionBonusPP", "feintReductionCapPercent",
		"slotGrades", "requiresActiveOrder", "attackDamagePercent", "maximumNegativeSpellRounds",
		"retaliationsConsumed", "attackDamageReductionPercent", "beneficialDurationBonusRounds", "enemySpellCostBonus"});
	requirePerkRule(!parameters.Struct().empty(), "nonempty effect parameters");
	for(const auto & [key, value] : parameters.Struct())
	{
		if(key == "requiresActiveOrder")
			requirePerkRule(value.isBool() && value.Bool(), "requiresActiveOrder must be true");
		else if(key == "slotGrades")
		{
			requirePerkRule(value.isVector() && !value.Vector().empty() && value.Vector().size() <= 3, "slotGrades");
			std::set<std::string> grades;
			for(const auto & grade : value.Vector())
			{
				requirePerkRule(grade.isString() && (grade.String() == "core" || grade.String() == "elite"
					|| grade.String() == "champion"), "slot grade");
				requirePerkRule(grades.insert(grade.String()).second, "duplicate slot grade");
			}
		}
		else
		{
			const int maximum = key == "attackDamageReductionPercent" ? 100
				: (key == "maximumNegativeSpellRounds" || key == "retaliationsConsumed"
					|| key == "beneficialDurationBonusRounds") ? 1000 : 1000000;
			requirePerkRule(value.getType() == JsonNode::JsonType::DATA_INTEGER && perkRuleInteger(value, 0, maximum),
				"nonnegative integer effect parameter " + key);
		}
	}
}

void validateEffect(const JsonNode & effect, const std::string & context)
{
	perkRuleFields(effect, {"status", "description", "parameters"});
	if(effect.Struct().contains("parameters"))
		validateEffectParameters(effect["parameters"]);
	requirePerkRule(effect["status"].isString() && (effect["status"].String() == "active"
		|| effect["status"].String() == "planned"), context + " effect status");
	requirePerkRule(effect["description"].isString() && !effect["description"].String().empty(), context + " effect description");
}

void validateDetails(const JsonNode & node, const std::string & context)
{
	if(node.Struct().contains("details"))
		requirePerkRule(node["details"].isString() && !node["details"].String().empty(), context + " nonempty details");
}

void validateRank(const JsonNode & rank, const std::string & context)
{
	perkRuleFields(rank, {"description", "details", "effect", "mechanics"});
	validateDetails(rank, context);
	requirePerkRule(rank["description"].isString() && !rank["description"].String().empty(), context + " description");
	validateEffect(rank["effect"], context);
}

void validatePerk(const JsonNode & node, const std::string & skillId, const std::string & context,
	std::set<std::string> & identities)
{
	perkRuleFields(node, {"id", "name", "requires", "description", "details", "effect", "effects", "mechanics", "legacyIdentity"});
	if(node.Struct().contains("effects"))
	{
		requirePerkRule(node["effects"].isStruct(), context + " effects object");
		for(const auto & [effectKey, effectNode] : node["effects"].Struct())
		{
			requirePerkRule(!effectKey.empty() && effectNode.isStruct()
				&& effectNode["type"].isString() && !effectNode["type"].String().empty(),
				context + " effect " + effectKey);
		}
	}
	if(node.Struct().contains("legacyIdentity"))
	{
		const auto & legacy = node["legacyIdentity"];
		perkRuleFields(legacy, {"id", "commandPolicyVersion"});
		requirePerkRule(node["id"].isString() && node["id"].String() == "new-horizons:command.decisiveOrders"
			&& legacy["id"].isString() && legacy["id"].String() == "new-horizons:command.seizeInitiative"
			&& legacy["commandPolicyVersion"].getType() == JsonNode::JsonType::DATA_INTEGER
			&& legacy["commandPolicyVersion"].Integer() == 1, "released Grand Marshal identity mapping");
	}
	validateDetails(node, context);
	for(const auto * key : {"id", "name", "requires", "description"})
		requirePerkRule(node[key].isString() && !node[key].String().empty(), context + " nonempty " + key);
	requirePerkRule(scopedId(node["id"].String()), context + " scoped id");
	requirePerkRule(node["id"].String().starts_with(skillId + "."), context + " must belong to its skill");
	requirePerkRule(identities.insert(node["id"].String()).second, context + " duplicate id");
	requirePerkRule(node["requires"].String() == "basic" || node["requires"].String() == "advanced"
		|| node["requires"].String() == "expert", context + " prerequisite");
	validateEffect(node["effect"], context);
}


}

bool usesPerkRules(const JsonNode & rules)
{
	return !rules.isNull() && !(rules.isStruct() && rules.Struct().empty());
}

bool usesCommandAuthorityPolicy(const JsonNode & rules)
{
	if(!rules.isStruct() || !rules.Struct().contains("commandAuthorityPolicy"))
		return false;
	const auto & policy = rules["commandAuthorityPolicy"];
	perkRuleFields(policy, {"version"});
	requirePerkRule(policy["version"].getType() == JsonNode::JsonType::DATA_INTEGER
		&& policy["version"].Integer() == 1, "commandAuthorityPolicy version");
	return true;
}

bool usesWarcastPolicy(const JsonNode & rules)
{
	if(!rules.isStruct() || !rules.Struct().contains("warcastPolicy"))
		return false;
	const auto & policy = rules["warcastPolicy"];
	perkRuleFields(policy, {"version"});
	requirePerkRule(policy["version"].getType() == JsonNode::JsonType::DATA_INTEGER
		&& policy["version"].Integer() == 1, "warcastPolicy version");
	requirePerkRule(usesCommandAuthorityPolicy(rules), "Warcasting requires the Command/Authority policy");
	return true;
}

bool usesQuartermasterPolicy(const JsonNode & rules)
{
	if(!rules.isStruct() || !rules.Struct().contains("quartermasterPolicy"))
		return false;
	const auto & policy = rules["quartermasterPolicy"];
	perkRuleFields(policy, {"version"});
	requirePerkRule(policy["version"].getType() == JsonNode::JsonType::DATA_INTEGER
		&& policy["version"].Integer() == 1, "quartermasterPolicy version");
	requirePerkRule(usesWarcastPolicy(rules), "Quartermaster requires the Warcasting policy");
	return true;
}

bool requiresQuartermasterFormat(const JsonNode & rules)
{
	// Never throw for unrelated documents: callers scan every captured kind.
	return rules.isStruct() && rules.Struct().contains("quartermasterPolicy");
}

bool requiresWarcastFormat(const JsonNode & rules)
{
	// Never throw for unrelated documents: callers scan every captured kind.
	return rules.isStruct() && rules.Struct().contains("warcastPolicy");
}

void validateQuartermasterFormat(const JsonNode & perks, const JsonNode & heroes, bool supported, bool saving)
{
	if(!supported && (requiresQuartermasterFormat(perks) || requiresQuartermasterFormat(heroes)))
		throw std::runtime_error(saving ? "Cannot write Quartermaster rules to an older format"
			: "Older format claims Quartermaster rules");
}

bool usesHazardousBeastsPolicy(const JsonNode & rules)
{
	if(!rules.isStruct() || !rules.Struct().contains("hazardousBeastsPolicy"))
		return false;
	const auto & policy = rules["hazardousBeastsPolicy"];
	perkRuleFields(policy, {"version"});
	requirePerkRule(policy["version"].getType() == JsonNode::JsonType::DATA_INTEGER
		&& policy["version"].Integer() == 1, "hazardousBeastsPolicy version");
	return true;
}

bool requiresHazardousBeastsFormat(const JsonNode & rules)
{
	// Never throw for unrelated documents: callers scan every captured kind.
	return rules.isStruct() && rules.Struct().contains("hazardousBeastsPolicy");
}

size_t canonicalSkillCount(const JsonNode & rules)
{
	if(usesQuartermasterPolicy(rules))
		return PERK_QUARTERMASTER_SKILL_COUNT;
	if(usesWarcastPolicy(rules))
		return PERK_WARCAST_SKILL_COUNT;
	return usesCommandAuthorityPolicy(rules) ? PERK_CANONICAL_SKILL_COUNT : PERK_LEGACY_SKILL_COUNT;
}

void validateSkillOfferWeightRow(const JsonNode & classWeights, const JsonNode & rules)
{
	requirePerkRule(classWeights.isStruct() && classWeights.Struct().size() == canonicalSkillCount(rules),
		"complete policy-specific skill offer table required");
	requirePerkRule(classWeights.Struct().contains("new-horizons:authority") == usesCommandAuthorityPolicy(rules),
		"Authority offer row requires the Command/Authority policy");
	requirePerkRule(classWeights.Struct().contains("new-horizons:warcast") == usesWarcastPolicy(rules),
		"Warcasting offer row requires the Warcasting policy");
	requirePerkRule(classWeights.Struct().contains("new-horizons:quartermaster") == usesQuartermasterPolicy(rules),
		"Quartermaster offer row requires the Quartermaster policy");

	std::set<int> seenSkills;
	for(const auto & [skill, weight] : classWeights.Struct())
	{
		const auto skillId = detail::resolve(SecondarySkill::entityType(), skill);
		requirePerkRule(seenSkills.insert(skillId).second, "duplicate skill offer skill");
		requirePerkRule(perkRuleInteger(weight, 0, 100), "skill offer weight");
		if(skill == "new-horizons:authority")
			requirePerkRule(perkRuleInteger(weight, 1, 100), "Authority must be offerable to every captured class");
	}
}

int perkRequiredRank(std::string_view prerequisite)
{
	if(prerequisite == "basic")
		return 1;
	if(prerequisite == "advanced")
		return 2;
	if(prerequisite == "expert")
		return 3;
	throw std::runtime_error("Unknown New Horizons perk prerequisite");
}

std::optional<int> quickStudyRerollInterval(const JsonNode & rules)
{
	if(!rules.isStruct() || !rules.Struct().contains("connoisseurPolicy"))
		return std::nullopt;
	const auto & policy = rules["connoisseurPolicy"];
	perkRuleFields(policy, {"version"});
	requirePerkRule(perkRuleInteger(policy["version"], 1, 1), "Connoisseur policy version");
	return 1;
}

bool usesResistancePreciseCasting(const JsonNode & rules)
{
	if(!rules.isStruct() || !rules.Struct().contains("spellcraftPolicyVersion"))
		return false;
	requirePerkRule(perkRuleInteger(rules["spellcraftPolicyVersion"], 2, 2), "spellcraftPolicyVersion");
	return true;
}


static void validatePerkRulesImpl(const JsonNode & rules, nativeRules::PreparedPilotPerks * collector);
void validatePerkRules(const JsonNode & rules)
{
	validatePerkRulesImpl(rules, nullptr);
}
std::shared_ptr<const nativeRules::PreparedPilotPerks> preparePilotPerkRules(const JsonNode & rules)
{
	auto result = std::make_shared<nativeRules::PreparedPilotPerks>();
	validatePerkRulesImpl(rules, result.get());
	return result;
}

static void validatePerkRulesImpl(const JsonNode & rules, nativeRules::PreparedPilotPerks * collector)
{
	nhLoadProfile::Scope measured(nhLoadProfile::Metric::PerkValidation);
	if(!usesPerkRules(rules))
		return;
	perkRuleFields(rules, {"schemaVersion", "rulesetVersion", "sourceDocument", "sourceSha256",
		"maxSkillChoices", "maxPerkChoices", "maxPerksPerSkill", "skills", "offerWeightPolicyVersion", "supportMachinePolicy",
		"perkOfferNormalization", "perkProgressionPolicyVersion", "necromancyPolicy", "sylvanTacticsPolicy", "commandPolicyVersion", "elementalAttunementPolicy", "connoisseurPolicy",
		"metamagicPolicy", "divineMandatePolicy", "demonicGatingPolicy", "bloodragePolicy", "commandAuthorityPolicy", "warcastPolicy", "quartermasterPolicy", "hazardousBeastsPolicy", "warfarePolicyVersion", "unifiedSkillProgressionVersion", "fourOfferProgressionVersion", "estatesPolicyVersion", "spellcraftPolicyVersion"});
	if(rules.Struct().contains("supportMachinePolicy"))
		requirePerkRule(rules["supportMachinePolicy"].getType() == JsonNode::JsonType::DATA_INTEGER
			&& rules["supportMachinePolicy"].Integer() == 2, "supportMachinePolicy");
	usesResistancePreciseCasting(rules);
	usesHazardousBeastsPolicy(rules);
	newHorizonsEstates::validateRevisedPolicy(rules);
	validatePassiveFactionPolicies(rules);
	newHorizonsWarfare::validatePolicy(rules);
	quickStudyRerollInterval(rules);
	if(usesCommandAuthorityPolicy(rules))
	{
		requirePerkRule(!rules.Struct().contains("commandPolicyVersion"), "finite Command policy conflicts with Command/Authority");
		requirePerkRule(!rules.Struct().contains("necromancyPolicy")
			|| (rules["necromancyPolicy"].isStruct() && rules["necromancyPolicy"]["version"].getType() == JsonNode::JsonType::DATA_INTEGER
			&& (rules["necromancyPolicy"]["version"].Integer() >= 2 && rules["necromancyPolicy"]["version"].Integer() <= 4)), "Command/Authority requires a supported Necromancy policy");
		requirePerkRule(rules["warfarePolicyVersion"].getType() == JsonNode::JsonType::DATA_INTEGER
			&& rules["warfarePolicyVersion"].Integer() == 1, "warfarePolicyVersion");
	}
	else
	{
		requirePerkRule(!rules.Struct().contains("warfarePolicyVersion"), "Warfare requires Command/Authority policy");
		requirePerkRule(!rules["necromancyPolicy"].isStruct() || !rules["necromancyPolicy"]["version"].isNumber()
			|| rules["necromancyPolicy"]["version"].Integer() != 3, "Necromancy policy3 requires Command/Authority");
		requirePerkRule(rules["commandPolicyVersion"].getType() == JsonNode::JsonType::DATA_INTEGER
			&& rules["commandPolicyVersion"].Integer() == 1, "commandPolicyVersion");
	}
	newHorizonsElementalAttunement::validatePolicy(rules);
	usesSylvanTactics(rules);
	newHorizonsNecromancy::validatePolicy(rules);
	requirePerkRule(perkRuleInteger(rules["schemaVersion"], PERK_SCHEMA_VERSION, PERK_SCHEMA_VERSION), "schemaVersion");
	requirePerkRule(perkRuleInteger(rules["rulesetVersion"], PERK_MIN_RULESET_VERSION, PERK_RULESET_VERSION), "rulesetVersion");
	if(rules.Struct().contains("offerWeightPolicyVersion"))
		requirePerkRule(perkRuleInteger(rules["offerWeightPolicyVersion"], 1,
			PERK_OFFER_WEIGHT_POLICY_VERSION), "offerWeightPolicyVersion");
	if(rules["offerWeightPolicyVersion"].isNumber() && rules["offerWeightPolicyVersion"].Integer() == 2)
	{
		const auto & normalization = rules["perkOfferNormalization"];
		perkRuleFields(normalization, {"maximumPreferenceRatio", "mathVersion"});
		const auto & ratio = normalization["maximumPreferenceRatio"];
		requirePerkRule(ratio.isNumber() && std::isfinite(ratio.Float()) && ratio.Float() >= 1.0,
			"finite maximumPreferenceRatio >= 1 required");
		requirePerkRule(perkRuleInteger(normalization["mathVersion"], PERK_OFFER_NORMALIZATION_MATH_VERSION,
			PERK_OFFER_NORMALIZATION_MATH_VERSION), "perk normalization mathVersion");
	}
	else
		requirePerkRule(!rules.Struct().contains("perkOfferNormalization"), "normalization requires policy2");
	if(rules.Struct().contains("perkProgressionPolicyVersion"))
	{
		requirePerkRule(rules["perkProgressionPolicyVersion"].getType() == JsonNode::JsonType::DATA_INTEGER
			&& rules["perkProgressionPolicyVersion"].Integer() >= 1
			&& rules["perkProgressionPolicyVersion"].Integer() <= PERK_PROGRESSION_POLICY_VERSION,
			"perkProgressionPolicyVersion");
		requirePerkRule(usesR2PerkOffers(rules), "strict perk progression requires captured weight policy2");
	}
	validateHeroProgressionPolicy(rules);
	requirePerkRule(rules["sourceDocument"].isString() && !rules["sourceDocument"].String().empty(), "sourceDocument");
	requirePerkRule(rules["sourceSha256"].isString() && rules["sourceSha256"].String().size() == 64, "sourceSha256");
	for(const auto c : rules["sourceSha256"].String())
		requirePerkRule(std::isxdigit(static_cast<unsigned char>(c)) && !std::isupper(static_cast<unsigned char>(c)), "sourceSha256");
	requirePerkRule(perkRuleInteger(rules["maxSkillChoices"], PERK_MAX_SKILL_CHOICES, PERK_MAX_SKILL_CHOICES), "maxSkillChoices");
	requirePerkRule(perkRuleInteger(rules["maxPerkChoices"], PERK_MAX_PERK_CHOICES, PERK_MAX_PERK_CHOICES), "maxPerkChoices");
	requirePerkRule(perkRuleInteger(rules["maxPerksPerSkill"], PERK_MAX_PERKS_PER_SKILL, PERK_MAX_PERKS_PER_SKILL),
		"maxPerksPerSkill");
	requirePerkRule(rules["skills"].isStruct() && rules["skills"].Struct().size() == canonicalSkillCount(rules),
		"complete skill coverage required");
	requirePerkRule(rules["skills"].Struct().contains("new-horizons:authority") == usesCommandAuthorityPolicy(rules),
		"Authority requires the Command/Authority policy");
	requirePerkRule(rules["skills"].Struct().contains("new-horizons:warcast") == usesWarcastPolicy(rules), "Warcasting requires the Warcasting policy");
	requirePerkRule(rules["skills"].Struct().contains("new-horizons:quartermaster") == usesQuartermasterPolicy(rules),
		"Quartermaster requires the Quartermaster policy");
	std::set<std::string> skills;
	std::set<std::string> identities;
	if(nhLoadProfile::active())
		nhLoadProfile::count(nhLoadProfile::Metric::SkillRows, rules["skills"].Struct().size());
	for(const auto & [key, node] : rules["skills"].Struct())
	{
		perkRuleFields(node, {"id", "name", "domain", "availability", "description", "details", "ranks", "perks"});
		validateDetails(node, key);
		requirePerkRule(scopedId(key), "scoped skill key");
		requirePerkRule(node["id"].isString() && node["id"].String() == key, "skill key/id mismatch");
		requirePerkRule(skills.insert(key).second, "duplicate skill id");
		requirePerkRule(node["name"].isString() && !node["name"].String().empty(), "skill name");
		static const std::set<std::string> domains = {"Martial", "Magic", "Hybrid", "Strategic", "Faction"};
		static const std::set<std::string> availability = {"All heroes", "Might-exclusive", "Magic-exclusive",
			"Castle heroes only", "Rampart heroes only", "Tower heroes only", "Dungeon heroes only",
			"Inferno heroes only", "Necropolis heroes only", "Stronghold heroes only",
			"Fortress heroes only", "Conflux heroes only"};
		requirePerkRule(node["domain"].isString() && domains.contains(node["domain"].String()), "skill domain");
		requirePerkRule(node["availability"].isString() && availability.contains(node["availability"].String()),
			"skill availability");
		requirePerkRule(node["description"].isString() && !node["description"].String().empty(), "skill description");
		perkRuleFields(node["ranks"], {"basic", "advanced", "expert"});
		for(const auto * rank : {"basic", "advanced", "expert"})
		{
			validateRank(node["ranks"][rank], key + " rank " + rank);
			nativeRules::validatePilotRankRow(key, rank, node["ranks"][rank], collector);
		}
		requirePerkRule(node["perks"].isVector() && node["perks"].Vector().size() == PERK_CANONICAL_POOL_SIZE,
			key + " must have ten perks");
		if(nhLoadProfile::active())
			nhLoadProfile::count(nhLoadProfile::Metric::PerkRows, node["perks"].Vector().size());
		std::array<size_t, 3> counts{};
		for(size_t i = 0; i < node["perks"].Vector().size(); ++i)
		{
			validatePerk(node["perks"].Vector()[i], key, key + " perk " + std::to_string(i), identities);
			nativeRules::validatePilotPerkRow(key, node["perks"].Vector()[i], collector);
			const auto & prerequisite = node["perks"].Vector()[i]["requires"].String();
			if(prerequisite == "basic")
				++counts[0];
			else if(prerequisite == "advanced")
				++counts[1];
			else
				++counts[2];
		}
		requirePerkRule(counts[0] == PERK_BASIC_POOL_SIZE && counts[1] == PERK_ADVANCED_POOL_SIZE
			&& counts[2] == PERK_EXPERT_POOL_SIZE, key + " must have four basic, four advanced and two expert perks");
	}
}

bool usesWeightedPerkOffers(const JsonNode & rules)
{
	validatePerkRules(rules);
	return usesPerkRules(rules) && rules.Struct().contains("offerWeightPolicyVersion");
}

bool usesR2PerkOffers(const JsonNode & rules)
{
	return usesPerkRules(rules) && rules["offerWeightPolicyVersion"].isNumber()
		&& rules["offerWeightPolicyVersion"].Integer() == 2;
}

bool usesStrictPerkProgression(const JsonNode & rules)
{
	return usesPerkRules(rules)
		&& rules["perkProgressionPolicyVersion"].getType() == JsonNode::JsonType::DATA_INTEGER
		&& rules["perkProgressionPolicyVersion"].Integer() >= 1
		&& rules["perkProgressionPolicyVersion"].Integer() <= PERK_PROGRESSION_POLICY_VERSION;
}

bool usesExclusivePerkTiers(const JsonNode & rules)
{
	return usesStrictPerkProgression(rules)
		&& rules["perkProgressionPolicyVersion"].Integer() >= 2;
}

void ValidatedPerkRules::validateWeightedSerialization(bool supported, bool r2Supported, bool strictSupported, bool optionalRerollSupported, bool passiveFactionSupported) const
{
	if(!passiveFactionSupported && rules.isStruct())
		for(const auto * key : {"metamagicPolicy", "divineMandatePolicy", "demonicGatingPolicy", "bloodragePolicy"})
			if(rules.Struct().contains(key))
				throw std::runtime_error("Cannot serialize passive faction skills to an older format");
	if(quickStudyRerollInterval(rules) && !optionalRerollSupported)
		throw std::runtime_error("Cannot serialize optional Quick Study policy to an older format");
	if(rules.isStruct() && rules.Struct().contains("perkProgressionPolicyVersion") && !strictSupported)
		throw std::runtime_error("Cannot serialize strict perk progression to an older format");
	if(usesPerkRules(rules) && rules.Struct().contains("offerWeightPolicyVersion") && !supported)
		throw std::runtime_error("Cannot serialize weighted perk offers to an older format");
	if(usesR2PerkOffers(rules) && !r2Supported)
		throw std::runtime_error("Cannot serialize R2 perk offers to an older format");
}

void validateWeightedPerkSerialization(const JsonNode & rules, bool supported, bool r2Supported, bool strictSupported, bool optionalRerollSupported, bool passiveFactionSupported)
{
	const ValidatedPerkRules admitted(rules);
	admitted.validateWeightedSerialization(supported, r2Supported, strictSupported, optionalRerollSupported, passiveFactionSupported);
}

void validateWeightedPerkCapture(const JsonNode & development, const JsonNode & perks)
{
	if(!usesWeightedPerkOffers(perks))
		return;
	requirePerkRule(usesRules(development), "weighted perk capture requires hero rules");
	validateHeroRules(development, true);
	requirePerkRule(development["skillOfferWeights"].isStruct(), "weighted perk capture requires the full skill offer table");
	requirePerkRule(usesCommandAuthorityPolicy(development) == usesCommandAuthorityPolicy(perks),
		"hero and perk Command/Authority markers must agree");
	requirePerkRule(usesWarcastPolicy(development) == usesWarcastPolicy(perks),
		"hero and perk Warcasting markers must agree");
	requirePerkRule(usesQuartermasterPolicy(development) == usesQuartermasterPolicy(perks),
		"hero and perk Quartermaster markers must agree");
}


}
