/* Part of New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "OssuaryRitesPreview.h"

#include "../../lib/callback/IGameInfoCallback.h"
#include "../../lib/mapObjects/army/CArmedInstance.h"
#include "../../lib/mapObjects/CGTownInstance.h"
#include "../../lib/mapObjects/GovernorProjectExpansion.h"
#include "../../lib/mapObjects/IMarket.h"

namespace ossuaryRitesPreview
{
int64_t allowance(const IGameInfoCallback & callback, const IMarket * market, const CArmedInstance & army)
{
	const auto * town = market ? callback.getTown(market->getObjInstanceID()) : nullptr;
	return town && town->getOwner() == army.getOwner() ? newHorizonsGovernors::ossuaryRitesRemaining(*town) : 0;
}

std::string note(const newHorizonsSkeletonTransformer::Plan & preview)
{
	if(preview.losslessHitPoints <= 0)
		return {};
	return "\nOssuary Rites: " + std::to_string(preview.losslessHitPoints) + " HP at full value.";
}
}
