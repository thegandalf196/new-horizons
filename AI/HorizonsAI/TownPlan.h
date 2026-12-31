/* Part of New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "DwellingGoal.h"
#include "../../lib/constants/EntityIdentifiers.h"
#include "../../lib/ResourceSet.h"
#include "../../lib/constants/Enumerations.h"
#include <map>
#include <optional>
#include <vector>

class CCallback;
class CGTownInstance;

namespace horizons
{
/// A structure the town's build order has picked, with its rank in that order.
struct BuildingWish
{
	BuildingID id = BuildingID::NONE;
	int priority = 0;
	bool towardsHall = false;
};
/// What a town could still build and in which order, apart from whether it can be paid.
struct BuildOrder
{
	struct Entry
	{
		BuildingWish wish;
		ResourceSet cost;
		EBuildingState state = EBuildingState::FORBIDDEN; ///< ALLOWED here means: allowed once it can be paid
		bool grail = false; ///< only with the Grail in the visiting hero's hands
	};
	/// A dwelling the town does not have, with everything it still requires.
	struct Dwelling
	{
		BuildingID dwelling = BuildingID::NONE;
		std::vector<BuildingID> steps; ///< the dwelling itself among them
		ResourceSet price;             ///< of all steps
		bool builtToday = false;       ///< the town cannot build before tomorrow
	};
	std::vector<Entry> entries;
	std::vector<Dwelling> dwellings; ///< read in a Tournament only
	int hallGold = 0; ///< price of the cheapest open step towards the next hall; 0 without one
	int hallTotal = 0; ///< gold the hall and everything it still requires cost together
	int income = 0; ///< gold the town yields each day
	BuildingID hall = BuildingID::NONE;
};

/// The build orders of the player's towns. Walking a town's requirements is the dearest part of its
/// decisions and the towns are asked after every purchase, but it changes only with the structures.
class TownLedger
{
	struct Page
	{
		std::vector<int64_t> key;
		BuildOrder order;
	};
	std::map<ObjectInstanceID,Page> pages;
public:
	std::optional<DwellingGoal> goal; ///< what the towns save for besides the hall
	const BuildOrder & of(CCallback & cb, const CGTownInstance & town);
	/// A new day, a governor's order or a hero's new skill can change costs and permissions.
	void clear() { pages.clear(); goal.reset(); }
};
/// Gold the towns keep back for the next affordable step towards a hall upgrade: the hall itself,
/// or the cheapest structure it still requires that only lacks resources.
int hallReserve(CCallback & cb, TownLedger & ledger);
/// The structures the town would build before anything it can pay today, held up only by
/// resources, highest rank first. Empty when the best payable structure ranks at least as high.
std::vector<BuildingWish> blockedBuildings(CCallback & cb, const CGTownInstance & town, int reserve, TownLedger & ledger);
}
