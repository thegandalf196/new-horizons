/*
 * CaravanPublication.cpp, part of VCMI engine
 * Authors: listed in file AUTHORS in main folder
 * License: GNU General Public License v2.0 or later; see license.txt.
 */
#include "StdInc.h"
#include "CVCMIServer.h"
#include "CGameHandler.h"
#include "../lib/bonuses/NativeBonusGraphAdmission.h"
#include "../lib/gameState/CGameState.h"
#include "../lib/gameState/PreparedCaravanUpdate.h"
#include "../lib/network/NetworkContextOperations.h"
#include "../lib/networkPacks/CaravanPacks.h"
#include "../lib/serializer/PreparedGameConnectionBatch.h"
#include <shared_mutex>
#include <stdexcept>

/// Retains recipient encoding and world preparation until their common commit.
class PreparedCaravanPublication final
{
	std::unique_ptr<PreparedGameConnectionBatch> recipients;
	std::unique_ptr<PreparedCaravanUpdate> world;
public:
	PreparedCaravanPublication(NetworkContext & context,
		const std::vector<std::shared_ptr<GameConnection>> & connections,
		CGameState & state, const CaravanUpdate & packet)
	{
		recipients = std::make_unique<PreparedGameConnectionBatch>(context, connections, packet);
		world = std::make_unique<PreparedCaravanUpdate>(state, recipients->caravanPacket());
	}

	bool commit() noexcept
	{
		if(!recipients->ready() || !world->readyToCommit() || !world->commit())
			return false;
		// All allocation, encoding and readiness checks precede authority mutation.
		// Accepting the preallocated outbox cannot fail or invoke transport callbacks.
		recipients->acceptPrepared();
		return true;
	}
};

void CVCMIServer::publishCaravanUpdate(CaravanUpdate & packet)
{
	if(!networkHandler || !networkContextOperations::isRunningInThisThread(networkHandler->getContext()))
		throw std::logic_error("Caravan publication requires its actual publisher context");
	NativeBonusGraphPreparation::checkEntry();
	if(!gh || !gh->gs)
		throw std::invalid_argument("Caravan publication requires its authoritative world");

	// Keep authority, state and graph ownership through preparation and publication.
	const auto authority = gh;
	const auto world = authority->gs;
	std::unique_lock state(CGameState::mutex);
	// Copies of what the teams remember are made and dropped outside of the graph preparation.
	world->beforeChange(packet);
	{
		NativeBonusGraphPreparation graph;
		PreparedCaravanPublication publication(networkHandler->getContext(), activeConnections, *world, packet);
		if(!publication.commit())
			throw std::runtime_error("Caravan publication became stale before commit");
	}
	world->afterChange(packet);
}
