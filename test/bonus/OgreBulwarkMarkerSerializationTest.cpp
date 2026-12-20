/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "HistoricalOwnedBonusSnapshot.h"
#include "../serializer/PreCaravanWorldFixture.h"
#include "../../lib/battle/PassiveDivineMandateVanguard.h"
#include "../server/battles/BattleTestFixture.h"
#include "../server/battles/FullGameSnapshotTypes.h"
#include "../../lib/battle/NewHorizonsRangefinder.h"
#include "../../lib/battle/NewHorizonsMaintenanceSpecialties.h"
#include "../../lib/bonuses/BonusList.h"
#include "../../lib/entities/artifact/CArtifactInstance.h"
#include "../../lib/gameState/ReplayLog.h"
#include "../../lib/networkPacks/SetStackEffect.h"
#include "../../lib/networkPacks/SetRewardableConfiguration.h"
#include "../../lib/networkPacks/PacksForClient.h"
#include "../../lib/GameSettings.h"
#include "../../lib/serializer/CMemorySerializer.h"
#include "../../lib/mapping/CMap.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include <array>
#include <algorithm>

namespace
{
using Version = ESerializationVersion;
constexpr std::array<Version, 5> oldEpochs{{static_cast<Version>(1144), static_cast<Version>(1145),
	static_cast<Version>(1146), static_cast<Version>(1147), static_cast<Version>(1148)}};
Bonus ordinary()
{
	return {BonusDuration::PERMANENT, BonusType::STACKS_SPEED, BonusSource::OTHER, 7, BonusSourceID()};
}
bool isMarker(const Bonus & bonus)
{
	return newHorizonsMaintenanceSpecialties::isDefendRetaliationBonus(&bonus);
}
Bonus marker(int captured)
{
	Bonus result(BonusDuration::PERMANENT, BonusType::ADDITIONAL_RETALIATION, BonusSource::HERO_SPECIAL,
		captured, BonusSourceID(HeroTypeID(HeroTypeID::decode("core:krellion"))));
	result.stacking = "new-horizons:ordinary-creature-specialty:core:krellion";
	result.valType = BonusValueType::BASE_NUMBER;
	auto family = std::make_shared<CCreatureTypeLimiter>();
	family->creatureID = CreatureID(CreatureID::decode("core:ogre"));
	family->includeUpgrades = true;
	result.limiter = family;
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
	try { decode(); FAIL() << "Expected reserved Ogre Bulwark format rejection"; }
	catch(const std::runtime_error & error)
	{
		EXPECT_EQ(std::string(error.what()), "Unsupported Ogre Bulwark bonus format");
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
class OgreBulwarkMarkerSerializationTest : public BattleTestFixture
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
TEST_F(OgreBulwarkMarkerSerializationTest, DecodedMalformedReservedIdentityFailsAtDirectBonusGuard)
{
	startGame();
	auto source = marker(1);
	source.source = BonusSource::OTHER;
	source.stacking.front() = 'X'; // A valid unrelated legacy bonus until the wire identity is changed.
	CMemorySerializer wire;
	ASSERT_NO_THROW(wire.oser & source);
	const auto ordinaryBytes = wire.extractBuffer();
	CMemorySerializer valid(ordinaryBytes);
	Bonus unrelated;
	ASSERT_NO_THROW(valid.iser & unrelated);
	EXPECT_FALSE(isMarker(unrelated));
	// Construct malformed input without reimplementing Bonus's layout: change only
	// the unique equal-length stacking text in a real ordinary codec output.
	auto malformed = ordinaryBytes;
	std::vector<std::byte> text;
	for(const unsigned char ch : source.stacking) text.push_back(static_cast<std::byte>(ch));
	const auto at = std::search(malformed.begin(), malformed.end(), text.begin(), text.end());
	ASSERT_NE(at, malformed.end());
	ASSERT_EQ(std::search(at + text.size(), malformed.end(), text.begin(), text.end()), malformed.end());
	*at = static_cast<std::byte>('n');
	for(const auto epoch : {static_cast<Version>(1148), Version::CURRENT})
	{
		CMemorySerializer bad(malformed);
		bad.iser.version = epoch;
		Bonus decoded;
		try { bad.iser & decoded; FAIL() << "Expected malformed reserved provenance rejection"; }
		catch(const std::runtime_error & error)
		{
			EXPECT_EQ(std::string(error.what()), "Invalid Ogre Bulwark specialty provenance");
		}
	}
}
TEST_F(OgreBulwarkMarkerSerializationTest, CurrentReplayRoundTripsAndHistoricalOriginsRejectBeforeBonusDecode)
{
	startGame();
	for(const int captured : {0, 1})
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
		ASSERT_TRUE(isMarker(changes->toAdd.front().second.front()));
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
class OgreBulwarkOwnedWorldSerializationTest : public OgreBulwarkMarkerSerializationTest,
	public ::testing::WithParamInterface<OwnedLocation> {};
}

namespace
{
Bonus passiveVanguardRider(int mask)
{
	Bonus bonus(BonusDuration::N_TURNS, BonusType::NONE, BonusSource::HERO_COMMAND,
		mask, BonusSourceID(), BonusSubtypeID(BonusCustomSubtype(1)));
	bonus.stacking = "vanguard";
	bonus.valType = BonusValueType::BASE_NUMBER;
	bonus.turnsRemain = 2;
	return bonus;
}
}
TEST_F(OgreBulwarkMarkerSerializationTest, PassiveVanguardMalformedCurrentRecordIsRejectedByDirectCodec)
{
	startGame();
	for(const int malformed : {0, 1, 2})
	{
		auto bonus = passiveVanguardRider(1);
		if(malformed == 0) bonus.val = 0;
		if(malformed == 1) bonus.subtype = BonusSubtypeID(BonusCustomSubtype(0));
		if(malformed == 2) bonus.turnsRemain = 4;
		CMemorySerializer bytes;
		bytes.oser.version = Version::NEW_HORIZONS_PASSIVE_FACTION_SKILLS;
		EXPECT_THROW(bytes.oser & bonus, std::runtime_error);
		EXPECT_TRUE(bytes.extractBuffer().empty());
	}
}
