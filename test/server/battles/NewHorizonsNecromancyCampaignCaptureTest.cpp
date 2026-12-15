/*
 * NewHorizonsNecromancyCampaignCaptureTest.cpp, part of VCMI engine
 * License: GNU General Public License v2.0 or later; see license.txt
 */
#include "StdInc.h"
#include "BattleTestFixture.h"
#include "HistoricalLeadershipOrderRules.h"
#include "../../hero/HistoricalCapabilityRules.h"
#include "../../hero/HistoricalHeroEpochFixture.h"
#include "../../hero/HistoricalNecromancyCodec.h"
#include "../../serializer/PreCaravanWorldFixture.h"
#include "../../../lib/entities/hero/NewHorizonsPerkRules.h"
#include "../../../lib/GameSettings.h"
#include "../../../lib/StartInfo.h"
#include "../../../lib/campaign/CampaignState.h"
#include "../../../lib/entities/hero/NewHorizonsNecromancyPolicy.h"
#include "../../../lib/entities/hero/NewHorizonsSpecialtySerialization.h"
#include "../../../lib/mapObjects/CGHeroInstance.h"
#include "../../../lib/mapping/CMap.h"
#include "../../../lib/mapping/CMapInfo.h"
#include "../../../lib/networkPacks/PacksForLobby.h"
#include "../../../lib/serializer/CMemorySerializer.h"
#include "../../../lib/spells/NewHorizonsMagic.h"
#include "../../../lib/spells/NewHorizonsSorceryRevision.h"

#include <type_traits>

namespace
{
// Inject one captured hero through the real typed codec, without exposing the
// private campaign pools or relaxing production validation.
struct CampaignPolicyPoolWriter
{
	using Version = ESerializationVersion;
	CMemorySerializer & wire;
	JsonNode hero;
	bool global;
	bool saving = true;
	bool hasFeature(Version feature) const { return wire.oser.hasFeature(feature); }
	template<typename T> CampaignPolicyPoolWriter & operator&(T & value)
	{
		if constexpr(std::is_same_v<T, std::map<CampaignScenarioID, std::vector<JsonNode>>>)
		{
			auto pool = value;
			if(!global)
				pool[CampaignScenarioID(0)] = {hero};
			wire.oser & pool;
		}
		else if constexpr(std::is_same_v<T, std::map<HeroTypeID, JsonNode>>)
		{
			auto pool = value;
			if(global)
				pool[HeroTypeID(0)] = hero;
			wire.oser & pool;
		}
		else
			wire.oser & value;
		return *this;
	}
};

template<typename T>
void refusesCampaignBeforePrefix(T & value)
{
	for(const auto version : {ESerializationVersion::NEW_HORIZONS_REVISED_ORDERS,
		ESerializationVersion::NEW_HORIZONS_SKELETON_NECROMANCY})
	{
		CMemorySerializer old;
		old.oser.version = version;
		try
		{
			value.serialize(old.oser);
			FAIL() << "Expected captured Necromancy policy rejection";
		}
		catch(const std::runtime_error & error)
		{
			EXPECT_STREQ(error.what(), "Cannot discard captured Necromancy policy");
		}
		EXPECT_TRUE(old.extractBuffer().empty());
	}
}
}

class NewHorizonsNecromancyCampaignCaptureTest : public BattleTestFixture
{
protected:
	void mapLoaded(CMap * map) override
	{
		TinyMapGameTest::mapLoaded(map);
		const auto installed = map->getSettings().getValue(EGameSettings::HEROES_NEW_HORIZONS);
		auto magic = map->getSettings().getValue(EGameSettings::MAGIC_NEW_HORIZONS);
		ASSERT_EQ(installed.Struct().count("genieSageSpecialties"), 1u);
		ASSERT_EQ(installed["additionalSpecialties"].Struct().count("ordinaryCreatureSpecialties"), 1u);
		historicalWorldTest::preparePlainWorld(*map);
		map->overrideGameSetting(EGameSettings::COMBAT_HERO_COMMANDS, historicalLeadershipOrderRules());
		map->overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS_CAPABILITIES, historicalCapabilityRulesV4());

