/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "../mock/TinyMapGameTest.h"
#include "../mock/GameHandlerTestServer.h"
#include "../../lib/CPlayerState.h"
#include "../../lib/bonuses/BonusParameters.h"
#include "../../lib/bonuses/Propagators.h"
#include "../../lib/bonuses/Updaters.h"
#include "../../lib/filesystem/ResourcePath.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/mapObjects/ObjectTemplate.h"
#include "../../lib/networkPacks/PacksForClient.h"
#include "../../lib/serializer/CMemorySerializer.h"
#include "../../server/CGameHandler.h"
#include "../../server/battles/ConfluxVictoryRewards.h"
#include <limits>

class ConfluxProgressionIntegrity : public TinyMapGameTest
{
protected:
	bool historical = false;
	void mapLoaded(CMap * map) override
	{
		TinyMapGameTest::mapLoaded(map);
		JsonNode rules(JsonPath::builtin("config/newHorizonsHeroes"));
		if(historical)
			rules["revisedSpecialties"].Struct().erase("battleTested");
		rules.setOverrideFlag(true);
		map->overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS, rules);
		map->overrideGameSetting(EGameSettings::MAGIC_NEW_HORIZONS, JsonNode(JsonPath::builtin("config/newHorizonsMagic")));
	}
	void prepare()
	{
		TinyH3M::TinyH3MBuilder builder(EMapFormat::SOD);
		builder.size(36).playerActive(PlayerColor(0)).playerActive(PlayerColor(1))
			.hero({5, 5, 0}, HeroTypeID(HeroTypeID::decode("core:brissa")), PlayerColor(0))
			.hero({10, 5, 0}, HeroTypeID(HeroTypeID::decode("core:gelare")), PlayerColor(0))
			.hero({29, 29, 0}, HeroTypeID(0), PlayerColor(1));
		startWithMap(std::move(builder));
	}
};

TEST_F(ConfluxProgressionIntegrity, InvalidCompleteSpellSetsNeverPartiallyLearnOrPay)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	const SpellID valid(SpellID::MAGIC_ARROW);
	const auto resources = gameState()->getPlayerState(PlayerColor(0))->resources;
	GameHandlerTestServer server(gameState(), PlayerColor(0));
	CGameHandler handler(server, gameState());
	for(auto * hero : {findHeroAt({10, 5, 0}), findHeroAt({5, 5, 0})})
	{
		ASSERT_NE(hero, nullptr);
		hero->removeSpellFromSpellbook(valid);
		for(const auto invalid : {SpellID(SpellID::NONE), SpellID(std::numeric_limits<int32_t>::max())})
			for(const bool mixed : {false, true})
			{
				ChangeSpells packet;
				packet.hid = hero->id;
				packet.spells.insert(invalid);
				if(mixed)
					packet.spells.insert(valid);
				EXPECT_THROW(gameState()->apply(packet), std::runtime_error);
				EXPECT_FALSE(hero->spellbookContainsSpell(valid));
				EXPECT_FALSE(hero->spellbookContainsSpell(invalid));
				EXPECT_EQ(gameState()->getPlayerState(PlayerColor(0))->resources, resources);
				EXPECT_THROW(handler.sendAndApply(static_cast<CPackForClient &>(packet)), std::runtime_error);
				EXPECT_FALSE(hero->spellbookContainsSpell(valid));
				EXPECT_EQ(gameState()->getPlayerState(PlayerColor(0))->resources, resources);
			}
	}
}

