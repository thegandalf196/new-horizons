/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "../OriginalDataRequirement.h"
#include "../mock/TinyMapGameTest.h"
#include "../../lib/GameLibrary.h"
#include "../../lib/gameState/CGameState.h"
#include "../../lib/gameState/TavernHeroesPool.h"
#include "../../lib/entities/hero/CHeroHandler.h"
#include "../../lib/entities/hero/HeroStartingProjection.h"
#include "../../lib/entities/hero/NewHorizonsDefaultHeroRoster.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/mapping/CMap.h"
#include "../../lib/serializer/CMemorySerializer.h"
#include "../../lib/serializer/ESerializationVersion.h"

namespace newHorizonsVulnaviaRosterTest
{

namespace
{
HeroTypeID identity(const char * key) { return HeroTypeID(HeroTypeID::decode(key)); }
newHorizonsHeroes::StartingHeroContext configuredVulnavia()
{
	newHorizonsHeroes::StartingHeroContext result;
	result.development = JsonNode(JsonPath::builtin("config/newHorizonsHeroes"));
	result.capabilities = JsonNode(JsonPath::builtin("config/newHorizonsCapabilities"));
	result.perks = JsonNode(JsonPath::builtin("config/newHorizonsPerks"));
	result.magic = JsonNode(JsonPath::builtin("config/newHorizonsMagic"));
	return result;
}
class VulnaviaExplicitMap : public TinyMapGameTest
{
protected:
	Services * gameServices() override { return LIBRARY; }
	void mapLoaded(CMap * loaded) override
	{
		TinyMapGameTest::mapLoaded(loaded);
		loaded->allowedHeroes = {identity("core:septienna")};
	}
};
class VulnaviaDefaultMap : public TinyMapGameTest
{
protected:
	Services * gameServices() override { return LIBRARY; }
	void mapLoaded(CMap * loaded) override
	{
		TinyMapGameTest::mapLoaded(loaded);
		loaded->allowedHeroes = LIBRARY->heroh->getDefaultAllowed();
	}
};
}

TEST(VulnaviaRoster, FreshDefaultsOfferVulnaviaButRetainHistoricalSeptiennaIdentity)
{
	VCMI_TEST_REQUIRE_ORIGINAL_DATA();
	const auto vulnavia = identity("new-horizons:vulnavia");
	const auto septienna = identity("core:septienna");
	ASSERT_NE(vulnavia.toHeroType(), nullptr);
	ASSERT_NE(septienna.toHeroType(), nullptr);
	EXPECT_NE(vulnavia, septienna);
	EXPECT_TRUE(LIBRARY->heroh->getDefaultAllowed().contains(vulnavia));
	EXPECT_FALSE(LIBRARY->heroh->getDefaultAllowed().contains(septienna));
	EXPECT_FALSE(septienna.toHeroType()->special);
}

TEST(VulnaviaRoster, FreshProjectionHasSurgeonAndSeptiennaArmyAndSpell)
{
	VCMI_TEST_REQUIRE_ORIGINAL_DATA();
	const auto context = configuredVulnavia();
	const auto * hero = identity("new-horizons:vulnavia").toHeroType();
	const auto * prior = identity("core:septienna").toHeroType();
	ASSERT_NE(hero, nullptr);
	ASSERT_NE(prior, nullptr);
	const auto view = newHorizonsHeroes::projectStartingHero(*hero, context);
	const auto oldView = newHorizonsHeroes::projectStartingHero(*prior, context);
	const std::vector<std::pair<SecondarySkill, ui8>> skills{
		{SecondarySkill(SecondarySkill::decode("new-horizons:necromancy")), MasteryLevel::BASIC},
		{SecondarySkill(SecondarySkill::decode("new-horizons:quartermaster")), MasteryLevel::BASIC}};
	EXPECT_EQ(view.skills, skills);
	ASSERT_EQ(view.perks.size(), 1);
	EXPECT_EQ(view.perks.front().perkId, "new-horizons:quartermaster.swiftOrderlies"); // owner decision 2026-12-08
	EXPECT_EQ(view.spells, oldView.spells);
	// The inherited troops precede the guaranteed Quartermaster equipment.
	ASSERT_EQ(view.army.size(), oldView.army.size() + 1);
	ASSERT_EQ(view.firstAidTentChance, 100);
	EXPECT_EQ(view.army.back().creature, CreatureID::FIRST_AID_TENT);
	EXPECT_EQ(view.army.back().minAmount, 1);
	EXPECT_EQ(view.army.back().maxAmount, 1);
	for(size_t i = 0; i < oldView.army.size(); ++i)
	{
		EXPECT_EQ(view.army[i].creature, oldView.army[i].creature);
		EXPECT_EQ(view.army[i].minAmount, oldView.army[i].minAmount);
		EXPECT_EQ(view.army[i].maxAmount, oldView.army[i].maxAmount);
	}
}

TEST(VulnaviaRoster, AbsentPolicyAndSerializedExplicitAllowlistKeepTheirChoices)
{
	VCMI_TEST_REQUIRE_ORIGINAL_DATA();
	auto rules = configuredVulnavia().development;
	rules["revisedSpecialties"].Struct().erase("defaultHeroRosterReplacements");
	const std::set<HeroTypeID> historical{identity("core:septienna"), identity("core:nagash")};
	auto fresh = historical;
	newHorizonsHeroes::applyDefaultHeroRosterReplacements(fresh, rules);
	EXPECT_EQ(fresh, historical);
	CMemorySerializer saved;
	saved.oser & historical;
	std::set<HeroTypeID> restored;
	saved.iser & restored;
	EXPECT_EQ(restored, historical); // No installed-default roster substitution on load.
	const auto current = configuredVulnavia().development;
	newHorizonsHeroes::applyDefaultHeroRosterReplacements(fresh, current);
	EXPECT_TRUE(fresh.contains(identity("new-horizons:vulnavia")));
	EXPECT_FALSE(fresh.contains(identity("core:septienna")));
	EXPECT_EQ(restored, historical);
}

TEST_F(VulnaviaExplicitMap, PlacedAndExplicitlyAllowedSeptiennaRemainHistorical)
{
	TinyH3M::TinyH3MBuilder builder(EMapFormat::SOD);
	builder.size(36).playerActive(PlayerColor(0))
		.hero({5, 5, 0}, identity("core:septienna"), PlayerColor(0));
	startWithMap(std::move(builder));
	const auto * hero = findHeroAt({5, 5, 0});
	ASSERT_NE(hero, nullptr);
	EXPECT_EQ(hero->getHeroTypeID(), identity("core:septienna"));
	EXPECT_TRUE(map()->allowedHeroes.contains(identity("core:septienna")));
	EXPECT_FALSE(map()->allowedHeroes.contains(identity("new-horizons:vulnavia")));
}

TEST_F(VulnaviaDefaultMap, FreshDefaultTavernPoolContainsVulnaviaInsteadOfSeptienna)
{
	TinyH3M::TinyH3MBuilder builder(EMapFormat::SOD);
	builder.size(36).playerActive(PlayerColor(0))
		.hero({5, 5, 0}, identity("core:nagash"), PlayerColor(0));
	startWithMap(std::move(builder));
	const auto unused = gameState()->heroesPool->unusedHeroesFromPool();
	EXPECT_TRUE(unused.contains(identity("new-horizons:vulnavia")));
	EXPECT_FALSE(unused.contains(identity("core:septienna")));
}

TEST(VulnaviaRoster, OlderTavernPoolCodecRetainsFrozenIdentitiesAndAvailability)
{
	VCMI_TEST_REQUIRE_ORIGINAL_DATA();
	TavernHeroesPool original(nullptr);
	original.addHeroToPool(identity("core:septienna"));
	original.setAvailability(identity("core:septienna"), {PlayerColor(0)});
	CMemorySerializer writer;
	writer.oser.version = ESerializationVersion::NEW_HORIZONS_DUNGEON_SPECIALTIES;
	writer.oser & original;
	const auto frozen = writer.extractBuffer();
	CMemorySerializer reader(frozen);
	reader.iser.version = ESerializationVersion::NEW_HORIZONS_DUNGEON_SPECIALTIES;
	TavernHeroesPool restored(nullptr);
	reader.iser & restored;
	EXPECT_TRUE(restored.isHeroAvailableFor(identity("core:septienna"), PlayerColor(0)));
	EXPECT_FALSE(restored.isHeroAvailableFor(identity("core:septienna"), PlayerColor(1)));
	CMemorySerializer encoded;
	encoded.oser.version = ESerializationVersion::NEW_HORIZONS_DUNGEON_SPECIALTIES;
	encoded.oser & restored;
	EXPECT_EQ(encoded.extractBuffer(), frozen);
}
}
