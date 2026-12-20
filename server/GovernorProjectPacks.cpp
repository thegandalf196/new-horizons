/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "CGameHandler.h"
#include "ServerNetPackVisitors.h"

void ApplyGhNetPackVisitor::visitCommissionGovernorProject(CommissionGovernorProject & pack)
{
	gh.throwIfWrongPlayer(connection, &pack);
	gh.throwIfPlayerNotActive(connection, &pack);
	result = gh.commissionGovernorProject(pack.town, pack.type, pack.target, pack.spell, pack.player, pack.targetTiles, pack.focus);
}
