/* Part of VCMI / New Horizons. GPL-2.0-or-later. See license.txt. */
#pragma once

#include "../server/battles/FullGameSnapshotTypes.h"
#include "../../lib/GameLibrary.h"
#include "../../lib/bonuses/CBonusSystemNode.h"
#include "../../lib/bonuses/Bonus.h"
#include "../../lib/serializer/CMemorySerializer.h"
#include <algorithm>
#include <cstddef>
#include <memory>
#include <stdexcept>
#include <utility>
#include <vector>
#include <gtest/gtest.h>

namespace historicalOwnedBonusTest
{
inline void readWorld(std::vector<std::byte> bytes, ESerializationVersion epoch)
{
	CGameState receiver; // Discard a failed owner. A world read is not transactional.
	receiver.preInit(LIBRARY);
	CMemorySerializer wire(std::move(bytes));
	wire.iser.version = epoch;
	wire.iser.loadingGamestate = true;
	wire.iser.cb = &receiver;
	wire.iser & receiver;
}

// A null node denotes the player's by-value battle bonuses. All other cases
// use the actual owner, including the pooled hero and the global bonus tree.
template<class Check>
void checkReservedIdentity(CGameState & state, CBonusSystemNode * node, Bonus marker,
	ESerializationVersion epoch, Check check)
{
	// The ordinary writer must admit all fields except the reserved identity.
	ASSERT_FALSE(marker.stacking.empty());
	const auto reservedInitial = marker.stacking.front();
	ASSERT_NE(reservedInitial, 'X');
	marker.stacking.front() = 'X';
	auto surrogate = std::make_shared<Bonus>(marker);
	auto & playerBonuses = state.players.at(PlayerColor(0)).battleBonuses;
	if(node)
		node->addNewBonus(surrogate);
	else
		playerBonuses.push_back(*surrogate);
	CMemorySerializer historical;
	historical.oser.version = epoch;
	ASSERT_NO_THROW(historical.oser & state);
	if(node)
		node->removeBonus(surrogate);
	else
		playerBonuses.pop_back();
	auto bytes = historical.extractBuffer();
	ASSERT_NO_THROW(readWorld(bytes, epoch));

	// Preserve the real historical layout. Change one byte at a unique match.
	std::vector<std::byte> tag;
	for(const unsigned char ch : marker.stacking)
		tag.push_back(static_cast<std::byte>(ch));
	const auto match = std::search(bytes.begin(), bytes.end(), tag.begin(), tag.end());
	ASSERT_NE(match, bytes.end());
	ASSERT_EQ(std::search(match + tag.size(), bytes.end(), tag.begin(), tag.end()), bytes.end());
	*match = static_cast<std::byte>(reservedInitial);
	check([&] { readWorld(std::move(bytes), epoch); });
}
}
