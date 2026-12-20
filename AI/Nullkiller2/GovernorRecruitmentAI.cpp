/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "GovernorRecruitmentAI.h"
#include "AIGateway.h"
#include "Engine/Nullkiller.h"
#include "../../lib/callback/CCallback.h"
#include "../../lib/mapObjects/CGTownInstance.h"
#include "../../lib/mapObjects/TownRecruitmentOffers.h"

namespace NK2AI
{
std::vector<const CGDwelling *> governedRecruitmentDwellings(const AIGateway & gateway, const CGTownInstance & town)
{
	std::vector<const CGDwelling *> result;
	if(town.getOwner() != gateway.nullkiller->playerID)
		return result;
	for(const auto * object : gateway.cc->getMyObjects())
	{
		const auto * dwelling = dynamic_cast<const CGDwelling *>(object);
		if(dwelling && !gateway.hasPendingMuster(dwelling)
			&& townRecruitmentOffers::canRecruitAtGoverningTown(*dwelling, town))
			result.push_back(dwelling);
	}
	std::ranges::sort(result, {}, &CGDwelling::id);
	return result;
}

}
