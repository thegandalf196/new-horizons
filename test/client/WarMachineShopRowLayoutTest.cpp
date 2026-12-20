/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "../OriginalDataRequirement.h"
#include "../../client/windows/WarMachineShopRowLayout.h"
#include "../../lib/GameLibrary.h"
#include "../../lib/entities/artifact/CArtHandler.h"
#include "../../lib/constants/StringConstants.h"
#include "../../lib/modding/CModHandler.h"

using namespace warMachineShopRow;

namespace
{
const CArtifact * artifact(const char * key)
{
	const auto id = ArtifactID::decode(key);
	return id >= 0 ? ArtifactID(id).toArtifact() : nullptr;
}
}

TEST(WarMachineShopRowLayout, OriginalMachinesKeepTheirOriginalFrames)
{
	VCMI_TEST_REQUIRE_ORIGINAL_DATA();
	for(const ArtifactID id : {ArtifactID(ArtifactID::BALLISTA), ArtifactID(ArtifactID::AMMO_CART), ArtifactID(ArtifactID::FIRST_AID_TENT)})
		EXPECT_EQ(iconFrame(*id.toArtifact()), id.getNum());
}

TEST(WarMachineShopRowLayout, FactionMachinesUseTheirOwnIconFrameNotTheirId)
{
	VCMI_TEST_REQUIRE_ORIGINAL_DATA();
	if(!vstd::contains(LIBRARY->modh->getActiveMods(), GameConstants::NEW_HORIZONS_MOD_SCOPE))
		GTEST_SKIP() << "Requires New Horizons content";
	// The Blacksmith rendered these with their id: a blank square, a padlock and a forge.
	for(const char * key : {"new-horizons:arcaneCapacitor", "new-horizons:arcaneWardTent", "new-horizons:royalSupplyWagon"})
	{
		const auto * machine = artifact(key);
		ASSERT_NE(machine, nullptr) << key;
		EXPECT_EQ(iconFrame(*machine), machine->getIconIndex()) << key;
		EXPECT_NE(iconFrame(*machine), machine->getIndex()) << key;
	}
	// Every buyable machine shows its own registered frame.
	for(const auto & object : LIBRARY->arth->objects)
	{
		if(object && object->getWarMachine().hasValue())
		{
			EXPECT_EQ(iconFrame(*object), object->getIconIndex()) << object->getJsonKey();
		}
	}
}

TEST(WarMachineShopRowLayout, PriceStartsAfterTheCoin)
{
	constexpr int labelLeft = 102;
	for(const int contentTop : {86, 96, 198})
	{
		const auto layout = priceLayout(labelLeft, contentTop);
		EXPECT_EQ(layout.coin.x, labelLeft);
		EXPECT_GE(layout.price.x, layout.coin.x + COIN_SIZE);
		// The price sits beside the coin, and the coin ends before the availability line.
		EXPECT_GE(layout.price.y, layout.coin.y);
		EXPECT_LT(layout.price.y, layout.coin.y + COIN_SIZE);
		EXPECT_LE(layout.coin.y + COIN_SIZE, contentTop + AVAILABILITY_TOP);
		// The coin stays inside the 92 px row content block.
		EXPECT_GE(layout.coin.y, contentTop);
		EXPECT_LE(layout.coin.y + COIN_SIZE, contentTop + 92);
	}
}
