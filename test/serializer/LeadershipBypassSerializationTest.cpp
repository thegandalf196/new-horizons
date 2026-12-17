/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "../../lib/networkPacks/PacksForClient.h"
#include "../../lib/serializer/CMemorySerializer.h"

TEST(LeadershipBypassSerialization, ExplicitOnAndOffRoundTrip)
{
	for(bool enabled : {false, true})
	{
		PlayerCheated source;
		source.player = PlayerColor(0);
		source.leadershipBypass = enabled;
		CMemorySerializer wire;
		source.serialize(wire.oser);
		PlayerCheated target;
		target.serialize(wire.iser);
		ASSERT_TRUE(target.leadershipBypass.has_value());
		EXPECT_EQ(*target.leadershipBypass, enabled);
		EXPECT_EQ(target.player, source.player);
	}
}

TEST(LeadershipBypassSerialization, AbsentValueClearsAnExistingValue)
{
	PlayerCheated source;
	source.player = PlayerColor(0);
	CMemorySerializer wire;
	source.serialize(wire.oser);
	PlayerCheated target;
	target.leadershipBypass = true;
	target.serialize(wire.iser);
	EXPECT_FALSE(target.leadershipBypass.has_value());
}

