/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "LobbyNetPackVisitors.h"
#include "CVCMIServer.h"
#include "../lib/StartInfo.h"
#include "../lib/networkPacks/PacksForLobby.h"
#include "../lib/mapping/CMapInfo.h"
#include "../lib/mapping/CMapHeader.h"
#include <stdexcept>

void ApplyOnServerNetPackVisitor::visitLobbySetExtraOptions(LobbySetExtraOptions & pack)
{
	if(!srv.si)
	{
		result = false;
		return;
	}
	try
	{
		pack.extraOptionsInfo.validateNeutralArmySize();
		pack.extraOptionsInfo.validateRecruitmentGrowth();
		pack.extraOptionsInfo.validateLeadershipMode();
		if(pack.extraOptionsInfo.tournament)
			pack.extraOptionsInfo.tournament->validate();
	}
	catch(const std::exception &)
	{
		result = false;
		return;
	}
	const auto & current = srv.si->extraOptionsInfo;
	const bool changed = pack.extraOptionsInfo.neutralArmySizePercent != current.neutralArmySizePercent
		|| pack.extraOptionsInfo.recruitmentGrowthPercent != current.recruitmentGrowthPercent
		|| pack.extraOptionsInfo.requestedLeadershipMode() != current.requestedLeadershipMode()
		|| pack.extraOptionsInfo.governors.value_or(true) != current.governors.value_or(true)
		|| pack.extraOptionsInfo.requestedDaysMarch() != current.requestedDaysMarch()
		|| pack.extraOptionsInfo.requestedCaravans() != current.requestedCaravans()
		|| pack.extraOptionsInfo.tournament != current.tournament;
	const bool fogChanged = pack.extraOptionsInfo.requestedFogOfWar() != current.requestedFogOfWar();
	const bool freshScenario = srv.getState() == EServerState::LOBBY && srv.si->mode == EStartMode::NEW_GAME
		&& (!srv.mi || !srv.mi->mapHeader || !srv.mi->mapHeader->battleOnly);
	// The campaign screen offers this one rule.
	const bool campaignScenario = srv.getState() == EServerState::LOBBY && srv.si->mode == EStartMode::CAMPAIGN;
	if((changed && !freshScenario) || (fogChanged && !freshScenario && !campaignScenario))
	{
		result = false;
		return;
	}
	// Existing host permission dispatch precedes this visitor. Commit all flags
	// together only after validation; other flags retain their existing behavior.
	srv.si->extraOptionsInfo = pack.extraOptionsInfo;
	result = true;
}