TEST_F(ConfluxProgressionIntegrity, ProgressionReadValidatesCapAndIdentityBeforeCommittingTheReceipt)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	auto * brissa = findHeroAt({5, 5, 0});
	auto * gelare = findHeroAt({10, 5, 0});
	ASSERT_TRUE(brissa && gelare);
	brissa->level = 1;
	GameHandlerTestServer server(gameState(), PlayerColor(0));
	CGameHandler handler(server, gameState());
	newHorizonsConflux::grantBattleTested(handler, brissa);
	ASSERT_EQ(brissa->getBattleTestedSpellPower(), 1);
	const auto power = brissa->getPrimSkillLevel(PrimarySkill::SPELL_POWER);
	for(const int32_t invalid : {-1, 3, std::numeric_limits<int32_t>::max()})
	{
		CMemorySerializer packet;
		packet.oser & invalid;
		EXPECT_THROW(brissa->serializeBattleTestedProgression(packet.iser), std::runtime_error);
		EXPECT_EQ(brissa->getBattleTestedSpellPower(), 1);
		EXPECT_EQ(brissa->getPrimSkillLevel(PrimarySkill::SPELL_POWER), power);
	}
	CMemorySerializer foreign;
	const int32_t receipt = 1;
	foreign.oser & receipt;
	EXPECT_THROW(gelare->serializeBattleTestedProgression(foreign.iser), std::runtime_error);
	EXPECT_EQ(gelare->getBattleTestedSpellPower(), 0);
	CMemorySerializer current;
	brissa->serializeBattleTestedProgression(current.oser);
	EXPECT_NO_THROW(brissa->serializeBattleTestedProgression(current.iser));
	EXPECT_EQ(brissa->getBattleTestedSpellPower(), 1);
}

TEST_F(ConfluxProgressionIntegrity, ProgressionWriterRejectsOldFormatForeignIdentityAndReducedCapBeforeBytes)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	auto * hero = findHeroAt({5, 5, 0});
	ASSERT_NE(hero, nullptr);
	hero->level = 2;
	GameHandlerTestServer server(gameState(), PlayerColor(0));
	CGameHandler handler(server, gameState());
	for(int victory = 0; victory < 3; ++victory)
		newHorizonsConflux::grantBattleTested(handler, hero);
	ASSERT_EQ(hero->getBattleTestedSpellPower(), 3);
	CMemorySerializer old;
	old.oser.version = ESerializationVersion::NEW_HORIZONS_FORTRESS_SPECIALTIES;
	EXPECT_THROW(hero->serialize(old.oser), std::runtime_error);
	EXPECT_TRUE(old.extractBuffer().empty());
	hero->level = 1;
	CMemorySerializer reduced;
	EXPECT_THROW(hero->serialize(reduced.oser), std::runtime_error);
	EXPECT_TRUE(reduced.extractBuffer().empty());
	hero->level = 2;
	hero->setHeroType(HeroTypeID(HeroTypeID::decode("core:gelare")));
	CMemorySerializer foreign;
	EXPECT_THROW(hero->serialize(foreign.oser), std::runtime_error);
	EXPECT_TRUE(foreign.extractBuffer().empty());
}

TEST_F(ConfluxProgressionIntegrity, HistoricalAbsenceRejectsImportedProgressionAndLegacyReadDefaultsToZero)
{
	historical = true;
	ASSERT_NO_FATAL_FAILURE(prepare());
	auto * hero = findHeroAt({5, 5, 0});
	ASSERT_NE(hero, nullptr);
	CMemorySerializer forged;
	const int32_t receipt = 1;
	forged.oser & receipt;
	EXPECT_THROW(hero->serializeBattleTestedProgression(forged.iser), std::runtime_error);
	EXPECT_EQ(hero->getBattleTestedSpellPower(), 0);
	CMemorySerializer legacy;
	legacy.oser.version = legacy.iser.version = ESerializationVersion::NEW_HORIZONS_FORTRESS_SPECIALTIES;
	EXPECT_NO_THROW(hero->serializeBattleTestedProgression(legacy.oser));
	EXPECT_TRUE(legacy.extractBuffer().empty());
	EXPECT_NO_THROW(hero->serializeBattleTestedProgression(legacy.iser));
	EXPECT_EQ(hero->getBattleTestedSpellPower(), 0);
}
