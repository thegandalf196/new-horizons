/*
 * Client.cpp, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#include "StdInc.h"
#include "PerfTrace.h"
#include "Global.h"
#include "Client.h"

#include "CPlayerInterface.h"
#include "PlayerLocalState.h"
#include "CServerHandler.h"
#include "ClientNetPackVisitors.h"
#include "adventureMap/AdventureMapInterface.h"
#include "battle/BattleInterface.h"
#include "GameEngine.h"
#include "GameInstance.h"
#include "gui/WindowHandler.h"
#include "mapView/mapHandler.h"

#include "../lib/CConfigHandler.h"
#include "../lib/GameLibrary.h"
#include "../lib/battle/BattleInfo.h"
#include "../lib/battle/CPlayerBattleCallback.h"
#include "../lib/callback/CCallback.h"
#include "../lib/callback/AIFactory.h"
#include "../lib/callback/BattleAISelection.h"
#include "../lib/callback/CBattleGameInterface.h"
#include "../lib/callback/CAdventureAI.h"
#include "../lib/callback/CGlobalAI.h"
#include "../lib/callback/IGameInfoCallback.h"
#include "../lib/filesystem/Filesystem.h"
#include "../lib/gameState/CGameState.h"
#include "../lib/CPlayerState.h"
#include "../lib/CThreadHelper.h"
#include "../lib/VCMIDirs.h"
#include "../lib/UnlockGuard.h"
#include "../lib/mapObjects/army/CArmedInstance.h"
#include "../lib/mapping/CMapService.h"
#include "../lib/mapping/CMap.h"
#include "../lib/pathfinder/CGPathNode.h"
#include "../lib/serializer/GameConnection.h"

#include <memory>
#include <vcmi/events/EventBus.h>


#ifdef VCMI_ANDROID
#include "lib/CAndroidVMHelper.h"
#endif

CPlayerEnvironment::CPlayerEnvironment(PlayerColor player_, CClient * cl_, std::shared_ptr<CCallback> mainCallback_)
	: player(player_),
	cl(cl_),
	mainCallback(mainCallback_)
{

}

const Services * CPlayerEnvironment::services() const
{
	return LIBRARY;
}

const CPlayerEnvironment::BattleCb * CPlayerEnvironment::battle(const BattleID & battleID) const
{
	return mainCallback->getBattle(battleID).get();
}

const CPlayerEnvironment::GameCb * CPlayerEnvironment::game() const
{
	return mainCallback.get();
}

CClient::CClient()
{
	waitingRequest.clear();
}

CClient::~CClient() = default;

IGameInfoCallback & CClient::gameInfo()
{
	return *gamestate;
}

const Services * CClient::services() const
{
	return LIBRARY; //todo: this should be LIBRARY
}

const CClient::BattleCb * CClient::battle(const BattleID & battleID) const
{
	return nullptr; //todo?
}

const CClient::GameCb * CClient::game() const
{
	return gamestate.get();
}

void CClient::newGame(std::shared_ptr<CGameState> initializedGameState)
{
	GAME->server().th->update();
	assert(initializedGameState);
	gamestate = initializedGameState;
	gamestate->preInit(LIBRARY);
	logNetwork->trace("\tCreating gamestate: %i", GAME->server().th->getDiff());

	initMapHandler();
	initPlayerEnvironments();
	initPlayerInterfaces();
}

void CClient::loadGame(std::shared_ptr<CGameState> initializedGameState)
{
	logNetwork->info("Loading procedure started!");

	logNetwork->info("Game state was transferred over network, loading.");
	gamestate = initializedGameState;
	gamestate->preInit(LIBRARY);
	gamestate->updateOnLoad(*GAME->server().si);
	logNetwork->info("Game loaded, initialize interfaces.");

	initMapHandler();
	initPlayerEnvironments();
	initPlayerInterfaces();
}

void CClient::endNetwork()
{
	initialAutofight->requestStop();
	cancelOwnedRecipientPreparation("client network teardown");
	GAME->map().endNetwork();

	if (CPlayerInterface::battleInt)
		CPlayerInterface::battleInt->endNetwork();

	for(auto & i : playerint)
	{
		auto interface = std::dynamic_pointer_cast<CPlayerInterface>(i.second);
		if (interface)
			interface->endNetwork();
	}
}

bool CClient::finishGameplay()
{
	cancelOwnedRecipientPreparation("client gameplay teardown");
	// Initial auto-fight is non-waiting and may finish its admitted submission.
	// Drain before closing request storage; pushBack rejects terminated queues.
	if(!drainInitialAutofight()) return false;
	waitingRequest.requestTermination();

	//suggest interfaces to finish their stuff (AI should interrupt any bg working threads)
	const auto interfaces = playerint;
	for(const auto & i : interfaces)
		i.second->finish();
	return true;
}

bool CClient::endGame()
{
	initialAutofight->requestStop();
	if(!drainInitialAutofight()) return false;
	auto rootRetirement = BattleRootLifetime::retire(gamestate, BattleRootLifetime::RetirementMode::PERMANENT);
	logNetwork->info("Ending current game!");

	// A scenario restart/quickload can replace the game state without receiving
	// BattleEnded. Make the battle globally unreachable first, release animation
	// waiters, and keep it alive only until its window has been removed. Otherwise
	// the old BattleWindow can survive over the newly initialized adventure map.
	auto endingBattleInterface = std::move(CPlayerInterface::battleInt);
	if(endingBattleInterface)
		endingBattleInterface->endNetwork();

	removeGUI();
	endingBattleInterface.reset();
	assert(!CPlayerInterface::battleInt);

	GAME->setMapInstance(nullptr);

	logNetwork->info("Deleted mapHandler and gameState.");

	playerint.clear();
	battleints.clear();
	battleCallbacks.clear();
	battleRegistrations.clear();
	playerEnvironments.clear();

	//FIXME: gamestate->currentBattles.clear() will use gamestate. So it shoule be callded before gamestate.reset()
	{
		auto rootMutation = rootRetirement.mutate();
		gamestate->currentBattles.clear();
	}
	gamestate.reset();

	logNetwork->info("Deleted playerInts.");
	logNetwork->info("Client stopped.");
	return true;
}

void CClient::initMapHandler()
{
	// TODO: CMapHandler initialization can probably go somewhere else
	// It's can't be before initialization of interfaces
	// During loading CPlayerInterface from serialized state it's depend on MH
	GAME->setMapInstance(std::make_unique<CMapHandler>(&gameState().getMap()));
	logNetwork->trace("Creating mapHandler: %d ms", GAME->server().th->getDiff());
}

void CClient::initPlayerEnvironments()
{
	playerEnvironments.clear();

	auto allPlayers = GAME->server().getAllClientPlayers(GAME->server().logicConnection->connectionID);
	bool hasHumanPlayer = false;
	for(auto & color : allPlayers)
	{
		// getAllClientPlayers is derived from lobby StartInfo, which still lists players
		// pruned during random map generation; skip those absent from the actual game
		if(color.isValidPlayer() && !gameState().players.count(color))
			continue;

		logNetwork->info("Preparing environment for player %s", color.toString());
		playerEnvironments[color] = std::make_shared<CPlayerEnvironment>(color, this, std::make_shared<CCallback>(gamestate, color, this));

		if(color.isValidPlayer() && !hasHumanPlayer && gameState().players.at(color).isHuman())
			hasHumanPlayer = true;
	}

	if(!hasHumanPlayer && !settings["session"]["headless"].Bool())
	{
		Settings session = settings.write["session"];
		session["spectate"].Bool() = true;
		session["spectate-skip-battle-result"].Bool() = true;
		session["spectate-ignore-hero"].Bool() = true;
	}
	
	if(settings["session"]["spectate"].Bool())
	{
		playerEnvironments[PlayerColor::SPECTATOR] = std::make_shared<CPlayerEnvironment>(
			PlayerColor::SPECTATOR,
			this,
			std::make_shared<CCallback>(gamestate, findPlayerColorForSpectatorInterface(), this));
	}
}

void CClient::initPlayerInterfaces()
{
	for(const auto & playerInfo : gameState().getStartInfo()->playerInfos)
	{
		PlayerColor color = playerInfo.first;
		if(!vstd::contains(GAME->server().getAllClientPlayers(GAME->server().logicConnection->connectionID), color))
			continue;

		if(!vstd::contains(playerint, color))
		{
			logNetwork->info("Preparing interface for player %s", color.toString());
			if(playerInfo.second.isControlledByAI() || settings["session"]["onlyai"].Bool())
			{
				bool alliedToHuman = false;
				for(const auto & allyInfo : gameState().getStartInfo()->playerInfos)
					if (gameState().getPlayerTeam(allyInfo.first) == gameState().getPlayerTeam(playerInfo.first) && allyInfo.second.isControlledByHuman())
						alliedToHuman = true;

				auto AiToGive = aiNameForPlayer(playerInfo.second, false, alliedToHuman);
				logNetwork->info("Player %s will be lead by %s", color.toString(), AiToGive);
				installNewPlayerInterface(AIFactory::createAdventureAI(AiToGive), color);
			}
			else
			{
				logNetwork->info("Player %s will be lead by human", color.toString());
				installNewPlayerInterface(std::make_shared<CPlayerInterface>(color), color);
			}

			if(!advInterfaceReadySent.contains(color))
			{
				advInterfaceReadySent.insert(color);
				AdvInterfaceReady air;
				sendRequest(air, color, /* waitTillRealize = */ false);
			}
		}
	}

	if(settings["session"]["spectate"].Bool())
	{
		const PlayerColor spectatorInterfacePlayer = findPlayerColorForSpectatorInterface().value_or(PlayerColor(0));
		installNewPlayerInterface(std::make_shared<CPlayerInterface>(spectatorInterfacePlayer), PlayerColor::SPECTATOR, true);
	}

	if(GAME->server().getAllClientPlayers(GAME->server().logicConnection->connectionID).count(PlayerColor::NEUTRAL))
		installNewBattleInterface(AIFactory::createBattleAI(settings["ai"]["combatNeutralAI"].String()), PlayerColor::NEUTRAL);

	logNetwork->trace("Initialized player interfaces %d ms", GAME->server().th->getDiff());
}

