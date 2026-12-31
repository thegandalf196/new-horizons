/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "FightSchedule.h"

#include <algorithm>
#include <stdexcept>

namespace tournament
{
namespace
{
bool offered(int32_t interval)
{
	return std::ranges::find(OFFERED_INTERVALS, interval) != OFFERED_INTERVALS.end();
}
}

FightSchedule::FightSchedule(Request initial)
	: request(std::move(initial))
{
	request.validate();
	const auto & days = request.days;
	const auto gap = days[1] - days[0];
	const auto irregular = std::ranges::adjacent_find(days, [gap](int32_t earlier, int32_t later) { return later - earlier != gap; });
	if(irregular == days.end() && days.back() <= LAST_OFFERED_DAY && offered(gap))
		interval = gap;
}

std::vector<std::optional<int32_t>> FightSchedule::choices()
{
	std::vector<std::optional<int32_t>> result(OFFERED_INTERVALS.begin(), OFFERED_INTERVALS.end());
	result.emplace_back(std::nullopt);
	return result;
}

int32_t FightSchedule::latestDay(size_t fight) const
{
	const auto fightsAfter = request.fights() - 1 - static_cast<int32_t>(fight);
	return LAST_OFFERED_DAY - fightsAfter * interval.value_or(1);
}

void FightSchedule::fillFromFirst(int32_t first)
{
	auto day = std::clamp(first, FIRST_POSSIBLE_DAY, latestDay(0));
	for(auto & fightDay : request.days)
	{
		fightDay = day;
		day += *interval;
	}
}

void FightSchedule::setInterval(std::optional<int32_t> chosen)
{
	if(chosen && !offered(*chosen))
		throw std::runtime_error("Unknown tournament interval");
	interval = chosen;
	if(interval)
		fillFromFirst(request.days.front());
}

void FightSchedule::setDay(size_t fight, int32_t day)
{
	if(!interval)
		request.setDay(fight, std::min(day, latestDay(fight)));
	else if(fight == 0)
		fillFromFirst(day);
	else
		throw std::logic_error("Only the first fight of a regular schedule can be moved");
}

void FightSchedule::setFights(int32_t fights)
{
	const bool longer = fights > request.fights();
	request.setFights(fights);
	if(!interval)
	{
		// The added fights may pass the last offered day.
		for(size_t fight = 0; longer && fight < request.days.size(); ++fight)
			request.days[fight] = std::min(request.days[fight], latestDay(fight));
		return;
	}
	fillFromFirst(request.days.front());
}
}
