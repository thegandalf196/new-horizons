/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "CastleSpecialtyFixture.h"
#include "../../../lib/entities/hero/NewHorizonsConfluxSpecialties.h"
#include "../../../lib/entities/hero/NewHorizonsHeroRules.h"
#include "../../../lib/entities/hero/NewHorizonsOrdinaryCreatureSpecialties.h"
#include "../../../lib/battle/NewHorizonsPrismaticVanguard.h"
#include "../../../lib/battle/NewHorizonsCreatureBurn.h"
#include "../../../lib/bonuses/OwnedBonusCaptureCodec.h"
#include "../../../lib/bonuses/OwnedBonusPayloads.h"
#include "../../../lib/entities/hero/NewHorizonsSpecialtySerialization.h"
#include "../../../lib/serializer/CMemorySerializer.h"
#include <limits>
#include "../../../client/windows/HeroSpecialtyPresentation.h"

namespace
{
struct RetainedConfluxCase
{
	const char * hero;
	const char * creature;
	int levelOne;
	int levelEleven;
};
class ConfluxRetainedScalingTest : public CastleSpecialtyTest,
	public testing::WithParamInterface<RetainedConfluxCase>
{
protected:
	void prepare(int level)
	{
		// Capture the map hero's prepared specialty before constructing the battle.
		const auto type = HeroTypeID(HeroTypeID::decode(GetParam().hero));
		TinyH3M::TinyH3MBuilder builder(EMapFormat::SOD);
		builder.size(36).playerActive(PlayerColor(0)).playerActive(PlayerColor(1))
			.hero({5, 5, 0}, type, PlayerColor(0)).heroExperience(0)
			.heroGarrison({{creatureByName("core:pikeman"), 10}})
			.hero({7, 7, 0}, HeroTypeID(HeroTypeID::decode("core:orrin")), PlayerColor(1))
			.heroGarrison({{creatureByName("core:pikeman"), 10}});
		startWithMap(std::move(builder));
		server.gameState = gameState();
		gameHandler = std::make_shared<CGameHandler>(server, gameState());
		attackerSideHero = findHeroByOwner(PlayerColor(0));
		defenderSideHero = findHeroByOwner(PlayerColor(1));
		ASSERT_TRUE(attackerSideHero && defenderSideHero);
		ASSERT_EQ(attackerSideHero->getHeroTypeID(), type);
		attackerSideHero->level = level;
		ASSERT_NO_FATAL_FAILURE(emptyField());
		actor = place(BattleSide::ATTACKER, GetParam().creature, BattleHex(4, 5), 100, 1000);
		ASSERT_TRUE(actor);
	}
	int value() const
	{
		return newHorizonsHeroes::ordinaryCreatureSpecialtyValue(*battle(), *actor, GetParam().hero);
	}
	newHorizonsHeroes::SpecialtyPresentation presentation() const
	{
		return newHorizonsHeroes::resolveSpecialtyPresentation(*attackerSideHero->getHeroType(),
			attackerSideHero->getPrimaryGrowthRules(), attackerSideHero->getMagicRules(), {}, attackerSideHero);
	}
	CStack * actor = nullptr;
};
class ConfluxHighScalingTest : public CastleSpecialtyTest {};
}

TEST_P(ConfluxRetainedScalingTest, CurrentCaptureUsesLevelElevenInRuntimeAndPresentation)
{
	ASSERT_NO_FATAL_FAILURE(prepare(11));
	EXPECT_EQ(value(), GetParam().levelEleven);
	const auto displayed = presentation();
	EXPECT_NE(displayed.description.find(std::to_string(GetParam().levelEleven) + "%"), std::string::npos);
	EXPECT_NE(displayed.description.find("3% of itself"), std::string::npos);
	if(std::string_view(GetParam().hero) == "core:monere")
	{
		const auto entry = newHorizonsPrismaticVanguard::entryBonus(attackerSideHero, actor->creatureId());
		ASSERT_TRUE(entry);
		EXPECT_EQ(entry->val, 26);
	}
}

TEST_P(ConfluxRetainedScalingTest, LevelOneKeepsAuthoredValue)
{
	ASSERT_NO_FATAL_FAILURE(prepare(1));
	EXPECT_EQ(value(), GetParam().levelOne);
}

TEST_P(ConfluxRetainedScalingTest, HistoricalCaptureWithGenericScalingKeepsAuthoredValueAndText)
{
	stripped = {"confluxLevelScaling"};
	ASSERT_NO_FATAL_FAILURE(prepare(11));
	ASSERT_TRUE(attackerSideHero->getPrimaryGrowthRules()["revisedSpecialties"].Struct().contains("levelScaling"));
	EXPECT_EQ(value(), GetParam().levelOne);
	EXPECT_EQ(presentation().description.find("3% of itself"), std::string::npos);
	if(std::string_view(GetParam().hero) == "core:monere")
	{
		const auto entry = newHorizonsPrismaticVanguard::entryBonus(attackerSideHero, actor->creatureId());
		ASSERT_TRUE(entry);
		EXPECT_EQ(entry->val, 20);
	}
}
INSTANTIATE_TEST_SUITE_P(VeyraIgnissaAndOrun, ConfluxRetainedScalingTest, testing::Values(
	RetainedConfluxCase{"core:pasis", "new-horizons:wisp", 15, 19},
	RetainedConfluxCase{"core:ignissa", "core:fireElemental", 20, 26},
	RetainedConfluxCase{"core:monere", "new-horizons:wisp", 20, 26}));