std::optional<PlayerColor> CClient::findPlayerColorForSpectatorInterface() const
{
	// The adventure UI is not fully spectator-aware and still reads player-local state via CPlayerInterface::playerID.
	for(const PlayerColor & color : gameState().actingPlayers)
	{
		if(color.isValidPlayer() && gameState().players.count(color))
			return color;
	}

	for(const auto & playerState : gameState().players)
	{
		if(playerState.first.isValidPlayer())
			return playerState.first;
	}

	return std::nullopt;
}

namespace
{
std::optional<std::string> headlessController(PlayerColor color, const char * key)
{
	if(!settings["session"]["headless"].Bool() || !color.isValidPlayer())
		return std::nullopt;
	const auto & names = settings["session"][key];
	if(!names.isVector() || static_cast<size_t>(color.getNum()) >= names.Vector().size())
		return std::nullopt;
	return names.Vector()[color.getNum()].String();
}
}

std::string CClient::aiNameForPlayer(const PlayerSettings & ps, bool battleAI, bool alliedToHuman) const
{
	if(!battleAI)
		if(const auto override = headlessController(ps.color, "ai"))
		{
			if(!AIFactory::isAvailableAdventureAI(*override))
				throw std::invalid_argument("Unavailable headless adventure controller: " + *override);
			return *override;
		}
	if(ps.name.size() && AIFactory::isAvailableAdventureAI(ps.name))
		return ps.name;

	return aiNameForPlayer(battleAI, alliedToHuman);
}

