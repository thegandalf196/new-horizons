/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "../constants/EntityIdentifiers.h"
#include "../serializer/ESerializationVersion.h"

#include <array>
#include <cstdint>
#include <optional>
#include <stdexcept>
#include <vector>

/// Tournament mode: one hero per side and a best-of series of scheduled fights, set before the match.
/// Everything here is a pure rule. The server runs the fights (TournamentProcessor), and the interface
/// and the AI read the schedule and the score through IGameInfoCallback::getTournament().
namespace tournament
{
/// Offered formats: best of 3, 5 or 7.
constexpr std::array<int32_t, 3> FORMATS{3, 5, 7};
constexpr int32_t FIRST_POSSIBLE_DAY = 2;
constexpr int32_t LAST_POSSIBLE_DAY = 999;
/// Default schedule: the last day of every second week.
constexpr int32_t DEFAULT_INTERVAL = 14;

/// The return of beaten heroes, unknown to the first tournaments: those keep the rule they began with.
template <typename Handler> void serializeHeroReturns(Handler & h, bool & heroReturns)
{
	if(h.hasFeature(ESerializationVersion::NEW_HORIZONS_TOURNAMENT_RETURN))
		h & heroReturns;
	else if(h.saving && heroReturns)
		throw std::runtime_error("Cannot write the return of beaten tournament heroes to an older format");
	else if(!h.saving)
		heroReturns = false;
}

/// What the player asks for before the match.
struct DLL_LINKAGE Request
{
	/// Day of each fight; their number is the format.
	std::vector<int32_t> days;
	/// Seat of the rival. Absent: the first other seat.
	std::optional<PlayerColor> rival;
	/// A hero beaten by neutral troops reappears in the nearest town of its side, without its army.
	bool heroReturns = true;

	static Request withDefaults(int32_t fights = FORMATS.front());
	int32_t fights() const { return static_cast<int32_t>(days.size()); }
	/// Keeps the days already chosen and continues them at the default interval.
	void setFights(int32_t fights);
	/// Moves one fight; the later ones move only as far as they must to stay in order.
	void setDay(size_t fight, int32_t day);
	bool valid() const;
	/// Throws on an unknown format or a schedule out of order.
	void validate() const;

	bool operator==(const Request & other) const = default;

	template <typename Handler> void serialize(Handler & h)
	{
		h & days;
		h & rival;
		serializeHeroReturns(h, heroReturns);
		if(!h.saving)
			validate();
	}
};

/// One fight that took place. A draw has no valid winner and is fought again.
struct DLL_LINKAGE Attempt
{
	int32_t day = 0;
	PlayerColor winner = PlayerColor::NEUTRAL;

	bool operator==(const Attempt & other) const = default;

	template <typename Handler> void serialize(Handler & h)
	{
		h & day;
		h & winner;
	}
};

/// The match in progress.
class DLL_LINKAGE Match
{
	/// The player's side first; it attacks in the first fight.
	std::array<PlayerColor, 2> sides{PlayerColor::NEUTRAL, PlayerColor::NEUTRAL};
	std::vector<int32_t> days;
	std::vector<Attempt> attempts;
	bool heroReturns = true;

	void validate() const;

public:
	Match() = default;
	Match(PlayerColor first, PlayerColor second, std::vector<int32_t> days, bool heroReturns = true);

	const std::array<PlayerColor, 2> & getSides() const { return sides; }
	/// Day of each fight as set before the match.
	const std::vector<int32_t> & getDays() const { return days; }
	const std::vector<Attempt> & getAttempts() const { return attempts; }

	/// Whether a hero beaten by neutral troops returns to a town instead of losing the match.
	bool heroesReturn() const { return heroReturns; }

	bool isSide(PlayerColor player) const { return player == sides[0] || player == sides[1]; }
	PlayerColor rivalOf(PlayerColor player) const;
	int32_t wins(PlayerColor player) const;
	int32_t winsNeeded() const { return static_cast<int32_t>(days.size()) / 2 + 1; }
	/// The side that reached the majority.
	std::optional<PlayerColor> winner() const;

	/// Index of the next fight, counted from 0; absent once the match is decided.
	std::optional<size_t> nextFight() const;
	/// Morning of the next fight. A drawn fight is fought again the next morning.
	std::optional<int32_t> nextFightDay() const;
	/// Whole days from the given day to the next fight; 0 on its morning.
	std::optional<int32_t> daysUntilNextFight(int32_t today) const;
	bool fightDue(int32_t today) const;
	/// The attacker alternates from fight to fight; a repeated fight keeps its sides.
	PlayerColor attacker() const;

	void record(const Attempt & attempt);

	bool operator==(const Match & other) const = default;

	template <typename Handler> void serialize(Handler & h)
	{
		h & sides;
		h & days;
		h & attempts;
		serializeHeroReturns(h, heroReturns);
		if(!h.saving)
			validate();
	}
};
}
