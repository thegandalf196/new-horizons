/* Part of New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "../../lib/constants/EntityIdentifiers.h"
#include "../../lib/battle/HeroCommand.h"
#include "../../lib/battle/BattleSide.h"

#include <chrono>
#include <map>
#include <string>
#include <vector>

class BattleAction;

namespace horizonsCombat
{
/// Debug record of one controller's battle: how far every known spell and every Order
/// got towards being used, and how long each decision took. Written once, when the
/// battle is over, and only if debug logging is on.
class DecisionCensus
{
public:
	/// How far an option got at one prompt. Each step includes the ones before it.
	enum Stage
	{
		KNOWN, ///< the hero has it
		LEGAL, ///< the rules allow it now, mana included
		GENERATED, ///< the controller scored at least one use
		WORTHWHILE, ///< a use scored above doing nothing
		CHOSEN,
		STAGES
	};

	DecisionCensus();
	~DecisionCensus();
	DecisionCensus(const DecisionCensus &) = delete;
	DecisionCensus & operator=(const DecisionCensus &) = delete;

	bool enabled() const { return active; }
	void begin(const BattleID & battle, BattleSide side);
	void openHeroPrompt();
	void reached(const std::string & option, Stage stage);
	/// Counts as generated, and as worthwhile when the value is positive.
	void scored(const BattleAction & action, double value);
	void closeHeroPrompt(const BattleAction * chosen);
	/// Ends the timing of the decision opened by begin.
	void submitted();

	static std::string nameOf(const BattleAction & action);

private:
	struct Prompt
	{
		Stage stage = KNOWN;
		double value = 0;
	};
	struct Row
	{
		int reached[STAGES] = {};
		double bestValue = 0;
		/// Best value over the value of what was chosen instead.
		double bestShare = 0;
	};
	bool active;
	bool timing = false;
	std::string battle;
	std::chrono::steady_clock::time_point started;
	std::vector<int64_t> decisionMicroseconds;
	std::map<std::string, Prompt> prompt;
	std::map<std::string, Row> rows;
};
}
