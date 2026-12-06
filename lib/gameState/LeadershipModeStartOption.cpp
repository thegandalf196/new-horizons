/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "CGameState.h"
#include "../LeadershipMode.h"
#include "../StartInfo.h"
#include "../mapping/CMapInfo.h"
#include "../networkPacks/PacksForLobby.h"
#include <stdexcept>

namespace leadershipModes
{
LeadershipMode fromWire(int32_t value)
{
	switch(value)
	{
	case toWire(LeadershipMode::NO): return LeadershipMode::NO;
	case toWire(LeadershipMode::SOFT): return LeadershipMode::SOFT;
	case toWire(LeadershipMode::HARD): return LeadershipMode::HARD;
	default: throw std::runtime_error("Unknown Leadership mode " + std::to_string(value));
	}
}

const char * key(LeadershipMode mode)
{
	switch(mode)
	{
	case LeadershipMode::NO: return "no";
	case LeadershipMode::SOFT: return "soft";
	case LeadershipMode::HARD: return "hard";
	}
	throw std::runtime_error("Unknown Leadership mode");
}

std::string nameTextId(LeadershipMode mode)
{
	return std::string("vcmi.optionsTab.leadershipMode.") + key(mode);
}

std::string descriptionTextId(LeadershipMode mode)
{
	return nameTextId(mode) + ".help";
}
}

void ExtraOptionsInfo::validateLeadershipModeSerialization(bool supported) const
{
	if(leadershipMode)
		leadershipModes::fromWire(leadershipModes::toWire(*leadershipMode));
	// Absence is Soft, so only a different request needs the new field.
	if(!supported && requestedLeadershipMode() != leadershipModes::DEFAULT)
		throw std::runtime_error("Leadership mode request requires format 1189");
}

void CMapInfo::validateLeadershipModeSerialization(bool supported) const
{
	if(scenarioOptionsOfSave)
		scenarioOptionsOfSave->extraOptionsInfo.validateLeadershipModeSerialization(supported);
}

void LobbyState::validateLeadershipModeSerialization(bool supported) const
{
	if(si) si->extraOptionsInfo.validateLeadershipModeSerialization(supported);
	if(mi) mi->validateLeadershipModeSerialization(supported);
}

void CGameState::validateLeadershipModeSerialization(bool supported) const
{
	leadershipModes::fromWire(leadershipModes::toWire(leadershipMode));
	if(!supported && leadershipMode != leadershipModes::DEFAULT)
		throw std::runtime_error("Cannot write a Leadership mode other than Soft to an older save format");
	if(scenarioOps) scenarioOps->extraOptionsInfo.validateLeadershipModeSerialization(supported);
	if(initialOpts) initialOpts->extraOptionsInfo.validateLeadershipModeSerialization(supported);
}

void LobbyStartGame::validateLeadershipModeSerialization(bool supported) const
{
	if(initializedStartInfo)
		initializedStartInfo->extraOptionsInfo.validateLeadershipModeSerialization(supported);
	if(initializedGameState)
		initializedGameState->validateLeadershipModeSerialization(supported);
}

void CGameState::captureLeadershipMode()
{
	// Fresh worlds and campaign chapters admit the request once, before map
	// objects and heroes initialize. Loading never re-reads the request.
	leadershipMode = scenarioOps->extraOptionsInfo.requestedLeadershipMode();
	leadershipModes::fromWire(leadershipModes::toWire(leadershipMode));
	logGlobal->info("Leadership mode: %s", leadershipModes::key(leadershipMode));
}
