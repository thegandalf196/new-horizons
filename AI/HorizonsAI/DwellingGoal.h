/* Part of New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "../../lib/ResourceSet.h"
#include "../../lib/constants/EntityIdentifiers.h"
#include <functional>
#include <optional>
#include <vector>

class CCallback;
class CGTownInstance;

namespace horizons
{
class TownLedger;

/// The dwelling a Tournament player saves for, so that its creatures march in the next fight.
/// Troops that wait already, and those the next week brings, are paid before it.
struct DwellingGoal
{
	const CGTownInstance * town = nullptr;
	BuildingID dwelling = BuildingID::NONE;
	std::vector<BuildingID> steps; ///< the dwelling and what it still requires
	int days = 0;       ///< until the last step can stand
	bool urgent = false; ///< one day later is too late: it goes before the hall
	ResourceSet held;   ///< of today's stock, what income will not make up for by then
	ResourceSet kept;   ///< not to be traded for it: the price of the troops that come first, and what other dwellings require

	bool includes(const CGTownInstance & where, BuildingID step) const;
};

/// The first day from `earliest` to `latest` on which the stock and the income up to then cover `bill` of that day, if
/// need be with the exchanges `trades` finds.
DLL_LINKAGE std::optional<int> firstPayableDay(const ResourceSet & treasury, const ResourceSet & income, int earliest, int latest,
	const std::function<ResourceSet(int)> & bill, const std::function<bool(const ResourceSet & stock, const ResourceSet & cost)> & trades);
/// The part of `price` that `days` of income do not bring.
DLL_LINKAGE ResourceSet heldBack(const ResourceSet & price, const ResourceSet & income, int days);

/// None outside a Tournament, for a piece that does not save, and when no dwelling can be had in time.
DLL_LINKAGE std::optional<DwellingGoal> dwellingGoal(CCallback & cb, TownLedger & ledger, int hallReserve);
}
