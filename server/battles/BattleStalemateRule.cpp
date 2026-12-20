/*
 * BattleStalemateRule.cpp, part of VCMI / New Horizons
 * License: GNU General Public License v2.0 or later; see license.txt
 */
#include "StdInc.h"
#include "BattleStalemateRule.h"

#include "../CGameHandler.h"
#include "../../lib/battle/BattleStalemate.h"
#include "../../lib/battle/CBattleInfoCallback.h"
#include "../../lib/battle/IBattleState.h"
#include "../../lib/networkPacks/PacksForClientBattle.h"
#include "../../lib/texts/MetaString.h"

namespace battleStalemateRule
{
namespace
{
void publish(CGameHandler & handler, const CBattleInfoCallback & battle, const battleStalemate::State & state)
{
	if(state == battle.getBattle()->getStalemateState())
		return;
	BattleStalemateStateChanged changed;
	changed.battleID = battle.getBattle()->getBattleID();
	changed.state = state;
	handler.sendAndApply(changed);
}

void logLine(CGameHandler & handler, const CBattleInfoCallback & battle, const std::string & text,
	std::initializer_list<int32_t> numbers)
{
	BattleLogMessage message;
	message.battleID = battle.getBattle()->getBattleID();
	MetaString line;
	line.appendRawString(text);
	for(const auto number : numbers)
		line.replaceNumber(number);
	message.lines.push_back(std::move(line));
	handler.sendAndApply(message);
}
}

void begin(CGameHandler & handler, const CBattleInfoCallback & battle)
{
	publish(handler, battle, battleStalemate::begin(battleStalemate::observe(battle)));
}

std::optional<EBattleResult> afterFullRound(CGameHandler & handler, const CBattleInfoCallback & battle)
{
	const auto next = battleStalemate::afterRound(battle.getBattle()->getStalemateState(), battleStalemate::observe(battle));
	publish(handler, battle, next);
	if(battleStalemate::warns(next))
		logLine(handler, battle, "No stack has fallen and no army has weakened for %d rounds. "
			"After %d more such rounds the attacker withdraws.", {next.stalledRounds, battleStalemate::roundsLeft(next)});
	if(!battleStalemate::expired(next))
		return std::nullopt;
	logLine(handler, battle, "The battle has stalled for %d rounds. The attacker withdraws.", {next.stalledRounds});
	// The forced end applies even when the attacker could not retreat voluntarily.
	return battle.battleGetFightingHero(BattleSide::ATTACKER) ? EBattleResult::ESCAPE : EBattleResult::NORMAL;
}
}
