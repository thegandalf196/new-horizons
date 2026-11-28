/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "../../lib/networkPacks/PacksForClientBattle.h"
#include "../../lib/serializer/CMemorySerializer.h"

namespace
{
BattleAttack rangedChainPacket(bool hop)
{
	BattleAttack result;
	result.battleID = result.attackerChanges.battleID = BattleID(4);
	result.stackAttacking = 7;
	result.flags = BattleAttack::SHOT;
	result.tile = BattleHex(10, 5);
	result.rangedChainOrigin = hop ? BattleHex(7, 5) : BattleHex::INVALID;
	BattleStackAttacked hit;
	hit.stackAttacked = 8;
	hit.attackerID = result.stackAttacking;
	hit.newState = UnitChanges(8, UnitChanges::EOperation::UPDATE);
	result.bsa.push_back(hit);
	return result;
}
}

TEST(RangedChainOriginSerialization, CurrentHopKeepsOriginalShooterAndDistinctOrigin)
{
	auto source = rangedChainPacket(true);
	CMemorySerializer wire;
	source.serialize(wire.oser);
	BattleAttack loaded;
	loaded.serialize(wire.iser);
	EXPECT_EQ(loaded.stackAttacking, 7);
	ASSERT_EQ(loaded.bsa.size(), 1);
	EXPECT_EQ(loaded.bsa.front().stackAttacked, 8);
	EXPECT_EQ(loaded.rangedChainOrigin, BattleHex(7, 5));
	EXPECT_EQ(loaded.tile, BattleHex(10, 5));
}

TEST(RangedChainOriginSerialization, OldWriterRejectsHopBeforePrefix)
{
	auto source = rangedChainPacket(true);
	CMemorySerializer wire;
	wire.oser.version = ESerializationVersion::NEW_HORIZONS_MARCH_LEFT;
	EXPECT_THROW(source.serialize(wire.oser), std::runtime_error);
	EXPECT_TRUE(wire.extractBuffer().empty());
}

TEST(RangedChainOriginSerialization, OldOrdinaryShotLoadsWithNoOrigin)
{
	auto source = rangedChainPacket(false);
	CMemorySerializer wire;
	wire.oser.version = wire.iser.version = ESerializationVersion::NEW_HORIZONS_MARCH_LEFT;
	source.serialize(wire.oser);
	auto loaded = rangedChainPacket(true);
	loaded.serialize(wire.iser);
	EXPECT_EQ(loaded.rangedChainOrigin, BattleHex::INVALID);
}

TEST(RangedChainOriginSerialization, InvalidHopShapesRejectBeforePrefix)
{
	for(int malformed = 0; malformed < 6; ++malformed)
	{
		auto source = rangedChainPacket(true);
		switch(malformed)
		{
			case 0: source.rangedChainOrigin = BattleHex::CASTLE_CENTRAL_TOWER; break;
			case 1: source.rangedChainOrigin = source.tile; break;
			case 2: source.flags = 0; break;
			case 3: source.flags |= BattleAttack::COUNTER; break;
			case 4: source.bsa.front().flags = BattleStackAttacked::SECONDARY; break;
			case 5: source.bsa.push_back(source.bsa.front()); break;
		}
		CMemorySerializer wire;
		EXPECT_THROW(source.serialize(wire.oser), std::runtime_error) << malformed;
		EXPECT_TRUE(wire.extractBuffer().empty()) << malformed;
	}
}
