/* Part of VCMI engine; GNU General Public License v2.0 or later. */
#include "StdInc.h"
#include "CGameHandler.h"
#include "ServerNetPackVisitors.h"

void ApplyGhNetPackVisitor::visitCommissionGovernorResearch(CommissionGovernorResearch & pack)
{
	gh.throwIfWrongPlayer(connection, &pack);
	gh.throwIfPlayerNotActive(connection, &pack);
	result = gh.commissionGovernorResearch(pack.town, pack.spell, pack.player);
}
