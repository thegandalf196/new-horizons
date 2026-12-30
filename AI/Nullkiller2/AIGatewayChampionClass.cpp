/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "AIGateway.h"
#include "../ChampionClassChoice.h"
#include "../../lib/callback/CCallback.h"

namespace NK2AI
{
void AIGateway::heroGotChampionClass(const CGHeroInstance * hero, QueryID queryID)
{
	status.addQuery(queryID, "Champion class choice");
	executeActionAsync("heroGotChampionClass", [this, id = hero->id, queryID]()
	{
		const auto * current = cc->getHero(id);
		if(!current || current->getOwner() != playerID)
		{
			logAi->error("Cannot answer a champion class query for a missing or transferred hero");
			return;
		}
		cc->chooseForHero(id, queryID, championClassAI::choose(*current));
	});
}
}
