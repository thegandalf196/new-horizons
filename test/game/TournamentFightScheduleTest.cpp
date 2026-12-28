/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"

#include "../../lib/tournament/FightSchedule.h"

using tournament::FightSchedule;
using tournament::Request;

namespace
{
using Days = std::vector<int32_t>;

FightSchedule scheduleOf(Days days)
{
	Request request;
	request.days = std::move(days);
	return FightSchedule(request);
}

const Days & daysOf(const FightSchedule & schedule)
{
	return schedule.getRequest().days;
}
}

TEST(TournamentFightSchedule, TheDefaultIsEveryTwoWeeksFromDayFourteen)
{
	const FightSchedule schedule(Request::withDefaults());
	EXPECT_EQ(schedule.getInterval(), 14);
	EXPECT_EQ(daysOf(schedule), (Days{14, 28, 42}));
}

TEST(TournamentFightSchedule, TheIntervalIsReadFromTheDays)
{
	EXPECT_EQ(scheduleOf({5, 12, 19}).getInterval(), 7);
	EXPECT_EQ(scheduleOf({5, 33, 61}).getInterval(), 28);
	EXPECT_FALSE(scheduleOf({5, 12, 20}).getInterval());
	EXPECT_FALSE(scheduleOf({5, 10, 15}).getInterval()) << "regular, but not an offered interval";
	EXPECT_FALSE(scheduleOf({190, 197, 204}).getInterval()) << "later than the window offers";
	EXPECT_THROW(scheduleOf({5, 5, 5}), std::runtime_error);
}

TEST(TournamentFightSchedule, AnIntervalFillsTheLaterDaysFromTheFirst)
{
	auto schedule = scheduleOf({10, 11, 30});
	schedule.setInterval(21);
	EXPECT_EQ(daysOf(schedule), (Days{10, 31, 52}));
	schedule.setInterval(28);
	EXPECT_EQ(daysOf(schedule), (Days{10, 38, 66}));
	EXPECT_THROW(schedule.setInterval(10), std::runtime_error);
	EXPECT_EQ(schedule.getInterval(), 28);
}

TEST(TournamentFightSchedule, TheOtherFightsFollowTheFirst)
{
	FightSchedule schedule(Request::withDefaults());
	schedule.setDay(0, 20);
	EXPECT_EQ(daysOf(schedule), (Days{20, 34, 48}));
	schedule.setDay(0, 1);
	EXPECT_EQ(daysOf(schedule), (Days{2, 16, 30}));
	schedule.setDay(0, 500);
	EXPECT_EQ(daysOf(schedule), (Days{168, 182, 196}));
	EXPECT_THROW(schedule.setDay(1, 50), std::logic_error);
}

TEST(TournamentFightSchedule, CustomKeepsTheDaysAndMovesEachOnItsOwn)
{
	FightSchedule schedule(Request::withDefaults());
	schedule.setInterval(std::nullopt);
	EXPECT_EQ(daysOf(schedule), (Days{14, 28, 42}));
	schedule.setDay(1, 30);
	EXPECT_EQ(daysOf(schedule), (Days{14, 30, 42}));
	schedule.setDay(0, 500);
	EXPECT_EQ(daysOf(schedule), (Days{194, 195, 196}));
	schedule.setFights(7);
	EXPECT_EQ(daysOf(schedule), (Days{190, 191, 192, 193, 194, 195, 196}));
	EXPECT_FALSE(schedule.getInterval());
}

TEST(TournamentFightSchedule, OneMonthFitsABestOfSeven)
{
	FightSchedule schedule(Request::withDefaults());
	EXPECT_EQ(FightSchedule::choices(), (std::vector<std::optional<int32_t>>{7, 14, 21, 28, std::nullopt}));
	schedule.setInterval(28);
	EXPECT_EQ(schedule.latestDay(0), 140);
	schedule.setFights(5);
	EXPECT_EQ(schedule.latestDay(0), 84);
	schedule.setDay(0, 84);
	EXPECT_EQ(daysOf(schedule), (Days{84, 112, 140, 168, 196}));

	schedule.setFights(7);
	EXPECT_EQ(schedule.getInterval(), 28);
	EXPECT_EQ(schedule.latestDay(0), 28);
	EXPECT_EQ(daysOf(schedule), (Days{28, 56, 84, 112, 140, 168, 196})) << "the first fight moves forward to make room";
	schedule.setFights(3);
	EXPECT_EQ(daysOf(schedule), (Days{28, 56, 84}));
}

TEST(TournamentFightSchedule, EveryChoiceGivesAValidSchedule)
{
	for(const auto fights : tournament::FORMATS)
	{
		for(const int first : {2, 14, 100, 196})
		{
			FightSchedule start(Request::withDefaults(fights));
			start.setRival(PlayerColor(3));
			start.setDay(0, first);
			for(const auto & choice : FightSchedule::choices())
			{
				auto schedule = start;
				schedule.setInterval(choice);
				EXPECT_TRUE(schedule.getRequest().valid());
				EXPECT_LE(daysOf(schedule).back(), tournament::LAST_OFFERED_DAY);
				EXPECT_EQ(schedule.getRequest().rival, PlayerColor(3));
				if(choice)
				{
					EXPECT_EQ(FightSchedule(schedule.getRequest()), schedule) << "opening the window again shows the same interval";
				}
			}
		}
	}
}
