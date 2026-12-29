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
#include <limits>

class ConfluxProgressionIntegrity : public TinyMapGameTest
{
protected:
	void mapLoaded(CMap * map) override
	{
		TinyMapGameTest::mapLoaded(map);
		JsonNode rules(JsonPath::builtin("config/newHorizonsHeroes"));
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
