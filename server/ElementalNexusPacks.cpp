/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "CGameHandler.h"
#include "ServerNetPackVisitors.h"
#include "../lib/callback/IGameInfoCallback.h"
#include "../lib/mapObjects/CGTownInstance.h"
#include "../lib/mapObjects/ElementalNexus.h"
#include "../lib/networkPacks/ElementalNexusPacks.h"

void ApplyGhNetPackVisitor::visitChangeElementalNexusMode(ChangeElementalNexusMode & pack)
{
	gh.throwIfWrongOwner(connection, &pack, pack.town);
	gh.throwIfPlayerNotActive(connection, &pack);

	const auto * town = gh.gameInfo().getTown(pack.town);
	if(!town)
	{
		result = !gh.complain("No such town for the Elemental Nexus");
		return;
	}
	const auto week = newHorizonsElementalNexus::currentWeek(gh.gameInfo());
	const auto reason = newHorizonsElementalNexus::refusal(*town, pack.player, pack.mode, week);
	if(!reason.empty())
	{
		result = !gh.complain(reason);
		return;
	}

	SetElementalNexusMode update;
	update.town = town->id;
	update.owner = pack.player;
	update.before = town->elementalNexus;
	update.after = {pack.mode, week};
	gh.sendAndApply(update);
	result = true;
}
