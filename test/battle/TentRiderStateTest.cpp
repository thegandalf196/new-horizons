/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "../../lib/battle/TentRiderState.h"
#include "../../lib/battle/NewHorizonsTentRiders.h"
#include "../../lib/json/JsonNode.h"
#include "../../lib/serializer/CMemorySerializer.h"
#include <limits>

TEST(TentRiderState, PainReturnUsesOneStrongerSharedOutcomeAndSaturatesSafely)
{
	using namespace newHorizonsEquipment;
	EXPECT_EQ(tentPainReturnDamage(0, 1900), 0);
	EXPECT_EQ(tentPainReturnDamage(25, 1900), 4);
	EXPECT_EQ(tentPainReturnDamage(std::numeric_limits<int64_t>::max(), std::numeric_limits<int64_t>::max()),
		std::numeric_limits<int64_t>::max());
	const TentFireShieldProfile profile{2000, 1900};
	EXPECT_EQ(tentFireShieldReturnDamage(profile, 20, 100, 200, true), 20);
	EXPECT_EQ(tentFireShieldReturnDamage(profile, 20, 0, 200, true), 3);
	EXPECT_EQ(tentFireShieldReturnDamage(profile, 20, 0, 200, false), 0);
}

TEST(TentRiderState, PrototypeValuesKeepFractionalPercentagesUntilDamageResolution)
{
	const auto grove = newHorizonsEquipment::tentRiderGrant(FactionID::RAMPART, 60);
	const auto ward = newHorizonsEquipment::tentRiderGrant(FactionID::TOWER, 60);
	const auto altar = newHorizonsEquipment::tentRiderGrant(FactionID::INFERNO, 25);
	const auto apothecary = newHorizonsEquipment::tentRiderGrant(FactionID::DUNGEON, 60);
	const auto yurt = newHorizonsEquipment::tentRiderGrant(FactionID::STRONGHOLD, 60);
	const auto hut = newHorizonsEquipment::tentRiderGrant(FactionID::FORTRESS, 60);
	const auto sanctuary = newHorizonsEquipment::tentRiderGrant(FactionID::CONFLUX, 60);
	EXPECT_EQ(grove.grovePendingHP, 28);
	EXPECT_EQ(ward.wardRemainingHP, 68);
	EXPECT_EQ(altar.painReturnBasisPoints, 1375);
	EXPECT_EQ(apothecary.apothecaryBasisPoints, 2200);
	EXPECT_EQ(yurt.yurtBasisPoints, 1700);
	EXPECT_EQ(hut.hutReductionBasisPoints, 1520);
	EXPECT_EQ(sanctuary.sanctuaryBasisPoints, 2200);
	EXPECT_EQ(newHorizonsEquipment::tentRiderGrant(FactionID::DUNGEON, 450).apothecaryBasisPoints, 10000);
	EXPECT_EQ(newHorizonsEquipment::tentRiderGrant(FactionID::CONFLUX, 325).sanctuaryBasisPoints, 7500);
}

TEST(TentRiderState, ReapplicationKeepsOneLargestPendingBenefit)
{
	battle::TentRiderState state;
	EXPECT_TRUE(newHorizonsEquipment::grantTentRider(state,
		newHorizonsEquipment::tentRiderGrant(FactionID::RAMPART, 60)));
	EXPECT_FALSE(newHorizonsEquipment::grantTentRider(state,
		newHorizonsEquipment::tentRiderGrant(FactionID::RAMPART, 25)));
	EXPECT_EQ(state.grovePendingHP, 28);
	EXPECT_TRUE(newHorizonsEquipment::grantTentRider(state,
		newHorizonsEquipment::tentRiderGrant(FactionID::RAMPART, 100)));
	EXPECT_EQ(state.beginNormal(false), 40);
	EXPECT_EQ(state.beginNormal(true), 0);
	EXPECT_EQ(state.beginNormal(false), 0);
}

TEST(TentRiderState, NormalSlotExpiresProtectionAndArmsOutgoingEffectsOnce)
{
	battle::TentRiderState state;
	state.grovePendingHP = 28;
	state.wardRemainingHP = 68;
	state.painReturnBasisPoints = 1900;
	state.apothecaryBasisPoints = 2200;
	state.yurtBasisPoints = 1700;
	state.hutReductionBasisPoints = 1520;
	state.sanctuaryBasisPoints = 2200;
	state.beginExtra();
	EXPECT_EQ(state.wardRemainingHP, 68);
	EXPECT_FALSE(state.outgoingArmed);
	EXPECT_EQ(state.beginNormal(false), 28);
	EXPECT_EQ(state.wardRemainingHP, 0);
	EXPECT_EQ(state.painReturnBasisPoints, 0);
	EXPECT_EQ(state.hutReductionBasisPoints, 0);
	EXPECT_EQ(state.sanctuaryBasisPoints, 0);
	EXPECT_TRUE(state.outgoingArmed);
	EXPECT_TRUE(state.normalActivation);
	state.completeNormal(true);
	EXPECT_EQ(state.apothecaryBasisPoints, 2200);
	state.beginExtra();
	state.completeNormal(false);
	EXPECT_EQ(state.yurtBasisPoints, 1700);
	EXPECT_EQ(state.beginNormal(true), 0);
	state.completeNormal(false);
	EXPECT_EQ(state.apothecaryBasisPoints, 0);
	EXPECT_EQ(state.yurtBasisPoints, 0);
	EXPECT_TRUE(state.empty());
}