		// Start with the complete Recovery capture, then restore the remaining
		// riders and The Chosen that Revised Orders already supported.
		auto heroes = historicalHeroFixture::rules(ESerializationVersion::NEW_HORIZONS_RECOVERY_SPECIALTIES);
		heroes["chosenSpecialties"] = installed["chosenSpecialties"];
		heroes["learningExchangeSpecialties"] = installed["learningExchangeSpecialties"];
		auto & seer = heroes["swampSeerSpecialty"];
		seer["version"].Integer() = 1;
		seer["learningPercentPerLevel"].Integer() = 5;
		seer["learningMaximumPercent"].Integer() = 100;
		seer["studyExperiencePerMagicPrimaryPoint"].Integer() = 250;
		auto & reclamation = heroes["reclamationSpecialty"];
		reclamation["version"].Integer() = 1;
		reclamation["conversionPercentPerLevel"].Integer() = 5;
		reclamation["conversionMaximumPercent"].Integer() = 100;
		ASSERT_FALSE(heroes.Struct().contains("genieSageSpecialties"));
		ASSERT_FALSE(heroes["additionalSpecialties"].Struct().contains("ordinaryCreatureSpecialties"));
		ASSERT_FALSE(heroes["additionalSpecialties"].Struct().contains("preparedCreatureSpecialties"));
		CMemorySerializer oldest;
		oldest.oser.version = ESerializationVersion::NEW_HORIZONS_REVISED_ORDERS;
		ASSERT_NO_THROW(newHorizonsHeroes::validateCapturedSpecialtiesSerialization(heroes,
			newHorizonsHeroes::SpecialtySerializationContext::fromHandler(oldest.oser)));
		heroes.setOverrideFlag(true);
		map->overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS, heroes);
		// Isolate the Necromancy save boundary from the later Sorcery capture
		// capability. Preserve every other spell row.
		for(const auto & [spell, clause] : {std::pair{"new-horizons:focusMagic", "focusMagic"},
			std::pair{"core:slow", "slow"}, std::pair{"new-horizons:summonLivingArmor", "livingArmor"}})
			ASSERT_EQ(magic["spells"][spell].Struct().erase(clause), 1u);
		ASSERT_NO_THROW(newHorizonsMagic::validateRules(magic));
		ASSERT_NO_THROW(newHorizonsSorceryRevision::validateSerialization(magic, false));
		magic.setOverrideFlag(true);
		map->overrideGameSetting(EGameSettings::MAGIC_NEW_HORIZONS, magic);
		const JsonNode installedPerks(JsonPath::builtin("config/newHorizonsPerks"));
		ASSERT_EQ(installedPerks.Struct().count("sylvanTacticsPolicy"), 1u);
		const auto absent = necromancyCodecTest::admitted(necromancyCodecTest::Epoch::ABSENT);
		ASSERT_FALSE(absent.Struct().contains("sylvanTacticsPolicy"));
		ASSERT_FALSE(newHorizonsNecromancy::policy(absent));
		ASSERT_NO_THROW(newHorizonsHeroes::validatePerkRules(absent));
		ASSERT_NO_THROW(newHorizonsHeroes::validateWeightedPerkCapture(heroes, absent));
		map->overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS_PERKS, absent);
	}

	void SetUp() override
	{
		BattleTestFixture::SetUp();
		startGame();
	}

	JsonNode heroSnapshot(bool current, bool publishedV1 = false) const
	{
		CampaignState empty;
		auto hero = empty.crossoverSerialize(attackerSideHero);
		// Campaign pools carry raw captures before any hero is realized.
		using Epoch = necromancyCodecTest::Epoch;
		auto & rules = hero["perkState"]["rules"];
		EXPECT_EQ(rules, attackerSideHero->getPerkState().getRules());
		EXPECT_FALSE(newHorizonsNecromancy::policy(rules));
		rules = necromancyCodecTest::published(!current ? Epoch::ABSENT : publishedV1 ? Epoch::V1 : Epoch::V2);
		EXPECT_FALSE(rules.Struct().contains("commandPolicyVersion"));
		if(publishedV1)
		{
			const auto captured = necromancy087Test::rules();
			EXPECT_EQ(rules["skills"]["new-horizons:necromancy"], captured["skills"]["new-horizons:necromancy"]);
			EXPECT_EQ(rules[newHorizonsNecromancy::POLICY_KEY], captured[newHorizonsNecromancy::POLICY_KEY]);
		}
		return hero;
	}

	std::shared_ptr<CampaignState> capturedPool(bool global, bool current, bool publishedV1 = false) const
	{
		CampaignState empty;
		CMemorySerializer bytes;
		CampaignPolicyPoolWriter writer{bytes, heroSnapshot(current, publishedV1), global};
		empty.serialize(writer);
		auto captured = std::make_shared<CampaignState>();
		captured->serialize(bytes.iser);
		return captured;
	}
};

