/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "TournamentProcessor.h"
#include "TurnOrderProcessor.h"

#include "../CGameHandler.h"
#include "../IGameServer.h"
#include "../battles/BattleProcessor.h"
#include "../queries/CQuery.h"
#include "../queries/QueriesProcessor.h"

#include "../../lib/CPlayerState.h"
#include "../../lib/battle/BattleInfo.h"
#include "../../lib/battle/BattleLayout.h"
#include "../../lib/gameState/CGameState.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/networkPacks/PacksForClient.h"
#include "../../lib/networkPacks/PacksForClientBattle.h"
#include "../../lib/tournament/Tournament.h"

namespace
{
/// Shows the announcement as soon as the player can see it, and starts the fight when it is closed.
class AnnouncementQuery final : public CDialogQuery
{
	BlockingDialog dialog;
	std::function<void()> start;
	bool shown = false;

	void showWhenReady()
	{
		if(shown || !gh->uiReadyForDialogs.contains(dialog.player))
			return;
		shown = true;
		gh->sendAndApply(dialog);
	}

public:
	AnnouncementQuery(CGameHandler * handler, BlockingDialog announcement, std::function<void()> onClosed)
		: CDialogQuery(handler, QueryType::Generic)
		, dialog(std::move(announcement))
		, start(std::move(onClosed))
	{
		dialog.queryID = queryID;
		addPlayer(dialog.player);
	}

	bool isValidReply(std::optional<int32_t> reply) const override { return shown && reply.has_value(); }
	void onAdded(PlayerColor) override { showWhenReady(); }
	void onExposure(QueryPtr) override { showWhenReady(); }
	void onRemoval(PlayerColor) override { start(); }
};

void appendScore(MetaString & text, const tournament::Match & match, PlayerColor player)
{
	text.appendTextID("vcmi.tournament.score");
	text.replaceNumber(match.wins(player));
	text.replaceNumber(match.wins(match.rivalOf(player)));
}

void addPortraits(std::vector<Component> & components, const CGHeroInstance * left, const CGHeroInstance * right)
{
	for(const auto * hero : {left, right})
		if(hero)
			components.emplace_back(ComponentType::HERO_PORTRAIT, hero->getHeroTypeID());
}
}

TournamentProcessor::TournamentProcessor(CGameHandler & gameHandler)
	: gameHandler(gameHandler)
{
}

const CGHeroInstance * TournamentProcessor::heroOf(PlayerColor side) const
{
	const auto * state = gameHandler.gameInfo().getPlayerState(side, false);
	if(!state || state->status != EPlayerStatus::INGAME)
		return nullptr;
	const auto heroes = state->getHeroes();
	return heroes.empty() ? nullptr : heroes.front();
}

std::optional<PlayerColor> TournamentProcessor::humanSide() const
{
	for(const auto & side : gameHandler.gameState().tournamentMatch->getSides())
	{
		const auto * state = gameHandler.gameInfo().getPlayerState(side, false);
		if(state && state->isHuman())
			return side;
	}
	return std::nullopt;
}

bool TournamentProcessor::holdsTurns()
{
	const auto & match = gameHandler.gameState().tournamentMatch;
	if(!match)
		return false;
	if(stage != Stage::IDLE)
		return true;
	if(!match->fightDue(gameHandler.gameInfo().getCalendar().getCurrentDay()))
		return false;
	// A side without its hero has already lost, and the victory check says so.
	if(!heroOf(match->getSides()[0]) || !heroOf(match->getSides()[1]))
		return false;

	stage = Stage::ANNOUNCED;
	if(const auto human = humanSide())
		announce(*human);
	else
		startFight();
	return true;
}

void TournamentProcessor::announce(PlayerColor player)
{
	const auto & match = *gameHandler.gameState().tournamentMatch;
	const auto rival = match.rivalOf(player);
	BlockingDialog dialog(false, false);
	dialog.player = player;
	dialog.text.appendTextID("vcmi.tournament.announcement.title");
	dialog.text.replaceNumber(static_cast<int64_t>(match.nextFight().value_or(0)) + 1);
	dialog.text.replaceNumber(static_cast<int64_t>(match.getDays().size()));
	dialog.text.appendEOL();
	dialog.text.appendEOL();
	dialog.text.appendTextID(match.attacker() == player ? "vcmi.tournament.announcement.youAttack" : "vcmi.tournament.announcement.rivalAttacks");
	dialog.text.replaceTextID(heroOf(player)->getNameTextID());
	dialog.text.replaceTextID(heroOf(rival)->getNameTextID());
	dialog.text.appendEOL();
	appendScore(dialog.text, match, player);
	addPortraits(dialog.components, heroOf(player), heroOf(rival));
	gameHandler.queries->addQuery(std::make_shared<AnnouncementQuery>(&gameHandler, std::move(dialog), [this]() { startFight(); }));
}

