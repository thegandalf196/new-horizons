/*
 * NewHorizonsLobbyDefaults.cpp, part of VCMI / New Horizons
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#include "StdInc.h"
#include "NewHorizonsLobbyDefaults.h"

#include "../../lib/json/JsonNode.h"

namespace newHorizonsLobbyDefaults
{
namespace
{
constexpr int NEUTRAL_ARMY_MIN = 1;
constexpr int NEUTRAL_ARMY_MAX = 100;

LeadershipMode readLeadershipMode(const JsonNode & node)
{
	if(node.isString())
	{
		for(const auto mode : {LeadershipMode::NO, LeadershipMode::SOFT, LeadershipMode::HARD})
			if(node.String() == leadershipModes::key(mode))
				return mode;
	}
	return Values().leadershipMode;
}

int readNeutralArmySize(const JsonNode & node)
{
	if(!node.isNumber())
		return Values().neutralArmySizePercent;
	// Reject fractions and values outside the slider before any integer conversion.
	const double value = node.Float();
	if(!(value >= NEUTRAL_ARMY_MIN && value <= NEUTRAL_ARMY_MAX) || value != std::floor(value))
		return Values().neutralArmySizePercent;
	return static_cast<int>(value);
}

std::optional<int32_t> readRecruitmentGrowth(const JsonNode & node)
{
	if(node.isNumber())
		for(const auto percent : ExtraOptionsInfo::RECRUITMENT_GROWTH_CHOICES)
			if(node.Float() == percent)
				return percent;
	return std::nullopt;
}

bool readSwitch(const JsonNode & node, bool builtIn)
{
	return node.isBool() ? node.Bool() : builtIn;
}
}

Values capture(const ExtraOptionsInfo & info)
{
	Values values;
	values.leadershipMode = info.requestedLeadershipMode();
	const int percent = info.neutralArmySizePercent.value_or(NEUTRAL_ARMY_MAP_DEFAULT);
	if(percent >= NEUTRAL_ARMY_MIN && percent <= NEUTRAL_ARMY_MAX)
		values.neutralArmySizePercent = percent;
	values.recruitmentGrowthPercent = info.recruitmentGrowthPercent;
	values.governors = info.governors.value_or(true);
	values.daysMarch = info.requestedDaysMarch();
	values.caravans = info.requestedCaravans();
	values.fogOfWar = info.requestedFogOfWar();
	return values;
}

void apply(const Values & values, ExtraOptionsInfo & info)
{
	const Values current = capture(info);
	if(values.leadershipMode != current.leadershipMode)
		info.leadershipMode = values.leadershipMode;
	if(values.neutralArmySizePercent != current.neutralArmySizePercent)
	{
		if(values.neutralArmySizePercent >= NEUTRAL_ARMY_MIN && values.neutralArmySizePercent <= NEUTRAL_ARMY_MAX)
			info.neutralArmySizePercent = values.neutralArmySizePercent;
		else
			info.neutralArmySizePercent.reset();
	}
	if(values.recruitmentGrowthPercent != current.recruitmentGrowthPercent)
		info.recruitmentGrowthPercent = values.recruitmentGrowthPercent;
	if(values.governors != current.governors)
		info.governors = values.governors;
	if(values.daysMarch != current.daysMarch)
		info.daysMarch = values.daysMarch;
	if(values.caravans != current.caravans)
		info.caravans = values.caravans;
	if(values.fogOfWar != current.fogOfWar)
		info.fogOfWar = values.fogOfWar;
}

void restoreBuiltIn(ExtraOptionsInfo & info)
{
	info.leadershipMode.reset();
	info.neutralArmySizePercent.reset();
	info.recruitmentGrowthPercent.reset();
	info.governors.reset();
	info.daysMarch.reset();
	info.caravans.reset();
	info.fogOfWar.reset();
	info.tournament.reset();
}

bool isBuiltIn(const ExtraOptionsInfo & info)
{
	// A tournament is chosen for one match and never stored as a default.
	return !info.tournament && capture(info) == Values();
}

std::optional<Values> read(const JsonNode & stored)
{
	if(!stored.isStruct() || !stored["enabled"].isBool() || !stored["enabled"].Bool())
		return std::nullopt;
	const Values builtIn{};
	Values values;
	values.leadershipMode = readLeadershipMode(stored["leadershipMode"]);
	values.neutralArmySizePercent = readNeutralArmySize(stored["neutralArmySizePercent"]);
	values.recruitmentGrowthPercent = readRecruitmentGrowth(stored["recruitmentGrowthPercent"]);
	values.governors = readSwitch(stored["governors"], builtIn.governors);
	values.daysMarch = readSwitch(stored["daysMarch"], builtIn.daysMarch);
	values.caravans = readSwitch(stored["caravans"], builtIn.caravans);
	values.fogOfWar = readSwitch(stored["fogOfWar"], builtIn.fogOfWar);
	return values;
}

JsonNode write(const Values & values)
{
	JsonNode node;
	node["enabled"].Bool() = true;
	node["leadershipMode"].String() = leadershipModes::key(values.leadershipMode);
	node["neutralArmySizePercent"].Integer() = values.neutralArmySizePercent;
	node["recruitmentGrowthPercent"].Integer() = values.recruitmentGrowthPercent.value_or(0);
	node["governors"].Bool() = values.governors;
	node["daysMarch"].Bool() = values.daysMarch;
	node["caravans"].Bool() = values.caravans;
	node["fogOfWar"].Bool() = values.fogOfWar;
	return node;
}

JsonNode cleared()
{
	JsonNode node = write(Values());
	node["enabled"].Bool() = false;
	return node;
}

LobbySession::Step LobbySession::update(const ExtraOptionsInfo & current, const std::optional<Values> & stored)
{
	Step step;
	const Values now = capture(current);
	if(!applied)
	{
		applied = true;
		if(stored && *stored != now)
		{
			ExtraOptionsInfo request = current;
			apply(*stored, request);
			step.request = request;
			beforeRequest = now;
		}
		return step;
	}
	if(beforeRequest)
	{
		// Storing now would replace the player's default with the options it is about to replace.
		if(now == *beforeRequest)
			return step;
		beforeRequest.reset();
	}
	if(stored && *stored != now)
		step.store = now;
	return step;
}
}
