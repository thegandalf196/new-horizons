/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "CGameHandler.h"
#include "ServerNetPackVisitors.h"
#include "../lib/CPlayerState.h"
#include "../lib/callback/IGameInfoCallback.h"
#include "../lib/gameState/CGameState.h"
#include "../lib/mapObjects/CGCreature.h"
#include "../lib/networkPacks/NeutralArmyPacks.h"

void ApplyGhNetPackVisitor::visitInspectNeutralArmy(InspectNeutralArmy & pack)
{
	gh.throwIfWrongPlayer(connection, &pack);
	gh.throwIfPlayerNotActive(connection, &pack);

	const auto * army = dynamic_cast<const CGCreature *>(gh.gameInfo().getObjInstance(pack.army));
	const auto & gs = gh.gameState();
	const bool outOfSight = army && gs.sightWatch.conceals()
		&& !RememberedObjects::isWatched(gs, gs.getPlayerTeam(pack.player)->id, ObjectPicture(*army));
	if(!army || outOfSight || !gh.gameInfo().isVisibleFor(army, pack.player))
	{
		result = !gh.complain("No visible neutral army to inspect");
		return;
	}
	if(!army->inspectedBy.contains(pack.player))
		gh.setObjPropertyID(army->id, ObjProperty::NEW_HORIZONS_ARMY_INSPECTED, pack.player);
	result = true;
}