std::string CClient::aiNameForPlayer(bool battleAI, bool alliedToHuman) const
{
	const int sensibleAILimit = settings["session"]["oneGoodAI"].Bool() ? 1 : PlayerColor::PLAYER_LIMIT_I;
	std::string goodAdventureAI = alliedToHuman ? settings["ai"]["adventureAlliedAI"].String() : settings["ai"]["adventureEnemyAI"].String();
	std::string goodBattleAI = settings["ai"]["combatNeutralAI"].String();
	std::string goodAI = battleAI ? goodBattleAI : goodAdventureAI;
	std::string badAI = battleAI ? "StupidAI" : "EmptyAI";

	//TODO what about human players
	if(battleints.size() >= sensibleAILimit)
		return badAI;

	return goodAI;
}

void CClient::installNewPlayerInterface(std::shared_ptr<CGameInterface> gameInterface, PlayerColor color, bool battlecb)
{
	playerint[color] = gameInterface;

	logGlobal->trace("\tInitializing the interface for player %s", color.toString());
	std::optional<PlayerColor> callbackPlayer = color;
	if(color == PlayerColor::SPECTATOR)
		callbackPlayer = findPlayerColorForSpectatorInterface();

	auto cb = std::make_shared<CCallback>(gamestate, callbackPlayer, this);
	battleCallbacks[color] = cb;
	gameInterface->initGameInterface(playerEnvironments.at(color), cb);

	installNewBattleInterface(gameInterface, color, battlecb);
}

