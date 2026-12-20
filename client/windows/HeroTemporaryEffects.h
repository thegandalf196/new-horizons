/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "../../lib/bonuses/BonusEnum.h"

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace heroTemporaryEffects
{
// Null means the existing catalogue owns formatting; an empty result hides
// this precise damage instance without exposing other hidden marker types.
inline std::optional<std::string> preciseOutgoingDamageText(BonusType type,
	BonusValueType valueType, int value, bool hidden)
{
	if(type != BonusType::GENERAL_DAMAGE_PREMY_PERMILLE || valueType != BonusValueType::ADDITIVE_VALUE)
		return std::nullopt;
	if(hidden)
		return std::string();
	const int64_t magnitude = value < 0 ? -static_cast<int64_t>(value) : static_cast<int64_t>(value);
	std::string result = (value >= 0 ? "+" : "-") + std::to_string(magnitude / 10);
	if(magnitude % 10)
		result += "." + std::to_string(magnitude % 10);
	return result + "% outgoing damage";
}

// A duration is read from the live bonus, never inferred from visit history.
inline bool visibleDuration(BonusDuration::Type duration, int remaining)
{
	if(duration == 0 || duration == BonusDuration::PERMANENT)
		return false;
	if((duration & (BonusDuration::N_DAYS | BonusDuration::N_TURNS)) && remaining <= 0)
		return false;
	return true;
}

inline std::string expiry(BonusDuration::Type duration, int remaining)
{
	std::vector<std::string> conditions;
	const auto add = [&](BonusDuration::Type flag, const std::string & text)
	{
		if(duration & flag)
			conditions.push_back(text);
	};
	add(BonusDuration::ONE_BATTLE, "until the end of the next battle");
	add(BonusDuration::ONE_DAY, "until the end of today");
	add(BonusDuration::ONE_WEEK, "until the end of this week");
	add(BonusDuration::N_DAYS, std::to_string(remaining) + (remaining == 1 ? " day remaining" : " days remaining"));
	add(BonusDuration::N_TURNS, std::to_string(remaining) + (remaining == 1 ? " round remaining" : " rounds remaining"));
	add(BonusDuration::UNTIL_BEING_ATTACKED, "until damaged by an attack");
	add(BonusDuration::UNTIL_ATTACK, "until an attack or retaliation");
	add(BonusDuration::UNTIL_OWN_ATTACK, "until its own attack");
	add(BonusDuration::STACK_GETS_TURN, "until its next turn");
	add(BonusDuration::COMMANDER_KILLED, "until the commander dies");
	add(BonusDuration::UNTIL_TAKING_INDIRECT_DAMAGE, "until indirect damage");
	add(BonusDuration::UNTIL_AFTER_ATTACK_SEQUENCE, "until the attack sequence ends");
	add(BonusDuration::STACK_ACTIVATION, "through its next creature activation");
	add(BonusDuration::UNTIL_NEXT_CREATURE_ACTIVATION, "until its next creature activation begins");
	std::string result;
	for(const auto & condition : conditions)
		result += (result.empty() ? "" : " or ") + condition;
	return result;
}
}
