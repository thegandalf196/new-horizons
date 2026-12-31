/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "HeroCommandRules.h"
#include "HeroCommand.h"
#include "../bonuses/BonusCustomTypes.h"
#include "../mapObjects/CGHeroInstance.h"

namespace heroCommands
{
namespace
{
constexpr int MAX_COEFFICIENT = 1000;
constexpr int MAX_PRICE_PERCENT = 90;

void requireFields(const JsonNode & node, std::initializer_list<const char *> names)
{
	if(!node.isStruct() || node.Struct().size() != names.size())
		throw std::runtime_error("Invalid stance and Order rule fields");
	for(const auto * name : names)
		if(!node.Struct().contains(name))
			throw std::runtime_error("Missing stance and Order rule field: " + std::string(name));
}

void requireInteger(const JsonNode & node, int least, int most)
{
	if(node.getType() != JsonNode::JsonType::DATA_INTEGER || node.Integer() < least || node.Integer() > most)
		throw std::runtime_error("Invalid stance and Order rule number");
}

void validateCommand(const JsonNode & definition, HeroCommand command)
{
	const bool stance = isStance(command);
	if(stance)
	{
		requireFields(definition, {"kind", "percent", "pricePercent"});
		requireInteger(definition["pricePercent"], 0, MAX_PRICE_PERCENT);
	}
	else
		requireFields(definition, {"kind", "percent"});
	if(!definition["kind"].isString() || definition["kind"].String() != (stance ? "stance" : "order"))
		throw std::runtime_error("Invalid kind of the command " + key(command));
	const auto & percent = definition["percent"];
	requireFields(percent, {"base", "attack", "defense", "cap"});
	for(const auto * name : {"base", "attack", "defense"})
		if(!percent[name].isNumber() || !std::isfinite(percent[name].Float())
			|| percent[name].Float() < 0 || percent[name].Float() > MAX_COEFFICIENT)
			throw std::runtime_error("Invalid coefficient of the command " + key(command));
	requireInteger(percent["cap"], 1, MAX_EFFECT_PERCENT);
}
}

bool enabled(const JsonNode & rules)
{
	return supportedByRules(rules, HeroCommand::HOLD_THE_LINE);
}

const JsonNode & percentFormula(const JsonNode & rules, HeroCommand command)
{
	return rules["commands"][key(command)]["percent"];
}

int percentCap(const JsonNode & rules, HeroCommand command)
{
	return static_cast<int>(percentFormula(rules, command)["cap"].Integer());
}

int pricePercent(const JsonNode & rules, HeroCommand command)
{
	return isStance(command) ? static_cast<int>(rules["commands"][key(command)]["pricePercent"].Integer()) : 0;
}

int addedPercent(const JsonNode & rules, const CGHeroInstance & hero, HeroCommand command)
{
	int result = hero.valOfBonuses(BonusType::ORDER_DAMAGE, BonusSubtypeID(BonusCustomSubtype(static_cast<int32_t>(command))));
	if(command == HeroCommand::PRESS_THE_ATTACK && hero.hasActivePerk("new-horizons:offense", "new-horizons:offense.encirclement"))
		result += static_cast<int>(rules["perkBonuses"]["spearheadDamagePercent"].Integer());
	if(command == HeroCommand::HOLD_THE_LINE && hero.hasActivePerk(newHorizonsShieldMaster::SKILL, newHorizonsShieldMaster::PERK))
		result += static_cast<int>(rules["perkBonuses"]["shieldMasterReductionPercent"].Integer());
	if(command == HeroCommand::FOCUS_FIRE && hero.hasActivePerk("new-horizons:command", "new-horizons:command.combinedArms"))
		result += static_cast<int>(rules["perkBonuses"]["combinedArmsDamagePercent"].Integer());
	return result;
}

void validateStanceRules(const JsonNode & rules)
{
	requireFields(rules, {"schemaVersion", "rulesetVersion", "warfarePolicyVersion", "perkBonuses", "commands"});
	requireInteger(rules["schemaVersion"], 1, 1);
	requireInteger(rules["rulesetVersion"], CURRENT_RULESET_VERSION, CURRENT_RULESET_VERSION);
	requireInteger(rules["warfarePolicyVersion"], 1, 1);
	requireFields(rules["perkBonuses"], {"spearheadDamagePercent", "shieldMasterReductionPercent", "combinedArmsDamagePercent"});
	for(const auto & [name, value] : rules["perkBonuses"].Struct())
		requireInteger(value, 0, 100);
	const auto & commands = rules["commands"];
	if(!commands.isStruct() || commands.Struct().size() != CANONICAL_COMMANDS.size())
		throw std::runtime_error("The rules must define every stance and Order and no other command");
	for(const auto command : CANONICAL_COMMANDS)
	{
		if(!commands.Struct().contains(key(command)))
			throw std::runtime_error("Missing rules of the command " + key(command));
		validateCommand(commands[key(command)], command);
	}
}
}