void CClient::installNewBattleInterface(std::shared_ptr<CBattleGameInterface> battleInterface, PlayerColor color, bool needCallback)
{
	battleints[color] = battleInterface;

	if(needCallback)
	{
		logGlobal->trace("\tInitializing the battle interface for player %s", color.toString());
		auto cbc = std::make_shared<CBattleCallback>(color, this);
		battleCallbacks[color] = cbc;
		battleInterface->initBattleInterface(playerEnvironments.at(color), cbc);
	}
}

void CClient::applyPackSilently(CPackForClient & pack)
{
	std::unique_lock lock(CGameState::mutex);
	gameState().apply(pack);
}

ClientSession CClient::swapSession(ClientSession replacement)
{
	if(!drainInitialAutofight()) throw TerminationRequestedException();
	return std::exchange(static_cast<ClientSession &>(*this), std::move(replacement));
}

void CClient::installObserverInterface(PlayerColor color)
{
	assert(gamestate);

	playerEnvironments[color] = std::make_shared<CPlayerEnvironment>(color, this, std::make_shared<CCallback>(gamestate, color, this));

	auto interfacePtr = std::make_shared<CPlayerInterface>(color);
	installNewPlayerInterface(interfacePtr, color);
}

std::optional<BattleAction> CClient::makeSurrenderRetreatDecision(PlayerColor player, const BattleID & battleID, const BattleStateInfoForRetreat & battleState)
{
	return playerint[player]->makeSurrenderRetreatDecision(battleID, battleState);
}