TEST_F(ConfluxHighScalingTest, VanguardAboveOneHundredUsesConfluxSemanticCodec)
{
	ASSERT_NO_FATAL_FAILURE(specialist("core:monere", 136, false));
	auto entry = newHorizonsPrismaticVanguard::entryBonus(attackerSideHero,
		CreatureID(CreatureID::decode("new-horizons:wisp")));
	ASSERT_TRUE(entry);
	EXPECT_EQ(entry->val, 101);
	EXPECT_TRUE(newHorizonsPrismaticVanguard::isEffect(&*entry));
	CMemorySerializer older;
	older.oser.version = ESerializationVersion::NEW_HORIZONS_FORTRESS_SPECIALTIES;
	EXPECT_THROW(older.oser & *entry, std::runtime_error);
	EXPECT_TRUE(older.extractBuffer().empty());
	CMemorySerializer current;
	current.oser & *entry;
	Bonus restored;
	current.iser & restored;
	EXPECT_EQ(restored.val, 101);
	EXPECT_TRUE(newHorizonsPrismaticVanguard::isEffect(&restored));
	auto owned = std::make_shared<Bonus>(*entry);
	const auto copied = ownedBonusPayloads::copy({owned}, OwnedBonusCaptureCodec::current());
	ASSERT_EQ(copied->roots().size(), 1);
	EXPECT_EQ(copied->roots().front()->val, 101);
	CMemorySerializer previous;
	previous.oser.version = ESerializationVersion::NEW_HORIZONS_FORTRESS_SPECIALTIES;
	const auto oldCapabilities = newHorizonsHeroes::SpecialtySerializationContext::fromHandler(previous.oser);
	const auto oldCodec = OwnedBonusCaptureCodec::fromSourceEpoch(previous.oser.version, oldCapabilities);
	EXPECT_THROW(ownedBonusPayloads::copy({owned}, oldCodec), std::runtime_error);
}

TEST_F(ConfluxHighScalingTest, EmberbrandAboveOneHundredRemainsFiniteAtMaximumHealth)
{
	ASSERT_NO_FATAL_FAILURE(specialist("core:ignissa", 136, false));
	ASSERT_NO_FATAL_FAILURE(emptyField());
	auto * source = place(BattleSide::ATTACKER, "core:fireElemental", BattleHex(4, 5), 100, 1000);
	ASSERT_TRUE(source);
	const int percent = newHorizonsHeroes::ordinaryCreatureSpecialtyValue(*battle(), *source, "core:ignissa");
	ASSERT_EQ(percent, 101);
	EXPECT_EQ(newHorizonsCreatureBurn::damageBudget(100, percent), 101);
	EXPECT_EQ(newHorizonsCreatureBurn::damageBudget(std::numeric_limits<int64_t>::max(), percent),
		std::numeric_limits<int32_t>::max());
	EXPECT_THROW(newHorizonsCreatureBurn::damageBudget(100, 1000001), std::invalid_argument);
}

TEST_F(ConfluxHighScalingTest, CapturedLacusKaltAndLunaKeepSelectedArtWithLevelTwentyDescriptions)
{
	TinyH3M::TinyH3MBuilder builder(EMapFormat::SOD);
	builder.size(36).playerActive(PlayerColor(0)).playerActive(PlayerColor(1))
		.hero({5, 5, 0}, HeroTypeID(HeroTypeID::decode("core:lacus")), PlayerColor(0)).heroExperience(0)
		.hero({6, 5, 0}, HeroTypeID(HeroTypeID::decode("core:kalt")), PlayerColor(0)).heroExperience(0)
		.hero({7, 5, 0}, HeroTypeID(HeroTypeID::decode("core:luna")), PlayerColor(0)).heroExperience(0)
		.hero({7, 7, 0}, HeroTypeID(HeroTypeID::decode("core:orrin")), PlayerColor(1)).heroExperience(0);
	ASSERT_NO_FATAL_FAILURE(startWithMap(std::move(builder)));
	struct Row { int x; const char * name; const char * art; const char * scaled; };
	for(const auto & row : {
		Row{5, "Undertow", "LacusUndertow", "+2 Creature Defense"},
		Row{6, "Rising Tide", "KaltTidalRenewal", "gains 3 temporary creatures"},
		Row{7, "Wall of Flame", "LunaFireWall", "deals 60% more Spell Power damage"}})
	{
		SCOPED_TRACE(row.name);
		auto * hero = findHeroAt({row.x, 5, 0});
		ASSERT_NE(hero, nullptr);
		hero->level = 20;
		const auto beforeBonuses = hero->getExportedBonusList().toJsonNode();
		const auto beforeRules = hero->getPrimaryGrowthRules();
		const auto beforeBook = hero->getSpellsInSpellbook();
		const auto metadata = hero->getSpecialtyPresentation();
		EXPECT_EQ(metadata.name, row.name);
		EXPECT_NE(metadata.description.find(row.scaled), std::string::npos);
		const std::string artwork = "newHorizons/heroSpecialties/" + std::string(row.art);
		EXPECT_EQ(metadata.artwork, artwork);
		const auto ui = heroSpecialtyPresentation(*hero);
		EXPECT_EQ(ui.animation().getOriginalName(), artwork + "/44");
		EXPECT_EQ(ui.animation(true).getOriginalName(), artwork + "/32");
		EXPECT_EQ(ui.frame(), 0u);
		EXPECT_EQ(hero->getExportedBonusList().toJsonNode(), beforeBonuses);
		EXPECT_EQ(hero->getPrimaryGrowthRules(), beforeRules);
		EXPECT_EQ(hero->getSpellsInSpellbook(), beforeBook);
		EXPECT_EQ(hero->level, 20);
	}
}
