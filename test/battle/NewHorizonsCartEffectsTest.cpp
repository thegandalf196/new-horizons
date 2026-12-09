/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "../../lib/battle/NewHorizonsCartEffects.h"
#include "../../lib/battle/CartEffectState.h"
#include "../../lib/battle/CartIgnition.h"
#include "../../lib/serializer/CMemorySerializer.h"
#include <limits>

// Faction-Cart-Mechanics (siege machine rework, 2026-12-08), at 0 and 60 Supply.
TEST(NewHorizonsCartEffects, StandingEffectsMatchTheRevisedFormulas)
{
	using namespace newHorizonsCartEffects;
	EXPECT_EQ(wagonSpeed(0), 1);
	EXPECT_EQ(wagonSpeed(59), 1);
	EXPECT_EQ(wagonSpeed(60), 2);
	EXPECT_EQ(drumAttack(0, 5), 5);
	EXPECT_EQ(drumAttack(60, 5), 8);
	EXPECT_EQ(drumAttack(60, 1), 1);
	EXPECT_EQ(drumAttack(60, 0), 0);
	EXPECT_EQ(prismBasisPoints(0), 2500);
	EXPECT_EQ(prismBasisPoints(60), 5500);
	EXPECT_EQ(prismBasisPoints(110), 8000);
	EXPECT_EQ(prismBasisPoints(std::numeric_limits<int>::max()), 8000);
	EXPECT_EQ(capacitorShredBasisPoints(0), 500);
	EXPECT_EQ(capacitorShredBasisPoints(60), 1100);
	EXPECT_EQ(forceArrowChanceBasisPoints(0), 1000);
	EXPECT_EQ(forceArrowChanceBasisPoints(60), 2500);
	EXPECT_EQ(hellforgeBasisPoints(0), 1500);
	EXPECT_EQ(hellforgeBasisPoints(60), 2400);
	EXPECT_EQ(obeliskGazeChanceBasisPoints(0), 2000);
	EXPECT_EQ(obeliskGazeChanceBasisPoints(60), 3200);
	EXPECT_EQ(venomBasisPoints(0), 500);
	EXPECT_EQ(venomBasisPoints(60), 800);
}

TEST(NewHorizonsCartEffects, PrismSuppressesOnlyTheVulnerabilityBonus)
{
	using namespace newHorizonsCartEffects;
	EXPECT_EQ(suppressVulnerability(100, 200, prismBasisPoints(60)), 145);
	EXPECT_EQ(suppressVulnerability(100, 200, prismBasisPoints(0)), 175);
	EXPECT_EQ(suppressVulnerability(100, 200, 0), 200);
	EXPECT_EQ(suppressVulnerability(100, 80, prismBasisPoints(60)), 80);
}

TEST(NewHorizonsCartEffects, ReliquarySoulsAreCappedByBattleStartSpellPower)
{
	using namespace newHorizonsCartEffects;
	EXPECT_EQ(reliquarySpellPower(30, 140, 60), 60);
	EXPECT_EQ(reliquarySpellPower(30, 140, 0), 30);
	EXPECT_EQ(reliquarySpellPower(100, 140, 60), 140);
	EXPECT_EQ(reliquarySpellPower(100, 140, 0), 70);
	EXPECT_EQ(reliquarySpellPower(0, 140, 60), 0);
	EXPECT_EQ(reliquarySpellPower(std::numeric_limits<int>::max(), std::numeric_limits<int>::max(), std::numeric_limits<int>::max()),
		std::numeric_limits<int>::max());
}

TEST(NewHorizonsCartEffects, FractionsFloorOnlyFinalResultAndDoNotOverflow)
{
	using namespace newHorizonsCartEffects;
	EXPECT_EQ(fraction(39, venomBasisPoints(60)), 3);
	EXPECT_EQ(fraction(0, 10000), 0);
	EXPECT_EQ(fraction(-1, 10000), 0);
	EXPECT_EQ(fraction(100, -1), 0);
	EXPECT_EQ(fraction(std::numeric_limits<int64_t>::max(), 10000), std::numeric_limits<int64_t>::max());
	EXPECT_EQ(fraction(std::numeric_limits<int64_t>::max(), 20000), std::numeric_limits<int64_t>::max());
}

namespace
{
std::vector<std::byte> encodeCartState(newHorizonsCartEffects::State state, ESerializationVersion version)
{
	CMemorySerializer memory; memory.oser.version = version;
	memory.oser & state;
	return memory.extractBuffer();
}
newHorizonsCartEffects::State decodeCartState(const std::vector<std::byte> & bytes, ESerializationVersion version)
{
	newHorizonsCartEffects::State result;
	result.reliquarySouls = 99; // must be replaced or reset by the load
	CMemorySerializer reader(bytes); reader.iser.version = version;
	reader.iser & result;
	return result;
}
}

TEST(NewHorizonsCartEffects, StandingCartStateRoundTripsAndDropsRetiredReceipts)
{
	newHorizonsCartEffects::State state;
	state.reliquarySouls = 30;
	state.reliquaryBaseSpellPower = 140;
	state.ballistaHitRound = 3;
	EXPECT_EQ(decodeCartState(encodeCartState(state, ESerializationVersion::CURRENT), ESerializationVersion::CURRENT), state);

	constexpr auto previous = ESerializationVersion::NEW_HORIZONS_SUPPORT_MACHINE_MARKERS;
	EXPECT_THROW(encodeCartState(state, previous), std::runtime_error);
	state.reliquarySouls = state.reliquaryBaseSpellPower = 0;
	const auto legacy = decodeCartState(encodeCartState(state, previous), previous);
	EXPECT_EQ(legacy, state); // retired Quiver, Capacitor and Reliquary receipts are read and discarded
	EXPECT_EQ(legacy.reliquarySouls, 0);
}

TEST(NewHorizonsCartEffects, CartIgnitionStateRoundTripsAndRefusesOlderFormats)
{
	battle::CartIgnitionState ignition;
	EXPECT_TRUE(ignition.empty());
	EXPECT_TRUE(ignition.apply(BattleHex(90), 45, 7));
	EXPECT_FALSE(ignition.apply(BattleHex(91), 30, 8)); // weaker hit keeps stronger ignition
	EXPECT_EQ(ignition.hex, BattleHex(90));
	EXPECT_EQ(ignition.damage, 45);
	EXPECT_TRUE(ignition.apply(BattleHex(91), 60, 8)); // stronger hit replaces
	ignition.beginActivation(false);
	EXPECT_TRUE(ignition.armed);

	CMemorySerializer memory;
	memory.oser.version = ESerializationVersion::CURRENT;
	memory.oser & ignition;
	auto bytes = memory.extractBuffer();

	battle::CartIgnitionState decoded;
	CMemorySerializer reader(bytes);
	reader.iser.version = ESerializationVersion::CURRENT;
	reader.iser & decoded;
	EXPECT_EQ(decoded, ignition);

	CMemorySerializer older;
	older.oser.version = ESerializationVersion::NEW_HORIZONS_ELEMENTAL_TIDES;
	EXPECT_THROW(older.oser & ignition, std::runtime_error);
}