void CClient::battleStarted(const BattleID & battleID)
{
	const BattleInfo * info = gameState().getBattle(battleID);

	std::shared_ptr<CPlayerInterface> att;
	std::shared_ptr<CPlayerInterface> def;
	const auto & leftSide = info->getSide(BattleSide::LEFT_SIDE);
	const auto & rightSide = info->getSide(BattleSide::RIGHT_SIDE);
	const auto isHuman = [this](PlayerColor color)
	{
		const auto controller = battleints.find(color);
		if(controller != battleints.end())
			return controller->second->human;
		const auto * player = color.isValidPlayer() ? gameInfo().getPlayerState(color, false) : nullptr;
		return player && player->human;
	};
	const bool automatic = battleAISelection::automaticBattle(
		isHuman(leftSide.color) || isHuman(rightSide.color), info->replayAllowed,
		settings["adventure"]["quickCombat"].Bool(), gameState().getMap().battleOnly,
		settings["adventure"]["forceQuickCombat"].Bool());
	std::optional<std::string> quickAI;
	if(settings["ai"]["quickCombatAI"].getType() == JsonNode::JsonType::DATA_STRING)
		quickAI = settings["ai"]["quickCombatAI"].String();
	// Neutral controllers persist between fights, but their search profile is
	// immutable. Replace the controller before binding this battle's callback.
	if((leftSide.color == PlayerColor::NEUTRAL || rightSide.color == PlayerColor::NEUTRAL)
		&& vstd::contains(battleints, PlayerColor::NEUTRAL))
	{
		auto neutralAI = AIFactory::createBattleAI(battleAISelection::factoryName(
			automatic, settings["ai"]["combatNeutralAI"].String(), quickAI));
		neutralAI->initBattleInterface(playerEnvironments.at(PlayerColor::NEUTRAL), battleCallbacks.at(PlayerColor::NEUTRAL));
		installNewBattleInterface(neutralAI, PlayerColor::NEUTRAL, false);
	}

	for(auto & battleCb : battleCallbacks)
	{
		if(!battleCb.first.isValidPlayer() || battleCb.first == leftSide.color || battleCb.first == rightSide.color)
			battleRegistrations.start(battleID, battleCb.second, info);
	}

	//If quick combat is not, do not prepare interfaces for battleint
	auto callBattleStart = [&](PlayerColor color, BattleSide side)
	{
		if(vstd::contains(battleints, color))
		{
			if(auto adventureAI = std::dynamic_pointer_cast<CAdventureAI>(battleints[color]))
			{
				auto selected = headlessController(color, "battle-ai");
				if(!selected)
					selected = quickAI;
				adventureAI->prepareBattleAISelection(battleID, automatic, selected);
				if(automatic)
					logNetwork->info("Battle %d player %s uses %s", battleID.getNum(), color.toString(),
						battleAISelection::factoryName(true, {}, selected));
			}
			battleints[color]->battleStart(info->battleID, leftSide.getArmy(), rightSide.getArmy(), info->tile, leftSide.getHero(), rightSide.getHero(), side, info->replayAllowed);
		}
	};
	
	callBattleStart(leftSide.color, BattleSide::LEFT_SIDE);
	callBattleStart(rightSide.color, BattleSide::RIGHT_SIDE);
	callBattleStart(PlayerColor::UNFLAGGABLE, BattleSide::RIGHT_SIDE);
	if(settings["session"]["spectate"].Bool() && !settings["session"]["spectate-skip-battle"].Bool())
		callBattleStart(PlayerColor::SPECTATOR, BattleSide::RIGHT_SIDE);
	
	if(vstd::contains(playerint, leftSide.color) && playerint[leftSide.color]->human)
		att = std::dynamic_pointer_cast<CPlayerInterface>(playerint[leftSide.color]);

	if(vstd::contains(playerint, rightSide.color) && playerint[rightSide.color]->human)
		def = std::dynamic_pointer_cast<CPlayerInterface>(playerint[rightSide.color]);
	
	//Remove player interfaces for auto battle (quickCombat option)
	if((att && att->isAutoFightOn) || (def && def->isAutoFightOn))
	{
		auto endTacticPhaseIfEligible = [info](const CPlayerInterface * interface)
		{
			if (interface->cb->getBattle(info->battleID)->battleGetTacticDist())
			{
				auto side = interface->cb->getBattle(info->battleID)->playerToSide(interface->playerID);

				if(interface->playerID == info->getSide(info->tacticsSide).color)
				{
					auto action = BattleAction::makeEndOFTacticPhase(side);
					interface->cb->battleMakeTacticAction(info->battleID, action);
				}
			}
		};

		if(att && att->isAutoFightOn)
			endTacticPhaseIfEligible(att.get());
		else // def && def->isAutoFightOn
			endTacticPhaseIfEligible(def.get());

		att.reset();
		def.reset();
	}

	if(!settings["session"]["headless"].Bool())
	{
		if(att || def)
		{
			CPlayerInterface::battleInt = std::make_shared<BattleInterface>(info->getBattleID(), leftSide.getArmy(), rightSide.getArmy(), leftSide.getHero(), rightSide.getHero(), att, def);
		}
		else if(settings["session"]["spectate"].Bool() && !settings["session"]["spectate-skip-battle"].Bool())
		{
			auto spectratorInt = std::dynamic_pointer_cast<CPlayerInterface>(playerint[PlayerColor::SPECTATOR]);
			battleRegistrations.start(battleID, std::shared_ptr<CBattleCallback>(spectratorInt->cb), info);
			CPlayerInterface::battleInt = std::make_shared<BattleInterface>(info->getBattleID(), leftSide.getArmy(), rightSide.getArmy(), leftSide.getHero(), rightSide.getHero(), att, def, spectratorInt);
		}
	}

	const auto & initialDeployment = info->getDeploymentState();
	const auto activeDeploymentSide = initialDeployment.independent
		? initialDeployment.activeSide() : info->tacticsSide;
	const auto activeDeploymentDistance = initialDeployment.independent
		? initialDeployment.activeDistance() : info->tacticDistance;
	if(activeDeploymentSide != BattleSide::NONE && activeDeploymentDistance > 0)
	{
		auto tacticianColor = info->getSide(activeDeploymentSide).color;

		if(vstd::contains(battleints, tacticianColor))
			battleints[tacticianColor]->yourTacticPhase(info->battleID, activeDeploymentDistance);
	}
}

