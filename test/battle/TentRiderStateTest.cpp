/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "../../lib/battle/TentRiderState.h"
#include "../../lib/battle/NewHorizonsTentRiders.h"
#include "../../lib/battle/tentActions/TentActionRules.h"
#include "../../lib/json/JsonNode.h"
#include "../../lib/serializer/CMemorySerializer.h"
#include <limits>

namespace
{
battle::TentRiderState tentTonicStateFixture(int32_t basisPoints, int64_t cap, bool armed = false)
{
	battle::TentRiderState result;
	result.tonicBasisPoints = basisPoints;
	result.tonicCapHP = cap;
	result.tonicArmed = armed;
	return result;
}
}

TEST(TentRiderState, ActionFormulasFollowTheHandoff)
{
	using namespace tentActions;
	EXPECT_EQ(hospitallerTreatment(0), 60);
	EXPECT_EQ(hospitallerTreatment(60), 180);
	EXPECT_EQ(arcaneWardMana(0), 1);
	EXPECT_EQ(arcaneWardMana(19), 1);
	EXPECT_EQ(arcaneWardMana(20), 2);
	EXPECT_EQ(arcaneWardMana(60), 4);
	EXPECT_EQ(witchHutTreatment(60), 90);
	EXPECT_EQ(witchHutSpellPower(60), 60);
	EXPECT_EQ(yurtTonicBasisPoints(0), 3500);
	EXPECT_EQ(yurtTonicBasisPoints(60), 5000);
	EXPECT_EQ(yurtTonicCap(0), 65);
	EXPECT_EQ(yurtTonicCap(60), 200);
	EXPECT_THROW(hospitallerTreatment(-1), std::invalid_argument);
	EXPECT_EQ(kindOf(FactionID::CASTLE), Kind::HOSPITALLER);
	EXPECT_EQ(kindOf(FactionID::RAMPART), Kind::GROVE_SANCTUARY);
	EXPECT_EQ(kindOf(FactionID::TOWER), Kind::ARCANE_WARD);
	EXPECT_EQ(kindOf(FactionID::INFERNO), Kind::PAIN_ALTAR);
	EXPECT_EQ(kindOf(FactionID::NECROPOLIS), Kind::EMBALMERS_PAVILION);
	EXPECT_EQ(kindOf(FactionID::DUNGEON), Kind::SHADOW_APOTHECARY);
	EXPECT_EQ(kindOf(FactionID::STRONGHOLD), Kind::SHAMAN_TONIC);
	EXPECT_EQ(kindOf(FactionID::FORTRESS), Kind::WITCH_HUT);
	EXPECT_EQ(kindOf(FactionID::CONFLUX), Kind::ELEMENTAL_SANCTUARY);
	EXPECT_EQ(kindOf(FactionID::NONE), Kind::PLAIN_TREATMENT);
	EXPECT_EQ(grovePerStack(0), 25);
	EXPECT_EQ(grovePerStack(60), 79);
	EXPECT_EQ(grovePool(0), 75);
	EXPECT_EQ(grovePool(60), 225);
	EXPECT_EQ(painAltarBudget(0), 80);
	EXPECT_EQ(painAltarBudget(60), 230);
	EXPECT_EQ(painAltarSacrifice(0), 0);
	EXPECT_EQ(painAltarSacrifice(1), 1);
	EXPECT_EQ(painAltarSacrifice(230), 154);
	EXPECT_EQ(painAltarMaxAffordableRestore(154), 231);
	EXPECT_EQ(embalmerFumes(0), 20);
	EXPECT_EQ(embalmerFumes(60), 65);
	EXPECT_EQ(shadowApothecaryTreatment(0), 25);
	EXPECT_EQ(shadowApothecaryTreatment(60), 79);
	EXPECT_EQ(shadowApothecaryRange(0), 1);
	EXPECT_EQ(shadowApothecaryRange(60), 3);
	EXPECT_EQ(elementalSanctuaryPrimary(0), 40);
	EXPECT_EQ(elementalSanctuaryPrimary(60), 130);
	EXPECT_EQ(elementalSanctuarySecondary(0), 30);
	EXPECT_EQ(elementalSanctuarySecondary(60), 105);
	EXPECT_EQ(opposingElementalFamily(1), 8);
	EXPECT_EQ(opposingElementalFamily(8), 1);
	EXPECT_EQ(opposingElementalFamily(2), 4);
	EXPECT_EQ(opposingElementalFamily(4), 2);
}

TEST(TentRiderState, TonicGrantScalesWithOutputAndSpecialtiesAndKeepsTheStrongerParts)
{
	using newHorizonsEquipment::tentTonicGrant;
	EXPECT_EQ(tentTonicGrant(60, 100), tentTonicStateFixture(5000, 200));
	EXPECT_EQ(tentTonicGrant(60, 50), tentTonicStateFixture(2500, 100));
	EXPECT_EQ(tentTonicGrant(60, 100, 120), tentTonicStateFixture(6000, 240));
	EXPECT_TRUE(tentTonicGrant(60, 0).empty());
	auto current = tentTonicStateFixture(4000, 300);
	EXPECT_TRUE(newHorizonsEquipment::grantTentTonic(current, tentTonicStateFixture(5000, 200)));
	EXPECT_EQ(current, tentTonicStateFixture(5000, 300));
	EXPECT_FALSE(newHorizonsEquipment::grantTentTonic(current, tentTonicStateFixture(5000, 200)));
}