void TournamentProcessor::startFight()
{
	const auto & match = *gameHandler.gameState().tournamentMatch;
	const auto attacker = match.attacker();
	const auto * attackerHero = heroOf(attacker);
	const auto * defenderHero = heroOf(match.rivalOf(attacker));
	// The land below the player's hero, whoever attacks; the rival's when the player is at sea.
	const auto * host = heroOf(match.getSides()[0]);
	if(host->inBoat())
		host = heroOf(match.getSides()[1]);

	logGlobal->info("Tournament fight %d on day %d: %s attacks %s", static_cast<int>(match.nextFight().value_or(0)) + 1,
		gameHandler.gameInfo().getCalendar().getCurrentDay(), attacker.toString(), match.rivalOf(attacker).toString());
	logGlobal->info("Tournament fight spell points: %s %d of %d, %s %d of %d", attacker.toString(), attackerHero->getNormalSpellPoints(), attackerHero->manaLimit(),
		match.rivalOf(attacker).toString(), defenderHero->getNormalSpellPoints(), defenderHero->manaLimit());
	stage = Stage::FIGHTING;
	gameHandler.battles->startBattle(attackerHero, defenderHero, host->visitablePos(), attackerHero, defenderHero,
		BattleLayout::createDefaultLayout(gameHandler.gameInfo(), attackerHero, defenderHero), nullptr);
}

void TournamentProcessor::finishFight(const BattleInfo & battle, const BattleResult & result)
{
	TournamentFightEnded ended;
	ended.battleID = battle.getBattleID();
	ended.attempt.day = gameHandler.gameInfo().getCalendar().getCurrentDay();
	if(result.winner == BattleSide::ATTACKER || result.winner == BattleSide::DEFENDER)
		ended.attempt.winner = battle.getSidePlayer(result.winner);
	gameHandler.sendAndApply(ended);

	const auto & match = *gameHandler.gameState().tournamentMatch;
	logGlobal->info("Tournament fight won by %s. Score %d to %d", ended.attempt.winner.toString(),
		match.wins(match.getSides()[0]), match.wins(match.getSides()[1]));
	stage = Stage::FOUGHT;
}

void TournamentProcessor::reportResult() const
{
	const auto player = humanSide();
	if(!player)
		return;
	const auto & match = *gameHandler.gameState().tournamentMatch;
	const auto rival = match.rivalOf(*player);
	const auto winner = match.getAttempts().back().winner;

	InfoWindow window;
	window.player = *player;
	if(winner == *player)
		window.text.appendTextID("vcmi.tournament.result.won");
	else
		window.text.appendTextID(winner == rival ? "vcmi.tournament.result.lost" : "vcmi.tournament.result.draw");
	window.text.appendEOL();
	window.text.appendEOL();
	appendScore(window.text, match, *player);
	window.text.appendEOL();
	if(const auto days = match.daysUntilNextFight(gameHandler.gameInfo().getCalendar().getCurrentDay()))
	{
		window.text.appendTextID(*days == 1 ? "vcmi.tournament.nextFight.tomorrow" : "vcmi.tournament.nextFight.days");
		if(*days != 1)
			window.text.replaceNumber(*days);
		window.text.appendEOL();
		window.text.appendTextID("vcmi.tournament.result.restored");
	}
	addPortraits(window.components, heroOf(*player), heroOf(rival));
	gameHandler.sendAndApply(window);
}

void TournamentProcessor::onQueryStackChanged()
{
	if(stage != Stage::FOUGHT)
		return;
	const auto match = *gameHandler.gameState().tournamentMatch;
	for(const auto & side : match.getSides())
		if(gameHandler.queries->topQuery(side))
			return;

	stage = Stage::IDLE;
	reportResult();
	if(const auto winner = match.winner())
	{
		// The rival's defeat follows from the victory.
		gameHandler.checkVictoryLossConditions({*winner});
		gameHandler.gameServer().setState(EServerState::SHUTDOWN);
		return;
	}
	gameHandler.turnOrder->resumeTurnOrder();
}
