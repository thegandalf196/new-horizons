/* Part of New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "DecisionCensus.h"
#include "../../lib/battle/BattleAction.h"
#include "../../lib/spells/CSpell.h"

namespace horizonsCombat
{
DecisionCensus::DecisionCensus()
	: active(logAi->isDebugEnabled())
{
}

DecisionCensus::~DecisionCensus()
{
	if(!active || battle.empty())
		return;
	for(const auto & [option, row] : rows)
		logAi->debug("HorizonsBattleAI option %s %s known=%d legal=%d generated=%d worthwhile=%d chosen=%d value=%.0f share=%.3f",
			battle, option, row.reached[KNOWN], row.reached[LEGAL], row.reached[GENERATED], row.reached[WORTHWHILE], row.reached[CHOSEN],
			row.bestValue, row.bestShare);
	std::string times;
	for(const auto microseconds : decisionMicroseconds)
		times += ' ' + std::to_string(microseconds);
	logAi->debug("HorizonsBattleAI decision times %s us:%s", battle, times);
}

void DecisionCensus::begin(const BattleID & battleID, BattleSide side)
{
	if(!active)
		return;
	if(battle.empty())
		battle = "battle=" + std::to_string(battleID.getNum()) + " side=" + std::to_string(static_cast<int>(side));
	started = std::chrono::steady_clock::now();
	timing = true;
}

void DecisionCensus::submitted()
{
	if(!timing)
		return;
	timing = false;
	decisionMicroseconds.push_back(std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - started).count());
}

void DecisionCensus::openHeroPrompt()
{
	prompt.clear();
}

void DecisionCensus::reached(const std::string & option, Stage stage)
{
	if(!active)
		return;
	auto & entry = prompt[option];
	entry.stage = std::max(entry.stage, stage);
}

void DecisionCensus::scored(const BattleAction & action, double value)
{
	if(!active)
		return;
	const auto option = nameOf(action);
	reached(option, value > 0 ? WORTHWHILE : GENERATED);
	auto & entry = prompt[option];
	entry.value = std::max(entry.value, value);
}

void DecisionCensus::closeHeroPrompt(const BattleAction * chosen)
{
	if(!active)
		return;
	const auto winner = chosen ? nameOf(*chosen) : std::string();
	if(chosen)
		prompt[winner].stage = CHOSEN;
	const double winning = chosen ? prompt[winner].value : 0;
	for(const auto & [option, entry] : prompt)
	{
		auto & row = rows[option];
		for(int stage = KNOWN; stage <= entry.stage; ++stage)
			++row.reached[stage];
		row.bestValue = std::max(row.bestValue, entry.value);
		if(winning > 0)
			row.bestShare = std::max(row.bestShare, entry.value / winning);
	}
	prompt.clear();
}

std::string DecisionCensus::nameOf(const BattleAction & action)
{
	if(action.actionType == EActionType::HERO_COMMAND)
		return "order:" + std::string(heroCommands::key(action.command));
	return action.spell.hasValue() ? action.spell.toSpell()->getJsonKey() : std::string("none");
}
}
