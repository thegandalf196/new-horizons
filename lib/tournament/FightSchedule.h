/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "Tournament.h"

#include <array>
#include <optional>
#include <vector>

namespace tournament
{
/// Days between two fights that a lobby screen offers: 1, 2 and 3 weeks, and 1 month.
constexpr std::array<int32_t, 4> OFFERED_INTERVALS{7, 14, 21, 28};
/// Latest day a lobby screen offers: the end of the seventh month.
constexpr int32_t LAST_OFFERED_DAY = 196;
static_assert(FIRST_POSSIBLE_DAY + OFFERED_INTERVALS.back() * (FORMATS.back() - 1) <= LAST_OFFERED_DAY,
	"the longest format needs room for the longest interval");

/// How a lobby screen edits the days of the fights: the first day and a regular interval, or each day on its own.
/// Only the days are kept in the Request, so the interval of an existing schedule is read from its days.
class DLL_LINKAGE FightSchedule
{
	Request request;
	/// Absent: every day is chosen on its own.
	std::optional<int32_t> interval;

	void fillFromFirst(int32_t first);

public:
	explicit FightSchedule(Request initial);

	const Request & getRequest() const { return request; }
	std::optional<int32_t> getInterval() const { return interval; }

	/// The offered intervals, then the choice of single days.
	static std::vector<std::optional<int32_t>> choices();
	/// Latest day the given fight can be moved to.
	int32_t latestDay(size_t fight) const;

	/// Fills the later days from the first, which moves forward when the last fight would come too late.
	/// Without an interval the days stay as they are. Throws on an interval that is not offered.
	void setInterval(std::optional<int32_t> chosen);
	/// With an interval only the first fight can be moved, and the others follow it.
	void setDay(size_t fight, int32_t day);
	/// Keeps the interval; the first day moves forward when the added fights would come too late.
	void setFights(int32_t fights);
	void setRival(PlayerColor rival) { request.rival = rival; }
	void setHeroReturns(bool returns) { request.heroReturns = returns; }

	bool operator==(const FightSchedule & other) const = default;
};
}
