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

constexpr int LONGEST_TIMER = 24 * 60 * 60 * 1000; // what the timer fields accept

int readTimer(const JsonNode & node)
{
	if(!node.isNumber())
		return 0;
	const double value = node.Float();
	return value >= 0 && value <= LONGEST_TIMER ? static_cast<int>(value) : 0;
}

const char * companyKey(Company company)
{
	return company == Company::ALONE ? "singlePlayer" : "multiPlayer";
}

JsonNode extraOptionsNode(const Values & values)
{
	JsonNode node;
	node["cheatsAllowed"].Bool() = values.cheatsAllowed;
	node["unlimitedReplay"].Bool() = values.unlimitedReplay;
	node["recordGame"].Bool() = values.recordGame;
	return node;
}

bool isEnabled(const JsonNode & stored)
{
	return stored.isStruct() && stored["enabled"].isBool() && stored["enabled"].Bool();
}

/// Reads the older record, whose cheats were noted the other way round for one person.
Values rememberedExtraOptions(const JsonNode & node, Company company)
{
	Values values = builtIn(company);
	if(company == Company::ALONE)
		values.cheatsAllowed = !readSwitch(node["cheatsNotAllowed"], !values.cheatsAllowed);
	else
		values.cheatsAllowed = readSwitch(node["cheatsAllowed"], values.cheatsAllowed);
	values.unlimitedReplay = readSwitch(node["unlimitedReplay"], values.unlimitedReplay);
	values.recordGame = readSwitch(node["recordGame"], values.recordGame);
	return values;
}
}

Values builtIn(Company company)
{
	Values values;
	values.cheatsAllowed = company == Company::ALONE;
	return values;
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
	values.cheatsAllowed = info.cheatsAllowed;
	values.unlimitedReplay = info.unlimitedReplay;
	values.recordGame = info.recordGame;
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
	info.cheatsAllowed = values.cheatsAllowed;
	info.unlimitedReplay = values.unlimitedReplay;
	info.recordGame = values.recordGame;
}

void restoreBuiltIn(ExtraOptionsInfo & info, Company company)
{
	info.leadershipMode.reset();
	info.neutralArmySizePercent.reset();
	info.recruitmentGrowthPercent.reset();
	info.governors.reset();
	info.daysMarch.reset();
	info.caravans.reset();
	info.fogOfWar.reset();
	apply(builtIn(company), info);
}

bool isBuiltIn(const ExtraOptionsInfo & info, Company company)
{
	return capture(info) == builtIn(company);
}

std::optional<Values> read(const JsonNode & stored, Company company)
{
	if(!isEnabled(stored))
		return std::nullopt;
	const Values fallback = builtIn(company);
	Values values = fallback;
	values.leadershipMode = readLeadershipMode(stored["leadershipMode"]);
	values.neutralArmySizePercent = readNeutralArmySize(stored["neutralArmySizePercent"]);
	values.recruitmentGrowthPercent = readRecruitmentGrowth(stored["recruitmentGrowthPercent"]);
	values.governors = readSwitch(stored["governors"], fallback.governors);
	values.daysMarch = readSwitch(stored["daysMarch"], fallback.daysMarch);
	values.caravans = readSwitch(stored["caravans"], fallback.caravans);
	values.fogOfWar = readSwitch(stored["fogOfWar"], fallback.fogOfWar);
	const JsonNode & extra = stored["extraOptions"][companyKey(company)];
	values.cheatsAllowed = readSwitch(extra["cheatsAllowed"], fallback.cheatsAllowed);
	values.unlimitedReplay = readSwitch(extra["unlimitedReplay"], fallback.unlimitedReplay);
	values.recordGame = readSwitch(extra["recordGame"], fallback.recordGame);
	return values;
}

std::optional<TurnTimerInfo> readTimers(const JsonNode & stored)
{
	if(!isEnabled(stored))
		return std::nullopt;
	const JsonNode & node = stored["turnTimers"];
	TurnTimerInfo timers;
	timers.baseTimer = readTimer(node["base"]);
	timers.turnTimer = readTimer(node["turn"]);
	timers.battleTimer = readTimer(node["battle"]);
	timers.unitTimer = readTimer(node["unit"]);
	timers.accumulatingTurnTimer = readSwitch(node["accumulatingTurn"], false);
	timers.accumulatingUnitTimer = readSwitch(node["accumulatingUnit"], false);
	return timers;
}

JsonNode write(const Values & values, Company company, const JsonNode & previous)
{
	JsonNode node;
	for(const auto * kept : {"extraOptions", "turnTimers"})
		if(previous[kept].isStruct())
			node[kept] = previous[kept];
	node["extraOptions"][companyKey(company)] = extraOptionsNode(values);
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

JsonNode writeTimers(const TurnTimerInfo & timers, const JsonNode & previous)
{
	JsonNode node = previous;
	JsonNode & stored = node["turnTimers"];
	stored["base"].Integer() = timers.baseTimer;
	stored["turn"].Integer() = timers.turnTimer;
	stored["battle"].Integer() = timers.battleTimer;
	stored["unit"].Integer() = timers.unitTimer;
	stored["accumulatingTurn"].Bool() = timers.accumulatingTurnTimer;
	stored["accumulatingUnit"].Bool() = timers.accumulatingUnitTimer;
	return node;
}

JsonNode cleared()
{
	JsonNode node = write(Values(), Company::ALONE, JsonNode());
	node.Struct().erase("extraOptions");
	node["enabled"].Bool() = false;
	return node;
}

std::optional<JsonNode> withRememberedExtraOptions(const JsonNode & stored, const JsonNode & remembered)
{
	std::optional<JsonNode> result;
	for(const auto company : {Company::ALONE, Company::OTHER_PEOPLE})
	{
		const auto values = rememberedExtraOptions(remembered[companyKey(company)], company);
		// What the player already keeps in the new place is the newer choice.
		if(values == builtIn(company) || (isEnabled(stored) && stored["extraOptions"][companyKey(company)].isStruct()))
			continue;
		if(!result)
			result = isEnabled(stored) ? stored : write(Values(), Company::ALONE, JsonNode());
		(*result)["extraOptions"][companyKey(company)] = extraOptionsNode(values);
	}
	return result;
}

LobbySession::Step LobbySession::update(const ExtraOptionsInfo & current, const std::optional<Values> & stored)
{
	Step step;
	const Values now = capture(current);
	if(!applied)
	{
		applied = true;
		ExtraOptionsInfo request = current;
		request.tournament = match;
		if(stored && *stored != now)
		{
			apply(*stored, request);
			beforeRequest = now;
		}
		if(request != current)
			step.request = request;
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

TimerSession::Step TimerSession::update(const TurnTimerInfo & current, const std::optional<TurnTimerInfo> & stored)
{
	Step step;
	if(!applied)
	{
		applied = true;
		if(stored && !(*stored == current))
		{
			step.request = stored;
			beforeRequest = current;
		}
		return step;
	}
	if(beforeRequest)
	{
		if(current == *beforeRequest)
			return step;
		beforeRequest.reset();
	}
	if(stored && !(*stored == current))
		step.store = current;
	return step;
}
}
