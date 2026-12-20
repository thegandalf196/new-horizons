/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "ResistanceRulesBlock.h"

#include "ResistanceAttack.h"
#include "ResistanceEffects.h"
#include "../../bonuses/BonusEnum.h"
#include "../../json/JsonNode.h"
#include "../../spells/NewHorizonsMagic.h"

VCMI_LIB_NAMESPACE_BEGIN

namespace resistance
{
namespace
{
constexpr int MAXIMUM_REFERENCE_DEFENSE = 99;
constexpr int MAXIMUM_REFUND_DIVISOR = 100000;

#define BONUS_NAME(x) std::string_view(#x),
constexpr std::array resistanceBlockBonusNames = { BONUS_LIST };
#undef BONUS_NAME

bool resistanceBlockWholeNumber(const JsonNode & node, int64_t minimum, int64_t maximum)
{
	return node.getType() == JsonNode::JsonType::DATA_INTEGER && node.Integer() >= minimum && node.Integer() <= maximum;
}

std::optional<EffectKind> resistanceBlockKind(const JsonNode & node)
{
	if(!node.isString())
		return std::nullopt;
	if(node.String() == "numeric")
		return EffectKind::NUMERIC;
	if(node.String() == "onOff")
		return EffectKind::ON_OFF;
	if(node.String() == "damageOverTime")
		return EffectKind::DAMAGE_OVER_TIME;
	if(node.String() == "unaffected")
		return EffectKind::UNAFFECTED;
	return std::nullopt;
}

std::optional<MagnitudeRounding> resistanceBlockRounding(const JsonNode & node)
{
	if(!node.isString())
		return std::nullopt;
	if(node.String() == "towardZero")
		return MagnitudeRounding::TOWARD_ZERO;
	if(node.String() == "nearest")
		return MagnitudeRounding::NEAREST;
	if(node.String() == "nearestMinimumOne")
		return MagnitudeRounding::NEAREST_MINIMUM_ONE;
	return std::nullopt;
}

/// The row, or the reason it is refused.
std::variant<EffectRow, std::string> resistanceBlockRow(const JsonNode & node)
{
	if(!node.isStruct())
		return std::string("is not an object");
	for(const auto & [key, value] : node.Struct())
		if(key != "kind" && key != "magnitude" && key != "rounding")
			return "has the unknown key " + key;
	EffectRow row;
	const auto kind = resistanceBlockKind(node["kind"]);
	if(!kind)
		return std::string("needs kind numeric, onOff, damageOverTime or unaffected");
	row.kind = *kind;
	const bool hasMagnitude = node.Struct().contains("magnitude");
	const bool hasRounding = node.Struct().contains("rounding");
	if(row.kind != EffectKind::NUMERIC)
	{
		if(hasMagnitude || hasRounding)
			return std::string("has magnitude or rounding, which only a numeric effect takes");
		return row;
	}
	if(!node["magnitude"].isVector() || node["magnitude"].Vector().empty())
		return std::string("needs a magnitude list of bonus types");
	for(const auto & type : node["magnitude"].Vector())
	{
		if(!type.isString() || !vstd::contains(resistanceBlockBonusNames, std::string_view(type.String())))
			return "names the unknown bonus type " + (type.isString() ? type.String() : std::string("(not a string)"));
		if(vstd::contains(row.magnitude, type.String()))
			return "names the bonus type " + type.String() + " twice";
		row.magnitude.push_back(type.String());
	}
	const auto rounding = resistanceBlockRounding(node["rounding"]);
	if(!rounding)
		return std::string("needs rounding towardZero, nearest or nearestMinimumOne");
	row.rounding = *rounding;
	return row;
}
}

MagicRules MagicRules::fromCapturedRules(const JsonNode & magicRules)
{
	MagicRules result;
	const auto & block = magicRules["resistance"];
	if(!block.isStruct())
		return result;
	const auto number = [&block](const char * key, int64_t minimum, int64_t maximum)
	{
		return block[key].isNumber() ? static_cast<int32_t>(std::clamp<int64_t>(block[key].Integer(), minimum, maximum)) : 0;
	};
	result.magicShotReferenceDefense = number("magicShotReferenceDefense", 0, MAXIMUM_REFERENCE_DEFENSE);
	result.effectPenetrationBasisPoints = number("effectPenetrationBasisPoints", 0, EFFECTIVE_CAP_BASIS_POINTS);
	result.refundDivisor = number("refundDivisor", 0, MAXIMUM_REFUND_DIVISOR);
	const auto & floors = block["insistentFloorPercentByRank"];
	if(floors.isVector())
		for(size_t rank = 0; rank < result.insistentFloorPercentByRank.size() && rank < floors.Vector().size(); ++rank)
			if(floors.Vector()[rank].isNumber())
				result.insistentFloorPercentByRank[rank] = static_cast<int32_t>(std::clamp<int64_t>(floors.Vector()[rank].Integer(), 0, 100));
	return result;
}

void validateEffectRows(const JsonNode & effects)
{
	if(!effects.isStruct())
		throw std::runtime_error("Resistance rules need an effects object");
	for(const auto & [key, node] : effects.Struct())
	{
		if(key.empty())
			throw std::runtime_error("Resistance effect row without a name");
		const auto row = resistanceBlockRow(node);
		if(const auto * reason = std::get_if<std::string>(&row))
			throw std::runtime_error("Resistance effect row " + key + " " + *reason);
	}
}

std::optional<EffectRow> effectRow(const JsonNode & magicRules, const std::string & key)
{
	const auto & effects = magicRules["resistance"]["effects"];
	if(!effects.isStruct() || !effects.Struct().contains(key))
		return std::nullopt;
	const auto row = resistanceBlockRow(effects[key]);
	if(const auto * parsed = std::get_if<EffectRow>(&row))
		return *parsed;
	return std::nullopt;
}

void mergeInstalledEffects(JsonNode & block, const JsonNode & installedEffects)
{
	if(!installedEffects.isStruct())
		return;
	for(const auto & [key, node] : installedEffects.Struct())
		if(!block["effects"].isStruct() || !block["effects"].Struct().contains(key))
			block["effects"][key] = node;
}

bool rowScales(const EffectRow & row, BonusType type)
{
	const auto index = static_cast<size_t>(type);
	return row.kind == EffectKind::NUMERIC && index < resistanceBlockBonusNames.size()
		&& vstd::contains(row.magnitude, std::string(resistanceBlockBonusNames[index]));
}

void refuseIncompleteEffects(const JsonNode & magicRules, const std::vector<std::string> & requiredKeys)
{
	const auto & block = magicRules["resistance"];
	if(!block.isStruct())
		return;
	const auto & effects = block["effects"];
	std::vector<std::string> faults;
	for(const auto & key : requiredKeys)
		if(!effects.isStruct() || !effects.Struct().contains(key))
			faults.push_back(key + " has no row");
	if(effects.isStruct())
		for(const auto & [key, row] : effects.Struct())
			if(std::string_view(key).starts_with(STATUS_ROW_PREFIX)
				&& !statusNameBound(std::string_view(key).substr(STATUS_ROW_PREFIX.size())))
				faults.push_back(key + " is bound to no effect");
	if(faults.empty())
		return;
	std::string message = "Resistance rules refused: the effect table is incomplete:";
	for(const auto & fault : faults)
		message += " " + fault + ";";
	throw std::runtime_error(message);
}

void completeCapturedEffects(JsonNode & magicRules, const JsonNode & installedEffects, const std::vector<std::string> & requiredKeys)
{
	if(!magicRules.isStruct() || !magicRules.Struct().contains("resistance") || !magicRules.Struct().at("resistance").isStruct())
		return;
	mergeInstalledEffects(magicRules["resistance"], installedEffects);
	refuseIncompleteEffects(magicRules, requiredKeys);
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
	static constexpr std::array<std::string_view, 7> known = {"rulesetVersion", "penetrationCapBasisPoints", "magicShotReferenceDefense",
		"effectPenetrationBasisPoints", "insistentFloorPercentByRank", "refundDivisor", "effects"};
	for(const auto & [key, value] : block.Struct())
		if(!vstd::contains(known, std::string_view(key)))
			throw std::runtime_error("Unknown Resistance rule: " + key);
	if(!resistanceBlockWholeNumber(block["rulesetVersion"], RULES_VERSION, RULES_VERSION))
		throw std::runtime_error("Resistance rules need rulesetVersion 1");
	if(!resistanceBlockWholeNumber(block["penetrationCapBasisPoints"], 0, EFFECTIVE_CAP_BASIS_POINTS))
		throw std::runtime_error("Resistance rules need an integer penetrationCapBasisPoints in [0,5000]");
	if(!resistanceBlockWholeNumber(block["magicShotReferenceDefense"], 0, MAXIMUM_REFERENCE_DEFENSE))
		throw std::runtime_error("Resistance rules need an integer magicShotReferenceDefense in [0,99]");
	if(!resistanceBlockWholeNumber(block["effectPenetrationBasisPoints"], 0, EFFECTIVE_CAP_BASIS_POINTS))
		throw std::runtime_error("Resistance rules need an integer effectPenetrationBasisPoints in [0,5000]");
	if(!resistanceBlockWholeNumber(block["refundDivisor"], 1, MAXIMUM_REFUND_DIVISOR))
		throw std::runtime_error("Resistance rules need an integer refundDivisor in [1,100000]");
	const auto & floors = block["insistentFloorPercentByRank"];
	if(!floors.isVector() || floors.Vector().size() != 4)
		throw std::runtime_error("Resistance rules need insistentFloorPercentByRank with four entries");
	int64_t previous = 0;
	for(const auto & floor : floors.Vector())
	{
		if(!resistanceBlockWholeNumber(floor, previous, 100))
			throw std::runtime_error("Resistance rules need insistentFloorPercentByRank as integers in [0,100] that do not fall with rank");
		previous = floor.Integer();
	}
	if(floors.Vector().front().Integer() != 0)
		throw std::runtime_error("Resistance rules need insistentFloorPercentByRank to start with 0 for no rank");
	validateEffectRows(block["effects"]);
}
}

VCMI_LIB_NAMESPACE_END
