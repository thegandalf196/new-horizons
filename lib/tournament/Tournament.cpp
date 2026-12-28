/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "Tournament.h"

#include <algorithm>
#include <stdexcept>

namespace tournament
{
namespace
{
bool knownFormat(size_t fights)
{
	return std::ranges::any_of(FORMATS, [fights](int32_t format) { return static_cast<size_t>(format) == fights; });
}

bool validSchedule(const std::vector<int32_t> & days)
{
	if(!knownFormat(days.size()) || days.front() < FIRST_POSSIBLE_DAY || days.back() > LAST_POSSIBLE_DAY)
		return false;
	return std::ranges::adjacent_find(days, std::greater_equal<>()) == days.end();
}
}

Request Request::withDefaults(int32_t fights)
{
	Request result;
	result.setFights(fights);
	return result;
}

void Request::setFights(int32_t fights)
{
	if(fights < 0 || !knownFormat(static_cast<size_t>(fights)))
		throw std::runtime_error("Unknown tournament format");
	const auto wanted = static_cast<size_t>(fights);
	if(days.size() > wanted)
		days.resize(wanted);
	while(days.size() < wanted)
		days.push_back((days.empty() ? 0 : days.back()) + DEFAULT_INTERVAL);
	// A late last fight may leave too little room for the added ones.
	setDay(0, days.front());
}

void Request::setDay(size_t fight, int32_t day)
{
	const auto index = static_cast<int32_t>(fight);
	const auto count = static_cast<int32_t>(days.size());
	days.at(fight) = std::clamp(day, FIRST_POSSIBLE_DAY + index, LAST_POSSIBLE_DAY - (count - 1 - index));
	for(size_t later = fight + 1; later < days.size(); ++later)
		days[later] = std::max(days[later], days[later - 1] + 1);
	for(size_t earlier = fight; earlier > 0; --earlier)
		days[earlier - 1] = std::min(days[earlier - 1], days[earlier] - 1);
	for(size_t position = 0; position < days.size(); ++position)
		days[position] = std::min(days[position], LAST_POSSIBLE_DAY - (count - 1 - static_cast<int32_t>(position)));
}

bool Request::valid() const
{
	return validSchedule(days) && (!rival || rival->isValidPlayer());
}

void Request::validate() const
{
	if(!valid())
		throw std::runtime_error("Invalid tournament request");
}

Match::Match(PlayerColor first, PlayerColor second, std::vector<int32_t> schedule, bool returns)
	: sides{first, second}
	, days(std::move(schedule))
	, heroReturns(returns)
{
	validate();
}

void Match::validate() const
{
	if(!sides[0].isValidPlayer() || !sides[1].isValidPlayer() || sides[0] == sides[1] || !validSchedule(days))
		throw std::runtime_error("Invalid tournament match");
	int32_t previous = 0;
	for(const auto & attempt : attempts)
	{
		if(attempt.day <= previous || (attempt.winner != PlayerColor::NEUTRAL && !isSide(attempt.winner)))
			throw std::runtime_error("Invalid tournament fight record");
		previous = attempt.day;
	}
	if(wins(sides[0]) > winsNeeded() || wins(sides[1]) > winsNeeded())
		throw std::runtime_error("Invalid tournament score");
}

PlayerColor Match::rivalOf(PlayerColor player) const
{
	if(!isSide(player))
		return PlayerColor::NEUTRAL;
	return player == sides[0] ? sides[1] : sides[0];
}

int32_t Match::wins(PlayerColor player) const
{
	return static_cast<int32_t>(std::ranges::count(attempts, player, &Attempt::winner));
}

std::optional<PlayerColor> Match::winner() const
{
	for(const auto & side : sides)
		if(side.isValidPlayer() && wins(side) >= winsNeeded())
			return side;
	return std::nullopt;
}

std::optional<size_t> Match::nextFight() const
{
	if(winner())
		return std::nullopt;
	const auto decided = static_cast<size_t>(wins(sides[0]) + wins(sides[1]));
	return decided < days.size() ? std::optional(decided) : std::nullopt;
}

std::optional<int32_t> Match::nextFightDay() const
{
	const auto fight = nextFight();
	if(!fight)
		return std::nullopt;
	return attempts.empty() ? days[*fight] : std::max(days[*fight], attempts.back().day + 1);
}

std::optional<int32_t> Match::daysUntilNextFight(int32_t today) const
{
	const auto day = nextFightDay();
	return day ? std::optional(std::max(0, *day - today)) : std::nullopt;
}

bool Match::fightDue(int32_t today) const
{
	const auto day = nextFightDay();
	return day && today >= *day;
}

PlayerColor Match::attacker() const
{
	return sides[nextFight().value_or(0) % 2];
}

void Match::record(const Attempt & attempt)
{
	if(!fightDue(attempt.day) || (attempt.winner != PlayerColor::NEUTRAL && !isSide(attempt.winner)))
		throw std::runtime_error("Tournament fight result does not match the schedule");
	attempts.push_back(attempt);
}
}