TEST_F(NewHorizonsNecromancyCampaignCaptureTest, BothPoolsGuardDirectAndStartLobbyWritersAndRejectOlderReaders)
{
	for(const bool global : {false, true})
	{
		auto captured = capturedPool(global, true);
		EXPECT_THROW(captured->validateNecromancyPolicySerialization(false, false), std::runtime_error);
		refusesCampaignBeforePrefix(*captured);
		StartInfo start;
		start.campState = captured;
		refusesCampaignBeforePrefix(start);
		LobbyState lobby;
		lobby.si = std::make_shared<StartInfo>(start);
		refusesCampaignBeforePrefix(lobby);
		LobbyStartGame starting;
		starting.initializedStartInfo = std::make_shared<StartInfo>(start);
		refusesCampaignBeforePrefix(starting);

		// Forge only the writer envelope to prove the real older reader rejects
		// the policy after loading both pools, before realizing any hero.
		for(const auto version : {ESerializationVersion::NEW_HORIZONS_REVISED_ORDERS,
			ESerializationVersion::NEW_HORIZONS_SKELETON_NECROMANCY})
		{
			CampaignState empty;
			CMemorySerializer forged;
			forged.oser.version = forged.iser.version = version;
			CampaignPolicyPoolWriter writer{forged, heroSnapshot(true), global};
			empty.serialize(writer);
			CampaignState refused;
			try
			{
				refused.serialize(forged.iser);
				FAIL() << "Expected captured Necromancy policy rejection";
			}
			catch(const std::runtime_error & error)
			{
				EXPECT_STREQ(error.what(), "Cannot discard captured Necromancy policy");
			}
		}

		auto historical = capturedPool(global, false);
		CMemorySerializer legacy;
		legacy.oser.version = legacy.iser.version = ESerializationVersion::NEW_HORIZONS_REVISED_ORDERS;
		ASSERT_NO_THROW(historical->serialize(legacy.oser));
		CampaignState restored;
		ASSERT_NO_THROW(restored.serialize(legacy.iser));
		EXPECT_NO_THROW(restored.validateNecromancyPolicySerialization(false, false));
	}
}

TEST_F(NewHorizonsNecromancyCampaignCaptureTest, WorldPreflightSeesBothMetadataCapturesWithPolicyAbsentFromMapHeroes)
{
	ASSERT_FALSE(newHorizonsNecromancy::policy(gameState()->getHeroPerkRules()));
	ASSERT_FALSE(newHorizonsNecromancy::policy(attackerSideHero->getPerkState().getRules()));
	ASSERT_NE(gameState()->getInitialStartInfo(), gameState()->getStartInfo());
	for(const bool global : {false, true})
		for(const bool initial : {false, true})
		{
			auto * start = initial ? const_cast<StartInfo *>(gameState()->getInitialStartInfo())
				: gameState()->getStartInfo();
			ASSERT_NE(start, nullptr);
			const auto previous = start->campState;
			start->campState = capturedPool(global, true);
			refusesCampaignBeforePrefix(*gameState());
			start->campState = previous;
		}
}

TEST_F(NewHorizonsNecromancyCampaignCaptureTest, LobbyPacketChecksCurrentWorldWithNullOrHistoricalStartInfo)
{
	ASSERT_FALSE(newHorizonsNecromancy::policy(gameState()->getHeroPerkRules()));
	const auto rules = necromancyCodecTest::admitted(necromancyCodecTest::Epoch::V2);
	ASSERT_TRUE(newHorizonsNecromancy::policy(rules));
	ASSERT_EQ(rules[newHorizonsNecromancy::POLICY_KEY]["version"].Integer(), 2);
	gameState()->replaceCapturedPerkRules(rules);
	LobbyStartGame packet;
	packet.initializedGameState = gameState();
	ASSERT_EQ(packet.initializedStartInfo, nullptr);
	refusesCampaignBeforePrefix(packet);
	packet.initializedStartInfo = std::make_shared<StartInfo>();
	packet.initializedStartInfo->campState = capturedPool(false, false);
	ASSERT_NO_THROW(packet.initializedStartInfo->validateNecromancyPolicySerialization(false, false));
	refusesCampaignBeforePrefix(packet);
}

TEST_F(NewHorizonsNecromancyCampaignCaptureTest, PublishedV1PoolsRoundTripUnderTheirOriginalFormat)
{
	for(const bool global : {false, true})
	{
		auto captured = capturedPool(global, true, true);
		ASSERT_NO_THROW(captured->validateNecromancyPolicySerialization(true, false));
		CMemorySerializer wire;
		wire.oser.version = wire.iser.version = ESerializationVersion::NEW_HORIZONS_SKELETON_NECROMANCY;
		ASSERT_NO_THROW(captured->serialize(wire.oser));
		CampaignState restored;
		ASSERT_NO_THROW(restored.serialize(wire.iser));
		EXPECT_NO_THROW(restored.validateNecromancyPolicySerialization(true, false));
		EXPECT_THROW(restored.validateNecromancyPolicySerialization(false, false), std::runtime_error);
	}
}
