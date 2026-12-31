/* Part of New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "../constants/EntityIdentifiers.h"

#include <vector>

class CGHeroInstance;
class CGTownInstance;
class IGameInfoCallback;

/// The slot that the Artifact Merchant of a town keeps for one week for a missing part of a
/// combination artifact. It covers a slot of the stock that all these merchants share.
struct DLL_LINKAGE MerchantReservation
{
	int32_t slot = -1; ///< -1: every slot is an ordinary one
	ArtifactID artifact; ///< NONE once it is sold; the slot then stays empty until the next week
	ArtifactID combination; ///< the item that the part belongs to

	bool isActive() const { return slot >= 0; }
	bool operator==(const MerchantReservation & other) const = default;

	template<typename Handler> void serialize(Handler & h)
	{
		h & slot;
		h & artifact;
		h & combination;
	}
};

namespace merchantReservations
{
/// What a merchant would keep for these heroes: a part of the closest combination that has one for sale.
/// A part that the shared stock already offers keeps its slot.
DLL_LINKAGE MerchantReservation choose(const IGameInfoCallback & callback, const std::vector<const CGHeroInstance *> & heroes,
	const std::vector<ArtifactID> & stock);
/// The choice for the owner of the town today; nothing without an owner, a merchant or the rule.
DLL_LINKAGE MerchantReservation chooseFor(const CGTownInstance & town, const std::vector<ArtifactID> & stock);
}
