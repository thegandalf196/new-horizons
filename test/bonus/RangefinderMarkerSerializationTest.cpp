/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "HistoricalOwnedBonusSnapshot.h"
#include "../serializer/PreCaravanWorldFixture.h"
#include "../server/battles/BattleTestFixture.h"
#include "../server/battles/FullGameSnapshotTypes.h"
#include "../../lib/battle/NewHorizonsRangefinder.h"
#include "../../lib/bonuses/BonusList.h"
#include "../../lib/entities/artifact/CArtifactInstance.h"
#include "../../lib/gameState/ReplayLog.h"
#include "../../lib/networkPacks/SetStackEffect.h"
#include "../../lib/networkPacks/SetRewardableConfiguration.h"
#include "../../lib/networkPacks/PacksForClient.h"
#include "../../lib/GameSettings.h"
#include "../../lib/serializer/CMemorySerializer.h"
#include <array>
#include <algorithm>

namespace rangefinderMarkerSerializationTest
{

namespace
{
using Version = ESerializationVersion;
constexpr std::array<Version, 4> oldEpochs{{static_cast<Version>(1144), static_cast<Version>(1145),
	static_cast<Version>(1146), static_cast<Version>(1147)}};
Bonus ordinary()
{
	return {BonusDuration::PERMANENT, BonusType::STACKS_SPEED, BonusSource::OTHER, 7, BonusSourceID()};
}
Bonus marker(int captured)
{
	Bonus result(BonusDuration::PERMANENT, BonusType::LIMITED_SHOOTING_RANGE, BonusSource::HERO_SPECIAL,
		255, BonusSourceID(HeroTypeID(HeroTypeID::decode("core:christian"))));
	result.stacking = "new-horizons:ordinary-creature-specialty:core:christian";
	result.valType = BonusValueType::BASE_NUMBER;
	auto family = std::make_shared<CCreatureTypeLimiter>();
	family->creatureID = CreatureID(CreatureID::decode("core:ballista"));
	family->includeUpgrades = true;
	result.limiter = family;
	newHorizonsRangefinder::configureEnvelope(result, captured);
	return result;
}
std::shared_ptr<BonusParameters> effects(std::shared_ptr<const Bonus> child)
{
	BonusParametersOnCombatEvent event;
	event.effects.push_back(BonusParametersOnCombatEvent::CombatEffectBonus{child, false});
	return std::make_shared<BonusParameters>(event);
}
template<class Decode> void expectMarkerRefusal(Decode decode)
{
	try { decode(); FAIL() << "Expected reserved Rangefinder format rejection"; }
	catch(const std::runtime_error & error)
	{
		EXPECT_EQ(std::string(error.what()), "Unsupported Rangefinder envelope bonus format");
	}
}
template<class T> void oldPrefixRejected(T & source)
{
	for(const auto epoch : oldEpochs)
	{
		CMemorySerializer wire;
		wire.oser.version = epoch;
		expectMarkerRefusal([&] { wire.oser & source; });
		EXPECT_TRUE(wire.extractBuffer().empty());
	}
}
class RangefinderMarkerSerializationTest : public BattleTestFixture
{
protected:
	bool plainWorld = false;
	void mapLoaded(CMap * loaded) override
	{
		BattleTestFixture::mapLoaded(loaded);
		if(plainWorld)
		{
			historicalWorldTest::preparePlainWorld(*loaded);
			return;
		}
		JsonNode rules(JsonPath::builtin("config/newHorizonsHeroes"));
		// Isolate the actual owned bonus guard from captured specialty admission.
		rules["additionalSpecialties"].Struct().erase("ordinaryCreatureSpecialties");
		rules.setOverrideFlag(true);
		loaded->overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS, rules);
	}
	template<class T> void currentRoundtrip(T & source)
	{
		CMemorySerializer wire;
		wire.iser.cb = gameState().get();
		ASSERT_NO_THROW(wire.oser & source);
		T restored;
		ASSERT_NO_THROW(wire.iser & restored);
	}
};
TEST_F(RangefinderMarkerSerializationTest, DecodedMalformedReservedIdentityFailsAtDirectBonusGuard)
{
	startGame();
	auto source = marker(12);
	source.source = BonusSource::OTHER;
	source.stacking.front() = 'X'; // A valid unrelated legacy bonus until the wire identity is changed.
	CMemorySerializer wire;
	ASSERT_NO_THROW(wire.oser & source);
	const auto ordinaryBytes = wire.extractBuffer();
	CMemorySerializer valid(ordinaryBytes);
	Bonus unrelated;
	ASSERT_NO_THROW(valid.iser & unrelated);
	EXPECT_FALSE(newHorizonsRangefinder::isEnvelope(unrelated));
	// Construct malformed input without reimplementing Bonus's layout: change only
	// the unique equal-length stacking text in a real ordinary codec output.
	auto malformed = ordinaryBytes;
	std::vector<std::byte> text;
	for(const unsigned char ch : source.stacking) text.push_back(static_cast<std::byte>(ch));
	const auto at = std::search(malformed.begin(), malformed.end(), text.begin(), text.end());
	ASSERT_NE(at, malformed.end());
	ASSERT_EQ(std::search(at + text.size(), malformed.end(), text.begin(), text.end()), malformed.end());
	*at = static_cast<std::byte>('n');
	for(const auto epoch : {static_cast<Version>(1147), Version::CURRENT})
	{
		CMemorySerializer bad(malformed);
		bad.iser.version = epoch;
		Bonus decoded;
		try { bad.iser & decoded; FAIL() << "Expected malformed reserved provenance rejection"; }
		catch(const std::runtime_error & error)
		{
			EXPECT_EQ(std::string(error.what()), "Invalid Rangefinder envelope provenance");
		}
	}
}
TEST_F(RangefinderMarkerSerializationTest, CurrentReplayRoundTripsAndHistoricalOriginsRejectBeforeBonusDecode)
{
	startGame();
	for(const int captured : {0, 12})
	{
		SetStackEffect packet;
		packet.battleID = BattleID(0);
		packet.toAdd.push_back({1, {marker(captured)}});
		auto payload = ReplayPackSerializer::write(packet);
		EXPECT_EQ(payload.version, Version::CURRENT);
		auto decoded = ReplayPackSerializer::read(payload, gameState().get());
		const auto * changes = dynamic_cast<SetStackEffect *>(decoded.get());
		ASSERT_NE(changes, nullptr);
		ASSERT_EQ(changes->toAdd.size(), 1u);
		ASSERT_FALSE(changes->toAdd.front().second.empty());
		ASSERT_TRUE(newHorizonsRangefinder::isEnvelope(changes->toAdd.front().second.front()));
		for(const auto epoch : oldEpochs)
		{
			payload.version = epoch;
			const auto before = payload;
			try { ReplayPackSerializer::read(payload, gameState().get()); FAIL() << "Unsupported replay origin must reject"; }
			catch(const std::runtime_error & error)
			{ EXPECT_EQ(std::string(error.what()), "Unsupported replay payload encoding version"); }
			EXPECT_EQ(payload, before);
		}
	}
}


enum class OwnedLocation { HERO, SLOT, PLAYER, PLAYER_BATTLE, TEAM, GLOBAL, POOL, ARTIFACT };
class RangefinderOwnedWorldSerializationTest : public RangefinderMarkerSerializationTest,
	public ::testing::WithParamInterface<OwnedLocation> {};
}
}
