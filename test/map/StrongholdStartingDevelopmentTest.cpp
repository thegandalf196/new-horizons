/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "../mock/TinyMapGameTest.h"
#include "../../lib/GameLibrary.h"
#include "../../lib/GameSettings.h"
#include "../../lib/GameConstants.h"
#include "../../lib/json/JsonNode.h"
#include "../../lib/filesystem/ResourcePath.h"
#include "../../lib/mapping/CMap.h"
#include "../../lib/gameState/CGameState.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/entities/hero/NewHorizonsStrongholdSpecialties.h"
#include "../../lib/spells/NewHorizonsSorceryRevision.h"
#include "../../lib/modding/CModHandler.h"

namespace
{
class StrongholdStartingDevelopmentTest : public TinyMapGameTest
{
protected:
	Services * gameServices() override { return LIBRARY; }
	void SetUp() override
	{
		TinyMapGameTest::SetUp();
		if(!vstd::contains(LIBRARY->modh->getActiveMods(), GameConstants::NEW_HORIZONS_MOD_SCOPE))
			GTEST_SKIP() << "Requires the New Horizons module";
	}
	void configurePlayer(PlayerSettings & settings) const override
	{
		settings.bonus = PlayerStartingBonus::GOLD;
	}
	void mapLoaded(CMap * map) override
	{
		TinyMapGameTest::mapLoaded(map);
		for(const auto & [setting, resource] : {
			std::pair{EGameSettings::HEROES_NEW_HORIZONS, "config/newHorizonsHeroes"},
			std::pair{EGameSettings::HEROES_NEW_HORIZONS_PERKS, "config/newHorizonsPerks"}})
		{
			JsonNode rules(JsonPath::builtin(resource));
			rules.setOverrideFlag(true);
			map->overrideGameSetting(setting, rules);
		}
	}
	void prepare(const char * hero)
	{
		TinyH3M::TinyH3MBuilder builder(EMapFormat::SOD);
		builder.size(36).playerActive(PlayerColor(0))
			.hero({5, 5, 0}, HeroTypeID(HeroTypeID::decode(hero)), PlayerColor(0)).heroExperience(0);
		ASSERT_NO_FATAL_FAILURE(startWithMap(std::move(builder)));
		ASSERT_NE(actor(), nullptr);
	}
	CGHeroInstance * actor() const { return findHeroByOwner(PlayerColor(0)); }
};
}

TEST_F(StrongholdStartingDevelopmentTest, CurrentTerekStartsWithConfusionAndStrongman)
{
	ASSERT_NO_FATAL_FAILURE(prepare("core:terek"));
	EXPECT_TRUE(actor()->spellbookContainsSpell(SpellID(SpellID::decode("new-horizons:confusion"))));
	EXPECT_FALSE(actor()->spellbookContainsSpell(SpellID(SpellID::decode("new-horizons:focusMagic"))));
	const auto * rules = newHorizonsHeroes::strongholdRules(actor(), "core:terek");
	ASSERT_NE(rules, nullptr);
	EXPECT_TRUE(rules->strongman);
	EXPECT_EQ(newHorizonsSorceryRevision::focusAdditionalRangedPercent(actor(), SpellID(SpellID::decode("new-horizons:focusMagic"))), 0);
}

TEST_F(StrongholdStartingDevelopmentTest, CurrentOrisStartsWithMentorAndRevisedSpiritTeacher)
{
	ASSERT_NO_FATAL_FAILURE(prepare("core:oris"));
	EXPECT_TRUE(actor()->hasActivePerk("new-horizons:learning", "new-horizons:learning.mentor"));
	const auto * rules = newHorizonsHeroes::strongholdRules(actor(), "core:oris");
	ASSERT_NE(rules, nullptr);
	EXPECT_TRUE(rules->spiritTeacher);
	EXPECT_FALSE(actor()->getPrimaryGrowthRules()["additionalSpecialties"].Struct().contains("spiritTeacher"));
}

TEST_F(StrongholdStartingDevelopmentTest, CurrentSaurugStartsWithSupervisorAndSpoilsInsteadOfDailyGems)
{
	ASSERT_NO_FATAL_FAILURE(prepare("core:saurug"));
	EXPECT_TRUE(actor()->hasActivePerk("new-horizons:estates", "new-horizons:estates.supervisor"));
	EXPECT_EQ(actor()->dailyIncome()[EGameResID::GEMS], 0);
	EXPECT_EQ(newHorizonsHeroes::spoilsOfRageGemLimit(actor()), 2);
}

