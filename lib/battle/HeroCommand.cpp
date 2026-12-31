/*
 * HeroCommand.cpp, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#include "StdInc.h"
#include "HeroCommand.h"
#include "NewHorizonsCommandResources.h"
#include "HeroCommandRules.h"
#include "IBattleState.h"
#include "../mapObjects/CGHeroInstance.h"
#include "../callback/IGameInfoCallback.h"

namespace heroCommands
{
std::string key(HeroCommand command)
{
	switch(command)
	{
	case HeroCommand::CHARGE: return "charge";
	case HeroCommand::HOLD_THE_LINE: return "holdTheLine";
	case HeroCommand::ADVANCE: return "advance";
	case HeroCommand::AGGRESSIVE: return "aggressive";
	case HeroCommand::DEFENSIVE: return "defensive";
	case HeroCommand::FOCUS_FIRE: return "focusFire";
	case HeroCommand::RIPOSTE: return "riposte";
	case HeroCommand::BRACE: return "brace";
	case HeroCommand::PROTECT: return "protect";
	case HeroCommand::FLANK: return "flank";
	case HeroCommand::SECOND_WIND: return "secondWind";
	case HeroCommand::FEINT: return "feint";
	case HeroCommand::VANGUARD: return "vanguard";
	case HeroCommand::SPREAD_OUT: return "spreadOut";
	case HeroCommand::PRESS_THE_ATTACK: return "pressTheAttack";
	case HeroCommand::STAND_READY: return "standReady";
	case HeroCommand::VOLLEY: return "volley";
	default: return {};
	}
}

bool valid(HeroCommand command)
{
	return isActive(command);
}

bool isActive(HeroCommand command)
{
	return std::ranges::find(CANONICAL_COMMANDS, command) != CANONICAL_COMMANDS.end();
}

bool isCanonicalRules(const JsonNode & rules)
{
	return rules.isStruct() && rules["rulesetVersion"].getType() == JsonNode::JsonType::DATA_INTEGER
		&& rules["rulesetVersion"].Integer() == CURRENT_RULESET_VERSION;
}

bool supportedByRules(const JsonNode & rules, HeroCommand command)
{
	return isActive(command) && isCanonicalRules(rules) && newHorizonsCommand::usesRules(rules)
		&& rules["commands"].Struct().contains(key(command));
}

bool isDoctrine(HeroCommand command)
{
	return command == HeroCommand::AGGRESSIVE || command == HeroCommand::DEFENSIVE;
}

void validateRules(const JsonNode & rules)
{
	if(rules.isNull() || (rules.isStruct() && rules.Struct().empty()))
		return;
	if(!rules.isStruct())
		throw std::runtime_error("Invalid New Horizons combat ruleset shape");
	if(!newHorizonsCommand::usesRules(rules))
		throw std::runtime_error("Active Order rules require a recognized issuance policy");
	validateStanceRules(rules);
}

int orderPotency(int value, const HeroOrderState & state, const JsonNode & magicRules)
{
	return newHorizonsHeroLuck::orderPotency(value, magicRules, isActive(state.command) && state.luckyDay());
}

int orderPotency(int intrinsicValue, int valueWithCompanions,
	const HeroOrderState & state, const JsonNode & magicRules)
{
	const int64_t result = static_cast<int64_t>(orderPotency(intrinsicValue, state, magicRules))
		+ static_cast<int64_t>(valueWithCompanions) - intrinsicValue;
	return static_cast<int>(std::clamp<int64_t>(result,
		std::numeric_limits<int>::min(), std::numeric_limits<int>::max()));
}
}

const JsonNode & IGameInfoCallback::getHeroCommandRules() const
{
	static const JsonNode legacy;
	return legacy;
}

const JsonNode & IBattleInfo::getHeroCommandRules() const
{
	static const JsonNode legacy;
	return legacy;
}