TEST(TentRiderState, TonicRestorationIsTheArmedShareUpToTheCap)
{
	EXPECT_EQ(newHorizonsEquipment::tentTonicRestoration(tentTonicStateFixture(5000, 200, true), 100), 50);
	EXPECT_EQ(newHorizonsEquipment::tentTonicRestoration(tentTonicStateFixture(5000, 200, true), 1000), 200);
	EXPECT_EQ(newHorizonsEquipment::tentTonicRestoration(tentTonicStateFixture(5000, 200, false), 100), 0);
	EXPECT_EQ(newHorizonsEquipment::tentTonicRestoration(tentTonicStateFixture(100000, std::numeric_limits<int64_t>::max(), true),
		std::numeric_limits<int64_t>::max()), std::numeric_limits<int64_t>::max());
}

TEST(TentRiderState, TonicArmsAtTheNextNormalActivationAndEndsWithIt)
{
	auto state = tentTonicStateFixture(5000, 200);
	state.beginExtra();
	EXPECT_FALSE(state.tonicArmed);
	state.completeNormal(false);
	EXPECT_EQ(state, tentTonicStateFixture(5000, 200)) << "An unarmed tonic waits for its normal activation";
	state.endRound();
	EXPECT_EQ(state, tentTonicStateFixture(5000, 200)) << "An unarmed tonic is held across rounds";
	state.beginNormal(false);
	EXPECT_TRUE(state.tonicArmed);
	state.completeNormal(true);
	EXPECT_TRUE(state.tonicArmed) << "Wait keeps the armed tonic for the resumed activation";
	state.beginNormal(true);
	EXPECT_TRUE(state.tonicArmed);
	state.completeNormal(false);
	EXPECT_TRUE(state.empty()) << "An unused tonic is discarded after its activation";
	state = tentTonicStateFixture(5000, 200, true);
	state.endRound();
	EXPECT_TRUE(state.empty());
}

TEST(TentRiderState, TypedPacketPreflightRejectsMalformedAndOutOfRangeValues)
{
	JsonNode absent;
	EXPECT_TRUE(battle::parseTentRiderUnitState(absent).empty());
	JsonNode packet;
	packet["state"]["tentTonicBP"].Integer() = 5000;
	packet["state"]["tentTonicCapHP"].Integer() = 200;
	EXPECT_EQ(battle::parseTentRiderUnitState(packet), tentTonicStateFixture(5000, 200));
	EXPECT_TRUE(battle::hasTentRiderUnitState(packet));
	packet["state"]["tentTonicArmed"].Bool() = true;
	EXPECT_EQ(battle::parseTentRiderUnitState(packet), tentTonicStateFixture(5000, 200, true));
	packet["state"]["tentTonicBP"].Integer() = 100001;
	EXPECT_THROW(battle::parseTentRiderUnitState(packet), std::runtime_error);
	packet["state"]["tentTonicBP"].Integer() = 0;
	EXPECT_THROW(battle::parseTentRiderUnitState(packet), std::runtime_error);
	packet["state"]["tentTonicBP"].String() = "5000";
	EXPECT_THROW(battle::parseTentRiderUnitState(packet), std::runtime_error);
	JsonNode retired;
	retired["state"]["tentWardRemainingHP"].Integer() = 68;
	EXPECT_TRUE(battle::parseTentRiderUnitState(retired).empty()) << "Retired rider keys are ignored";
}

TEST(TentRiderState, CurrentBinaryRoundTripPreservesTheTonicAndOlderWritersRefuseIt)
{
	const auto source = tentTonicStateFixture(5000, 200, true);
	CMemorySerializer current;
	current.oser & source;
	battle::TentRiderState decoded;
	current.iser & decoded;
	EXPECT_EQ(decoded, source);
	CMemorySerializer old;
	old.oser.version = ESerializationVersion::NEW_HORIZONS_SUPPORT_MACHINE_MARKERS;
	auto copy = source;
	EXPECT_THROW(old.oser & copy, std::runtime_error);
	EXPECT_TRUE(old.extractBuffer().empty());
}

TEST(TentRiderState, OldRiderDataIsReadAndDiscardedWithoutShiftingTheStream)
{
	CMemorySerializer old;
	old.oser.version = ESerializationVersion::NEW_HORIZONS_SUPPORT_MACHINE_MARKERS;
	old.iser.version = ESerializationVersion::NEW_HORIZONS_SUPPORT_MACHINE_MARKERS;
	int64_t grove = 28, ward = 68;
	int32_t pain = 1900, apothecary = 2200, yurt = 1700, hut = 1520, sanctuary = 2200;
	bool armed = true, normal = true, selected = true;
	uint32_t target = 17, sentinel = 0xC1C1C1C1;
	old.oser & grove & ward & pain & apothecary & yurt & hut & sanctuary & armed & normal & selected & target & sentinel;
	battle::TentRiderState decoded = tentTonicStateFixture(5000, 200);
	uint32_t trailing = 0;
	old.iser & decoded & trailing;
	EXPECT_TRUE(decoded.empty());
	EXPECT_EQ(trailing, sentinel);

	CMemorySerializer empty;
	empty.oser.version = ESerializationVersion::NEW_HORIZONS_SUPPORT_MACHINE_MARKERS;
	empty.iser.version = ESerializationVersion::NEW_HORIZONS_SUPPORT_MACHINE_MARKERS;
	battle::TentRiderState none;
	empty.oser & none & sentinel;
	int64_t first = -1, second = -1;
	empty.iser & first & second;
	EXPECT_EQ(first, 0);
	EXPECT_EQ(second, 0) << "An older writer emits the empty retired layout";
}
