/*
 * CleaveStateSerializationTest.cpp, part of VCMI engine
 * Authors: listed in file AUTHORS in main folder
 * License: GNU General Public License v2.0 or later; see license.txt.
 */
#include "StdInc.h"
#include "../../../lib/CStack.h"
#include "../../../lib/serializer/CMemorySerializer.h"

namespace
{
constexpr auto cleaveStateFormat = ESerializationVersion::NEW_HORIZONS_CLEAVE_STATE;
constexpr auto formatBeforeCleaveState = ESerializationVersion::NEW_HORIZONS_MAGIC_SHOT_AND_GROUNDING;

// A bare descriptor needs no game data, so the format gate runs in every profile.
std::unique_ptr<CStack> cleaveRoundTrip(CStack & source, ESerializationVersion version)
{
	CMemorySerializer wire;
	wire.oser.version = wire.iser.version = version;
	wire.oser & source;
	auto restored = std::make_unique<CStack>();
	restored->cleaveUsedThisActivation = true; // a reused receiver must not keep an old flag
	wire.iser & *restored;
	return restored;
}
}

TEST(CleaveStateSerializationTest, StackDescriptorKeepsCleaveUseFromItsFormatOn)
{
	CStack source;
	for(const bool used : {true, false})
	{
		source.cleaveUsedThisActivation = used;
		EXPECT_EQ(cleaveRoundTrip(source, cleaveStateFormat)->cleaveUsedThisActivation, used);
		EXPECT_EQ(cleaveRoundTrip(source, ESerializationVersion::CURRENT)->cleaveUsedThisActivation, used);
	}
}

TEST(CleaveStateSerializationTest, OlderStreamLoadsUnusedAndOlderWriterRefusesHeldUse)
{
	CStack source;
	source.cleaveUsedThisActivation = false;
	EXPECT_FALSE(cleaveRoundTrip(source, formatBeforeCleaveState)->cleaveUsedThisActivation);

	source.cleaveUsedThisActivation = true;
	CMemorySerializer older;
	older.oser.version = formatBeforeCleaveState;
	EXPECT_THROW(older.oser & source, std::runtime_error);
	EXPECT_TRUE(older.extractBuffer().empty());
}
