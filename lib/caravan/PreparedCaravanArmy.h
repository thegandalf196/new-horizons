/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "Caravan.h"
#include <span>

namespace caravans
{
/// Authoritative caller retains the world mutation lease throughout this call.
/// Prepares graph/container/metadata allocations before publishing army changes.
class DLL_LINKAGE PreparedCaravanArmy
{
	struct Data;
	std::unique_ptr<Data> data;
	explicit PreparedCaravanArmy(std::unique_ptr<Data> prepared);
public:
	~PreparedCaravanArmy();
	static std::unique_ptr<PreparedCaravanArmy> prepareTransfer(CGTownInstance & origin, Caravan & caravan,
		std::span<const TownOrder> orders);
	static std::unique_ptr<PreparedCaravanArmy> prepareDelivery(CGTownInstance & destination, Caravan & caravan,
		std::span<const SlotID> slots);
	bool readyToCommit() const noexcept;
	bool commit() noexcept;
	static void transfer(CGTownInstance & origin, Caravan & caravan, std::span<const TownOrder> orders);
	static void deliver(CGTownInstance & destination, Caravan & caravan, std::span<const SlotID> slots);
};
}
