/* Part of New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "MerchantReservation.h"

#include "CGHeroInstance.h"
#include "CGTownInstance.h"
#include "../CPlayerState.h"
#include "../GameLibrary.h"
#include "../IGameSettings.h"
#include "../callback/IGameInfoCallback.h"
#include "../entities/artifact/ArtifactCollections.h"
#include "../entities/artifact/CArtHandler.h"
#include "../entities/artifact/CArtifact.h"

namespace merchantReservations
{
MerchantReservation choose(const IGameInfoCallback & callback, const std::vector<const CGHeroInstance *> & heroes,
	const std::vector<ArtifactID> & stock)
{
	if(stock.empty())
		return {};

	const auto & exclusions = callback.getRandomArtifactPoolExclusions();
	const auto canBeSold = [&](const ArtifactID & artifact)
	{
		return callback.isAllowed(artifact) && LIBRARY->arth->legalArtifact(artifact)
			&& artifact.toArtifact()->isTradable() && !exclusions.contains(artifact);
	};
	for(const auto & collection : artifactCollections::started(heroes))
	{
		const auto part = std::find_if(collection.missing.begin(), collection.missing.end(), canBeSold);
		if(part == collection.missing.end())
			continue;

		const auto offered = std::find(stock.begin(), stock.end(), *part);
		MerchantReservation result;
		result.slot = offered == stock.end() ? 0 : static_cast<int32_t>(offered - stock.begin());
		result.artifact = *part;
		result.combination = collection.combination;
		return result;
	}
	return {};
}

MerchantReservation chooseFor(const CGTownInstance & town, const std::vector<ArtifactID> & stock)
{
	const auto & callback = *town.cb;
	if(!town.getOwner().isValidPlayer() || !callback.getSettings().getBoolean(EGameSettings::ARTIFACTS_MERCHANTS_STOCK_COLLECTIONS)
		|| !town.availableModes().contains(EMarketMode::RESOURCE_ARTIFACT))
		return {};
	return choose(callback, callback.getPlayerState(town.getOwner())->getHeroes(), stock);
}
}