TEST(TentRiderState, WaitDoesNotTickNewPendingGroveHealingOrExpireProtection)
{
	battle::TentRiderState state;
	state.grovePendingHP = 28;
	state.wardRemainingHP = 68;
	EXPECT_EQ(state.beginNormal(true), 0);
	EXPECT_EQ(state.grovePendingHP, 28);
	EXPECT_EQ(state.wardRemainingHP, 68);
	EXPECT_EQ(state.beginNormal(false), 28);
	EXPECT_EQ(state.wardRemainingHP, 0);
}

TEST(TentRiderState, RoundEndExpiresOnlyUnusedOutgoingPreparation)
{
	battle::TentRiderState state;
	state.apothecaryBasisPoints = 2200;
	state.yurtBasisPoints = 1700;
	state.grovePendingHP = 28;
	state.wardRemainingHP = 68;
	state.endRound();
	EXPECT_EQ(state.apothecaryBasisPoints, 0);
	EXPECT_EQ(state.yurtBasisPoints, 0);
	EXPECT_EQ(state.grovePendingHP, 28);
	EXPECT_EQ(state.wardRemainingHP, 68);
}

TEST(TentRiderState, WardSpendsAtMostOneIncomingDamagePool)
{
	battle::TentRiderState state;
	state.wardRemainingHP = 68;
	int64_t first = 20;
	EXPECT_EQ(state.absorbHostileSpell(first), 20);
	EXPECT_EQ(first, 0);
	EXPECT_EQ(state.wardRemainingHP, 48);
	int64_t second = 80;
	EXPECT_EQ(state.absorbHostileSpell(second), 48);
	EXPECT_EQ(second, 32);
	EXPECT_EQ(state.wardRemainingHP, 0);
}

TEST(TentRiderState, TypedPacketPreflightRejectsMalformedAndOutOfRangeValues)
{
	JsonNode absent;
	EXPECT_TRUE(battle::parseTentRiderUnitState(absent).empty());
	JsonNode packet;
	packet["state"]["tentWardRemainingHP"].Integer() = 68;
	EXPECT_EQ(battle::parseTentRiderUnitState(packet).wardRemainingHP, 68);
	packet["state"]["tentApothecaryBP"].Integer() = 10001;
	EXPECT_THROW(battle::parseTentRiderUnitState(packet), std::runtime_error);
	packet["state"].Struct().erase("tentApothecaryBP");
	packet["state"]["tentSelectedAttack"].Bool() = true;
	EXPECT_THROW(battle::parseTentRiderUnitState(packet), std::runtime_error);
	packet["state"]["tentOutgoingArmed"].Bool() = true;
	EXPECT_NO_THROW(battle::parseTentRiderUnitState(packet));
	packet["state"]["tentWardRemainingHP"].String() = "68";
	EXPECT_THROW(battle::parseTentRiderUnitState(packet), std::runtime_error);
}

TEST(TentRiderState, CurrentBinaryRoundTripPreservesEveryFieldAndOlderWriterRefusesBeforePrefix)
{
	battle::TentRiderState source;
	source.grovePendingHP = 28;
	source.wardRemainingHP = 68;
	source.painReturnBasisPoints = 1900;
	source.apothecaryBasisPoints = 2200;
	source.yurtBasisPoints = 1700;
	source.hutReductionBasisPoints = 1520;
	source.sanctuaryBasisPoints = 2200;
	source.outgoingArmed = true;
	source.normalActivation = true;
	source.selectedAttack = true;
	source.primaryTarget = 17;
	CMemorySerializer current;
	current.oser & source;
	battle::TentRiderState decoded;
	current.iser & decoded;
	EXPECT_EQ(decoded, source);
	CMemorySerializer old;
	old.oser.version = ESerializationVersion::NEW_HORIZONS_DUNGEON_SPECIALTIES;
	EXPECT_THROW(old.oser & source, std::runtime_error);
	EXPECT_TRUE(old.extractBuffer().empty());
}
