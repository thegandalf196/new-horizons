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

void ExtraOptionsInfo::validateLeadershipMode() const
{
	if(leadershipMode)
		leadershipModes::fromWire(leadershipModes::toWire(*leadershipMode));
}

void CGameState::captureLeadershipMode()
{
	// Fresh worlds and campaign chapters admit the request once, before map
	// objects and heroes initialize. Loading never re-reads the request.
	leadershipMode = scenarioOps->extraOptionsInfo.requestedLeadershipMode();
	leadershipModes::fromWire(leadershipModes::toWire(leadershipMode));
	logGlobal->info("Leadership mode: %s", leadershipModes::key(leadershipMode));
}