void CClient::battleDeploymentPhaseChanged(const BattleID & battleID)
{
	const auto * info = gameState().getBattle(battleID);
	if(!info)
	{
		logNetwork->error("Deployment phase update references missing battle %d", battleID.getNum());
		return;
	}

	const auto & deployment = info->getDeploymentState();
	if(!deployment.independent)
	{
		logNetwork->error("Deployment phase update references non-independent battle %d", battleID.getNum());
		return;
	}

	const auto side = deployment.activeSide();
	if(side != BattleSide::NONE)
	{
		const auto color = info->getSide(side).color;
		const auto distance = deployment.activeDistance();
		if(distance > 0)
		{
			if(initialAutofight->deferInput(gamestate, color, battleID, std::nullopt, info->getActivationSerial()))
				return; // Do not call tactics AI again while its failed handoff awaits ACK.
			if(const auto active = battleints.find(color); active != battleints.end())
				active->second->yourTacticPhase(battleID, distance);

			// Quick-combat AIs are registered as additional battle interfaces
			// behind their human owner; normal AIs live directly in battleints.
			if(const auto additional = additionalBattleInts.find(color); additional != additionalBattleInts.end())
			{
				for(const auto & receiver : additional->second)
					if(const auto battleInterface = std::dynamic_pointer_cast<CBattleGameInterface>(receiver))
						battleInterface->yourTacticPhase(battleID, distance);
			}
		}
	}

	if(CPlayerInterface::battleInt && CPlayerInterface::battleInt->getBattleID() == battleID)
		CPlayerInterface::battleInt->deploymentPhaseChanged();
}


void CClient::removeGUI() const
{
	// CClient::endGame
	if(ENGINE)
		ENGINE->windows().clear();
	adventureInt.reset();
	logGlobal->info("Removed GUI.");

	GAME->setInterfaceInstance(nullptr);
}

void CClient::registerBattleInterface(std::shared_ptr<IBattleEventsReceiver> battleEvents, PlayerColor color)
{
	additionalBattleInts[color].push_back(battleEvents);
}

void CClient::unregisterBattleInterface(std::shared_ptr<IBattleEventsReceiver> battleEvents, PlayerColor color)
{
	additionalBattleInts[color] -= battleEvents;
}
