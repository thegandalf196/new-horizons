/*
 * NewHorizonsSpecialtyArtBindingTest.cpp, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#include "StdInc.h"
#include "HeroCommandFixture.h"
#include "HistoricalHasteFixture.h"
#include "../../../lib/GameSettings.h"
#include "../../../lib/entities/hero/NewHorizonsSpecialtyArtwork.h"
#include "../../../lib/entities/hero/NewHorizonsOrdinaryCreatureSpecialties.h"
#include "../../../client/windows/HeroSpecialtyPresentation.h"
#include "../../../lib/GameConstants.h"
#include "../../../lib/modding/CModHandler.h"
#include <array>
#include <tuple>
#include <string_view>

namespace
{
struct BindingCase
{
	const char * hero;
	const char * policy;
	const char * artwork;
};

constexpr std::array<BindingCase, 7> bindings = {{
	{"core:andra", "bottomlessMindSpecialty", "newHorizons/heroSpecialties/AndraBottomlessMind"},
	{"core:thorgrim", "masterSpellwardSpecialty", "newHorizons/heroSpecialties/ThorgrimMasterSpellward"},
	{"core:serena", "arcanePreparationSpecialty", "newHorizons/heroSpecialties/SerenaArcanePreparation"},
	{"core:gem", "druidSpecialties", "newHorizons/heroSpecialties/GemRestorativeSorceress"},
	{"core:elleshar", "druidSpecialties", "newHorizons/heroSpecialties/EllesharHighLore"},
	{"core:malcom", "druidSpecialties", "newHorizons/heroSpecialties/MalcomNaturalPhilosopher"},
	{"core:daremyth", "fortuneChildSpecialty", "newHorizons/heroSpecialties/DaremythFortunesChild"}
}};

// Preserve the creature-line contract captured before the optional ordinary policy existed.
JsonNode historicalCreatureLineRules()
{
	JsonNode rules(JsonPath::builtin("config/newHorizonsHeroes"));
	rules["additionalSpecialties"].Struct().erase("ordinaryCreatureSpecialties");
	rules["additionalSpecialties"]["preparedCreatureSpecialties"]["heroes"].Struct().erase("core:pasis");
	rules["revisedSpecialties"].Struct().erase("confluxLevelScaling");
	return rules;
}

const CHero & prototype(const char * id)
{
	return *HeroTypeID(HeroTypeID::decode(id)).toHeroType();
}
}

class NewHorizonsSpecialtyArtBindingTest : public HeroCommandFixture
{
protected:
	bool historicalCreatureLineCapture = false;
	void mapLoaded(CMap * loaded) override
	{
		useRevisedOrders = true;
		HeroCommandFixture::mapLoaded(loaded);
		if(historicalCreatureLineCapture)
		{
			auto development = historicalCreatureLineRules();
			development.setOverrideFlag(true);
			loaded->overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS, development);
		}
	}

	void SetUp() override
	{
		HeroCommandFixture::SetUp();
		if(!vstd::contains(LIBRARY->modh->getActiveMods(), GameConstants::NEW_HORIZONS_MOD_SCOPE))
			GTEST_SKIP() << "Requires New Horizons content";
	}
};

TEST_F(NewHorizonsSpecialtyArtBindingTest, ExplicitPoliciesBindSevenDistinctNativeResourcePairs)
{
	const JsonNode development(JsonPath::builtin("config/newHorizonsHeroes"));
	const JsonNode magic(JsonPath::builtin("config/newHorizonsMagic"));
	for(const auto & row : bindings)
	{
		SCOPED_TRACE(row.hero);
		const auto & hero = prototype(row.hero);
		const auto metadata = newHorizonsHeroes::resolveSpecialtyPresentation(
			hero, development, magic, std::nullopt);
		ASSERT_TRUE(metadata.artwork);
		EXPECT_EQ(*metadata.artwork, row.artwork);
		const auto view = heroSpecialtyPresentation(hero, metadata);
		EXPECT_EQ(view.animation().getOriginalName(), std::string(row.artwork) + "/44");
		EXPECT_EQ(view.animation(true).getOriginalName(), std::string(row.artwork) + "/32");
		EXPECT_EQ(view.frame(), 0u);
		EXPECT_EQ(view.name, metadata.name);
		EXPECT_EQ(view.description, metadata.summary.empty() ? metadata.description : metadata.summary);
		EXPECT_EQ(view.details, metadata.summary.empty() ? "" : metadata.description);
		EXPECT_EQ(view.skill, metadata.skill);
		EXPECT_EQ(view.spell, metadata.spell);
	}
}

TEST_F(NewHorizonsSpecialtyArtBindingTest, ExplicitArtOutranksBothSkillAndSpellAliases)
{
	for(const auto & row : bindings)
	{
		SCOPED_TRACE(row.hero);
		newHorizonsHeroes::SpecialtyPresentation metadata;
		metadata.name = "captured name";
		metadata.description = "captured description";
		metadata.skill = SecondarySkill(SecondarySkill::WISDOM);
		metadata.spell = SpellID::CURE;
		metadata.artwork = row.artwork;
		const auto view = heroSpecialtyPresentation(prototype(row.hero), metadata);
		EXPECT_EQ(view.animation().getOriginalName(), std::string(row.artwork) + "/44");
		EXPECT_EQ(view.animation(true).getOriginalName(), std::string(row.artwork) + "/32");
		EXPECT_EQ(view.frame(), 0u);
		EXPECT_EQ(view.name, metadata.name);
		EXPECT_EQ(view.description, metadata.summary.empty() ? metadata.description : metadata.summary);
		EXPECT_EQ(view.details, metadata.summary.empty() ? "" : metadata.description);
		EXPECT_EQ(view.skill, metadata.skill);
		EXPECT_EQ(view.spell, metadata.spell);
	}
}

TEST_F(NewHorizonsSpecialtyArtBindingTest, AbsentCapturedPoliciesDoNotSelectInstalledArt)
{
	const JsonNode configured(JsonPath::builtin("config/newHorizonsHeroes"));
	const JsonNode magic(JsonPath::builtin("config/newHorizonsMagic"));
	for(const auto & row : bindings)
	{
		SCOPED_TRACE(row.hero);
		auto historical = configured;
		historical.Struct().erase(row.policy);
		// A capture without the policy also predates the revised (Castle, Rampart) rows.
		historical.Struct().erase("revisedSpecialties");
		const auto view = newHorizonsHeroes::resolveSpecialtyPresentation(
			prototype(row.hero), historical, magic, std::nullopt);
		EXPECT_FALSE(view.artwork);
		const auto legacy = newHorizonsHeroes::resolveSpecialtyPresentation(
			prototype(row.hero), JsonNode(), magic, std::nullopt);
		EXPECT_FALSE(legacy.artwork);
		const auto card = heroSpecialtyPresentation(prototype(row.hero), legacy);
		EXPECT_EQ(card.animation().getOriginalName(), "UN44");
		EXPECT_EQ(card.animation(true).getOriginalName(), "UN32");
		EXPECT_EQ(card.frame(), prototype(row.hero).imageIndex);
	}
}

TEST_F(NewHorizonsSpecialtyArtBindingTest, SerenaNeedsActiveCapturedSpellPointRules)
{
	const JsonNode development(JsonPath::builtin("config/newHorizonsHeroes"));
	const auto metadata = newHorizonsHeroes::resolveSpecialtyPresentation(
		prototype("core:serena"), development, JsonNode(), std::nullopt);
	EXPECT_FALSE(metadata.artwork);
}

TEST_F(NewHorizonsSpecialtyArtBindingTest, HistoricalDaremythKeepsHasteSuccessor)
{
	JsonNode development(JsonPath::builtin("config/newHorizonsHeroes"));
	development.Struct().erase("fortuneChildSpecialty");
	const auto magic = historicalHasteMagicRules();
	const auto metadata = newHorizonsHeroes::resolveSpecialtyPresentation(
		prototype("core:daremyth"), development, magic, std::nullopt);
	EXPECT_FALSE(metadata.artwork);
	EXPECT_EQ(metadata.spell, SpellID(SpellID::HASTE));
	const auto view = heroSpecialtyPresentation(prototype("core:daremyth"), metadata);
	EXPECT_EQ(view.animation().getOriginalName(), "SPELLSCR");
	EXPECT_EQ(view.animation(true).getOriginalName(), "SPELLSCR");
	EXPECT_EQ(view.frame(), SpellID(SpellID::HASTE).toSpell()->getIconIndex());
}

TEST_F(NewHorizonsSpecialtyArtBindingTest, FortressScalingKeepsGerwulfsCapturedOrdinaryArtwork)
{
	const JsonNode development(JsonPath::builtin("config/newHorizonsHeroes"));
	const JsonNode magic(JsonPath::builtin("config/newHorizonsMagic"));
	const auto metadata = newHorizonsHeroes::resolveSpecialtyPresentation(
		prototype("core:gerwulf"), development, magic, CreatureID(CreatureID::BALLISTA));
	EXPECT_EQ(metadata.name, "Trapping Shot");
	ASSERT_TRUE(metadata.artwork);
	EXPECT_EQ(*metadata.artwork, "newHorizons/heroSpecialties/GerwulfFieldMaintenance");
	EXPECT_EQ(metadata.creature, CreatureID(CreatureID::BALLISTA));
	const auto view = heroSpecialtyPresentation(prototype("core:gerwulf"), metadata);
	EXPECT_EQ(view.animation().getOriginalName(), "newHorizons/heroSpecialties/GerwulfFieldMaintenance/44");
	EXPECT_EQ(view.animation(true).getOriginalName(), "newHorizons/heroSpecialties/GerwulfFieldMaintenance/32");
}

TEST_F(NewHorizonsSpecialtyArtBindingTest, CreatureArtRequiresMatchingConvertedTargetAndPolicy)
{
	const JsonNode development = historicalCreatureLineRules();
	const JsonNode magic(JsonPath::builtin("config/newHorizonsMagic"));
	const auto wisp = CreatureID(CreatureID::decode("new-horizons:wisp"));
	const auto ballista = CreatureID(CreatureID::BALLISTA);
	for(const auto & row : std::array<std::tuple<const char *, CreatureID, const char *>, 4>{{
		{"core:monere", wisp, "newHorizons/heroSpecialties/MonereWispLine"},
		{"core:pasis", wisp, "newHorizons/heroSpecialties/PasisWispLine"},
		{"core:gerwulf", ballista, "newHorizons/heroSpecialties/GerwulfBallistaLine"},
		{"core:christian", ballista, "newHorizons/heroSpecialties/ChristianBallistaLine"}}})
	{
		const auto & [id, target, artwork] = row;
		SCOPED_TRACE(id);
		const auto & hero = prototype(id);
		const auto metadata = newHorizonsHeroes::resolveSpecialtyPresentation(
			hero, development, magic, target);
		ASSERT_TRUE(metadata.artwork);
		EXPECT_EQ(*metadata.artwork, artwork);
		EXPECT_EQ(metadata.creature, target);
		const auto view = heroSpecialtyPresentation(hero, metadata);
		EXPECT_EQ(view.animation().getOriginalName(), std::string(artwork) + "/44");
		EXPECT_EQ(view.animation(true).getOriginalName(), std::string(artwork) + "/32");
		EXPECT_EQ(view.frame(), 0u);
		auto disabled = development;
		disabled.Struct().erase("creatureLineSpecialties");
		EXPECT_FALSE(newHorizonsHeroes::resolveSpecialtyPresentation(
			hero, disabled, magic, target).artwork);
		EXPECT_FALSE(newHorizonsHeroes::resolveSpecialtyPresentation(
			hero, JsonNode(), magic, target).artwork);
		EXPECT_FALSE(newHorizonsHeroes::resolveSpecialtyPresentation(
			hero, development, magic, CreatureID(CreatureID::ARCHER)).artwork);
	}
	// An absent target never consults installed Wisp defaults for either legacy hero.
	for(const char * id : {"core:monere", "core:pasis"})
		EXPECT_FALSE(newHorizonsHeroes::resolveSpecialtyPresentation(prototype(id),
			development, magic, std::nullopt).artwork);
	// Unselected heroes do not inherit another hero's artwork for the same target.
	EXPECT_FALSE(newHorizonsHeroes::resolveSpecialtyPresentation(prototype("core:valeska"),
		development, magic, ballista).artwork);
}

class CapturedOrdinaryArtPairTest : public NewHorizonsSpecialtyArtBindingTest, public testing::WithParamInterface<bool> {};
TEST_P(CapturedOrdinaryArtPairTest, CurrentAndAuthoredOmissionKeepTheirSelectedNativePairsWithoutMutation)
{
	historicalCreatureLineCapture = GetParam();
	TinyH3M::TinyH3MBuilder builder(EMapFormat::SOD);
	builder.size(36, false).playerActive(PlayerColor(0)).playerActive(PlayerColor(1))
		.hero({5, 5, 0}, HeroTypeID(HeroTypeID::decode("core:pasis")), PlayerColor(0))
		.hero({6, 5, 0}, HeroTypeID(HeroTypeID::decode("core:christian")), PlayerColor(0))
		.hero({24, 24, 0}, HeroTypeID(HeroTypeID::decode("core:orrin")), PlayerColor(1));
	startWithMap(std::move(builder));
	for(const auto & [position, target, artwork] : std::array{
		std::tuple{int3(5, 5, 0), CreatureID(CreatureID::decode("new-horizons:wisp")),
			GetParam() ? "newHorizons/heroSpecialties/PasisWispLine" : "newHorizons/heroSpecialties/PasisPrismaticScreen"},
		std::tuple{int3(6, 5, 0), CreatureID(CreatureID::BALLISTA),
			GetParam() ? "newHorizons/heroSpecialties/ChristianBallistaLine" : "newHorizons/heroSpecialties/ChristianRangefinder"}})
	{
		const auto * hero = findHeroAt(position);
		ASSERT_NE(hero, nullptr);
		const auto beforeRules = hero->getPrimaryGrowthRules();
		const auto beforeBonuses = hero->getExportedBonusList().toJsonNode();
		const auto metadata = hero->getSpecialtyPresentation();
		ASSERT_TRUE(metadata.artwork);
		EXPECT_EQ(*metadata.artwork, artwork);
		EXPECT_EQ(metadata.creature, target);
		const auto view = heroSpecialtyPresentation(*hero);
		EXPECT_EQ(view.animation().getOriginalName(), std::string(artwork) + "/44");
		EXPECT_EQ(view.animation(true).getOriginalName(), std::string(artwork) + "/32");
		EXPECT_EQ(view.frame(), 0u);
		EXPECT_EQ(hero->getPrimaryGrowthRules(), beforeRules);
		EXPECT_EQ(hero->getExportedBonusList().toJsonNode(), beforeBonuses);
	}
}

INSTANTIATE_TEST_SUITE_P(CurrentAndExplicitOmission, CapturedOrdinaryArtPairTest, testing::Bool());

TEST_F(NewHorizonsSpecialtyArtBindingTest, AndraAndThorgrimNeedCapturedMagicRules)
{
	const JsonNode development(JsonPath::builtin("config/newHorizonsHeroes"));
	const JsonNode configured(JsonPath::builtin("config/newHorizonsMagic"));
	for(const char * id : {"core:andra", "core:thorgrim"})
		EXPECT_FALSE(newHorizonsHeroes::resolveSpecialtyPresentation(
			prototype(id), development, JsonNode(), std::nullopt).artwork);
	auto noWardSpell = configured;
	noWardSpell["spells"].Struct().erase("new-horizons:holyArmor");
	EXPECT_FALSE(newHorizonsHeroes::resolveSpecialtyPresentation(
		prototype("core:thorgrim"), development, noWardSpell, std::nullopt).artwork);
}

namespace
{
struct ResolvedArtCase
{
	const char * hero;
	const char * policy;
	const char * target;
	newHorizonsHeroes::detail::SpecialtyArtworkFamily family;
	const char * stem;
};
constexpr std::array<ResolvedArtCase, 95> resolvedArtCases = {{
	{"core:melodia", "remainingSpellSpecialtyReplacements", "core:bless", newHorizonsHeroes::detail::SpecialtyArtworkFamily::Spell, "MelodiaBless"},
	{"core:pyre", "creatureLineSpecialties", "core:ballista", newHorizonsHeroes::detail::SpecialtyArtworkFamily::Creature, "PyreBallistaLine"},
	{"core:ash", "remainingSpellSpecialtyReplacements", "core:fireball", newHorizonsHeroes::detail::SpecialtyArtworkFamily::Spell, "AshFireball"},
	{"core:aislinn", "damageSpellSpecialties", "core:meteorShower", newHorizonsHeroes::detail::SpecialtyArtworkFamily::Spell, "AislinnMeteorShower"},
	{"core:jeddite", "nonDamageSpellSpecialties", "core:resurrection", newHorizonsHeroes::detail::SpecialtyArtworkFamily::Spell, "JedditeResurrection"},
	{"core:gurnisson", "creatureLineSpecialties", "core:ballista", newHorizonsHeroes::detail::SpecialtyArtworkFamily::Creature, "GurnissonBallistaLine"},
	{"core:terek", "nonDamageSpellSpecialties", "core:haste", newHorizonsHeroes::detail::SpecialtyArtworkFamily::Spell, "TerekHaste"},
	{"core:mirlanda", "nonDamageSpellSpecialties", "new-horizons:frailty", newHorizonsHeroes::detail::SpecialtyArtworkFamily::Spell, "MirlandaFrailty"},
	{"core:voy", "skillSpecialties", "core:logistics", newHorizonsHeroes::detail::SpecialtyArtworkFamily::Skill, "VoyLogistics"},
	{"core:inteus", "nonDamageSpellSpecialties", "new-horizons:crusade", newHorizonsHeroes::detail::SpecialtyArtworkFamily::Spell, "InteusCrusade"},
	{"core:kalt", "creatureLineSpecialties", "core:waterElemental", newHorizonsHeroes::detail::SpecialtyArtworkFamily::Creature, "KaltWaterElementalLine"},
	{"core:fiur", "creatureLineSpecialties", "core:fireElemental", newHorizonsHeroes::detail::SpecialtyArtworkFamily::Creature, "FiurFireElementalLine"},
	{"core:orrin", "skillSpecialties", "core:archery", newHorizonsHeroes::detail::SpecialtyArtworkFamily::Skill, "OrrinArchery"},
	{"core:valeska", "creatureLineSpecialties", "core:archer", newHorizonsHeroes::detail::SpecialtyArtworkFamily::Creature, "ValeskaArcherLine"},
	{"core:edric", "creatureLineSpecialties", "core:griffin", newHorizonsHeroes::detail::SpecialtyArtworkFamily::Creature, "EdricGriffinLine"},
	{"core:sorsha", "creatureLineSpecialties", "core:swordsman", newHorizonsHeroes::detail::SpecialtyArtworkFamily::Creature, "SorshaSwordsmanLine"},
	{"core:tyris", "creatureLineSpecialties", "core:cavalier", newHorizonsHeroes::detail::SpecialtyArtworkFamily::Creature, "TyrisCavalierLine"},
	{"core:ivor", "creatureLineSpecialties", "core:woodElf", newHorizonsHeroes::detail::SpecialtyArtworkFamily::Creature, "IvorElfLine"},
	{"core:ufretin", "creatureLineSpecialties", "core:dwarf", newHorizonsHeroes::detail::SpecialtyArtworkFamily::Creature, "UfretinDwarfLine"},
	{"core:ryland", "creatureLineSpecialties", "core:dendroidGuard", newHorizonsHeroes::detail::SpecialtyArtworkFamily::Creature, "RylandDendroidLine"},
	{"core:clancy", "creatureLineSpecialties", "core:unicorn", newHorizonsHeroes::detail::SpecialtyArtworkFamily::Creature, "ClancyUnicornLine"},
	{"core:aeris", "creatureLineSpecialties", "core:pegasus", newHorizonsHeroes::detail::SpecialtyArtworkFamily::Creature, "AerisPegasusLine"},
	{"core:ingham", "creatureLineSpecialties", "core:monk", newHorizonsHeroes::detail::SpecialtyArtworkFamily::Creature, "InghamMonkLine"},
	{"core:fiona", "creatureLineSpecialties", "core:hellHound", newHorizonsHeroes::detail::SpecialtyArtworkFamily::Creature, "FionaHellHoundLine"},
	{"core:ignatius", "creatureLineSpecialties", "core:imp", newHorizonsHeroes::detail::SpecialtyArtworkFamily::Creature, "IgnatiusImpLine"},
	{"core:calh", "creatureLineSpecialties", "core:gog", newHorizonsHeroes::detail::SpecialtyArtworkFamily::Creature, "CalhGogLine"},
	{"core:nymus", "creatureLineSpecialties", "core:pitFiend", newHorizonsHeroes::detail::SpecialtyArtworkFamily::Creature, "NymusPitFiendLine"},
	{"core:straker", "creatureLineSpecialties", "core:walkingDead", newHorizonsHeroes::detail::SpecialtyArtworkFamily::Creature, "StrakerWalkingDeadLine"},
	{"core:gretchin", "creatureLineSpecialties", "core:goblin", newHorizonsHeroes::detail::SpecialtyArtworkFamily::Creature, "GretchinGoblinLine"},
	{"core:shiva", "creatureLineSpecialties", "core:roc", newHorizonsHeroes::detail::SpecialtyArtworkFamily::Creature, "ShivaRocLine"},
	{"core:tyraxor", "creatureLineSpecialties", "core:goblinWolfRider", newHorizonsHeroes::detail::SpecialtyArtworkFamily::Creature, "TyraxorGoblinWolfRiderLine"},
	{"core:vokial", "creatureLineSpecialties", "core:vampire", newHorizonsHeroes::detail::SpecialtyArtworkFamily::Creature, "VokialVampireLine"},
	{"core:krellion", "creatureLineSpecialties", "core:ogre", newHorizonsHeroes::detail::SpecialtyArtworkFamily::Creature, "KrellionOgreLine"},
	{"core:gundula", "skillSpecialties", "core:offence", newHorizonsHeroes::detail::SpecialtyArtworkFamily::Skill, "GundulaOffenseCore"},
	{"core:dessa", "skillSpecialties", "core:logistics", newHorizonsHeroes::detail::SpecialtyArtworkFamily::Skill, "DessaLogisticsCore"},
	{"core:drakon", "creatureLineSpecialties", "core:gnoll", newHorizonsHeroes::detail::SpecialtyArtworkFamily::Creature, "DrakonGnollLine"},
	{"core:broghild", "creatureLineSpecialties", "core:wyvern", newHorizonsHeroes::detail::SpecialtyArtworkFamily::Creature, "BroghildWyvernLine"},
	{"core:alkin", "creatureLineSpecialties", "core:gorgon", newHorizonsHeroes::detail::SpecialtyArtworkFamily::Creature, "AlkinGorgonLine"},
	{"core:korbac", "creatureLineSpecialties", "core:serpentFly", newHorizonsHeroes::detail::SpecialtyArtworkFamily::Creature, "KorbacSerpentFlyLine"},
	{"core:tazar", "skillSpecialties", "core:armorer", newHorizonsHeroes::detail::SpecialtyArtworkFamily::Skill, "TazarArmorerCore"},
	{"core:wystan", "creatureLineSpecialties", "core:lizardman", newHorizonsHeroes::detail::SpecialtyArtworkFamily::Creature, "WystanLizardmanLine"},
	{"core:moandor", "creatureLineSpecialties", "core:lich", newHorizonsHeroes::detail::SpecialtyArtworkFamily::Creature, "MoandorLichLine"},
	{"core:galthran", "creatureLineSpecialties", "core:skeleton", newHorizonsHeroes::detail::SpecialtyArtworkFamily::Creature, "GalthranSkeletonLine"},
	{"core:dace", "creatureLineSpecialties", "core:minotaur", newHorizonsHeroes::detail::SpecialtyArtworkFamily::Creature, "DaceMinotaurLine"},
	{"core:ajit", "creatureLineSpecialties", "core:beholder", newHorizonsHeroes::detail::SpecialtyArtworkFamily::Creature, "AjitBeholderLine"},
	{"core:shakti", "creatureLineSpecialties", "core:troglodyte", newHorizonsHeroes::detail::SpecialtyArtworkFamily::Creature, "ShaktiTroglodyteLine"},
	{"core:synca", "creatureLineSpecialties", "core:manticore", newHorizonsHeroes::detail::SpecialtyArtworkFamily::Creature, "SyncaManticoreLine"},
	{"core:yog", "creatureLineSpecialties", "core:cyclop", newHorizonsHeroes::detail::SpecialtyArtworkFamily::Creature, "YogCyclopLine"},
	{"core:jabarkas", "creatureLineSpecialties", "core:orc", newHorizonsHeroes::detail::SpecialtyArtworkFamily::Creature, "JabarkasOrcLine"},
	{"core:charna", "creatureLineSpecialties", "core:wight", newHorizonsHeroes::detail::SpecialtyArtworkFamily::Creature, "CharnaWightLine"},
	{"core:tamika", "creatureLineSpecialties", "core:blackKnight", newHorizonsHeroes::detail::SpecialtyArtworkFamily::Creature, "TamikaBlackKnightLine"},
	{"core:bron", "creatureLineSpecialties", "core:basilisk", newHorizonsHeroes::detail::SpecialtyArtworkFamily::Creature, "BronBasiliskLine"},
	{"core:cragHack", "skillSpecialties", "core:offence", newHorizonsHeroes::detail::SpecialtyArtworkFamily::Skill, "CragHackOffenseCore"},
	{"core:uland", "nonDamageSpellSpecialties", "core:cure", newHorizonsHeroes::detail::SpecialtyArtworkFamily::Spell, "UlandCure"},
	{"core:alagar", "damageSpellSpecialties", "core:iceBolt", newHorizonsHeroes::detail::SpecialtyArtworkFamily::Spell, "AlagarIceBolt"},
	{"core:luna", "damageSpellSpecialties", "core:fireWall", newHorizonsHeroes::detail::SpecialtyArtworkFamily::Spell, "LunaFireWall"},
	{"core:ciele", "damageSpellSpecialties", "core:magicArrow", newHorizonsHeroes::detail::SpecialtyArtworkFamily::Spell, "CieleMagicArrow"},
	{"core:adelaide", "damageSpellSpecialties", "core:frostRing", newHorizonsHeroes::detail::SpecialtyArtworkFamily::Spell, "AdelaideFrostRing"},
	{"core:cuthbert", "nonDamageSpellSpecialties", "new-horizons:frailty", newHorizonsHeroes::detail::SpecialtyArtworkFamily::Spell, "CuthbertFrailty"},
	{"core:deemer", "damageSpellSpecialties", "core:meteorShower", newHorizonsHeroes::detail::SpecialtyArtworkFamily::Spell, "DeemerMeteorShower"},
	{"core:xarfax", "damageSpellSpecialties", "core:fireball", newHorizonsHeroes::detail::SpecialtyArtworkFamily::Spell, "XarfaxFireball"},
	{"core:septienna", "remainingSpellSpecialtyReplacements", "new-horizons:plague", newHorizonsHeroes::detail::SpecialtyArtworkFamily::Spell, "SeptiennaPlague"},
	{"core:thant", "nonDamageSpellSpecialties", "new-horizons:reanimate", newHorizonsHeroes::detail::SpecialtyArtworkFamily::Spell, "ThantReanimate"},
	{"core:coronius", "damageSpellSpecialties", "new-horizons:holyWrath", newHorizonsHeroes::detail::SpecialtyArtworkFamily::Spell, "CoroniusHolyWrath"},
	{"core:loynis", "nonDamageSpellSpecialties", "new-horizons:crusade", newHorizonsHeroes::detail::SpecialtyArtworkFamily::Spell, "LoynisCrusade"},
	{"core:adela", "nonDamageSpellSpecialties", "core:bless", newHorizonsHeroes::detail::SpecialtyArtworkFamily::Spell, "AdelaBless"},
	{"core:arlach", "creatureLineSpecialties", "core:ballista", newHorizonsHeroes::detail::SpecialtyArtworkFamily::Creature, "ArlachBallistaLine"},
	{"core:thunar", "creatureLineSpecialties", "core:earthElemental", newHorizonsHeroes::detail::SpecialtyArtworkFamily::Creature, "ThunarEarthElementalLine"},
	{"core:lacus", "creatureLineSpecialties", "core:waterElemental", newHorizonsHeroes::detail::SpecialtyArtworkFamily::Creature, "LacusWaterElementalLine"},
	{"core:ignissa", "creatureLineSpecialties", "core:fireElemental", newHorizonsHeroes::detail::SpecialtyArtworkFamily::Creature, "IgnissaFireElementalLine"},
	{"core:xyron", "damageSpellSpecialties", "core:inferno", newHorizonsHeroes::detail::SpecialtyArtworkFamily::Spell, "XyronInferno"},
	{"core:darkstorn", "remainingSpellSpecialtyReplacements", "new-horizons:hexOfPain", newHorizonsHeroes::detail::SpecialtyArtworkFamily::Spell, "DarkstornHexOfPain"},
	{"core:merist", "nonDamageSpellSpecialties", "new-horizons:hydrasVitality", newHorizonsHeroes::detail::SpecialtyArtworkFamily::Spell, "MeristHydrasVitality"},
	{"core:sylvia", "skillSpecialties", "core:logistics", newHorizonsHeroes::detail::SpecialtyArtworkFamily::Skill, "SylviaLogisticsCore"},
	{"core:lordHaart", "skillSpecialties", "core:estates", newHorizonsHeroes::detail::SpecialtyArtworkFamily::Skill, "LordHaartEstatesCore"},
	{"core:piquedram", "creatureLineSpecialties", "core:stoneGargoyle", newHorizonsHeroes::detail::SpecialtyArtworkFamily::Creature, "PiquedramGargoyleLine"},
	{"core:erdamon", "creatureLineSpecialties", "core:earthElemental", newHorizonsHeroes::detail::SpecialtyArtworkFamily::Creature, "ErdamonEarthElementalLine"},
	{"core:kyrre", "skillSpecialties", "core:logistics", newHorizonsHeroes::detail::SpecialtyArtworkFamily::Skill, "KyrreLogistics"},
	{"core:alamar", "nonDamageSpellSpecialties", "core:resurrection", newHorizonsHeroes::detail::SpecialtyArtworkFamily::Spell, "AlamarResurrection"},
	{"core:mephala", "skillSpecialties", "core:armorer", newHorizonsHeroes::detail::SpecialtyArtworkFamily::Skill, "MephalaArmorer"},
	{"core:vey", "creatureLineSpecialties", "core:ogre", newHorizonsHeroes::detail::SpecialtyArtworkFamily::Creature, "VeyOgreLine"},
	{"core:josephine", "creatureLineSpecialties", "core:ironGolem", newHorizonsHeroes::detail::SpecialtyArtworkFamily::Creature, "JosephineGolemLine"},
	{"core:torosar", "creatureLineSpecialties", "core:ballista", newHorizonsHeroes::detail::SpecialtyArtworkFamily::Creature, "TorosarBallistaLine"},
	{"core:fafner", "creatureLineSpecialties", "core:naga", newHorizonsHeroes::detail::SpecialtyArtworkFamily::Creature, "FafnerNagaLine"},
	{"core:theodorus", "creatureLineSpecialties", "core:mage", newHorizonsHeroes::detail::SpecialtyArtworkFamily::Creature, "TheodorusMageLine"},
	{"core:lorelei", "creatureLineSpecialties", "core:harpy", newHorizonsHeroes::detail::SpecialtyArtworkFamily::Creature, "LoreleiHarpyLine"},
	{"core:marius", "creatureLineSpecialties", "core:demon", newHorizonsHeroes::detail::SpecialtyArtworkFamily::Creature, "MariusDemonLine"},
	{"core:brissa", "nonDamageSpellSpecialties", "core:haste", newHorizonsHeroes::detail::SpecialtyArtworkFamily::Spell, "BrissaHaste"},
	{"core:aenain", "nonDamageSpellSpecialties", "new-horizons:frailty", newHorizonsHeroes::detail::SpecialtyArtworkFamily::Spell, "AenainFrailty"},
	{"core:olema", "nonDamageSpellSpecialties", "new-horizons:frailty", newHorizonsHeroes::detail::SpecialtyArtworkFamily::Spell, "OlemaFrailty"},
	{"core:xsi", "nonDamageSpellSpecialties", "new-horizons:frailty", newHorizonsHeroes::detail::SpecialtyArtworkFamily::Spell, "XsiFrailty"},
	{"core:astral", "remainingSpellSpecialtyReplacements", "new-horizons:phantomArmy", newHorizonsHeroes::detail::SpecialtyArtworkFamily::Spell, "AstralPhantomArmy"},
	{"core:cyra", "nonDamageSpellSpecialties", "core:haste", newHorizonsHeroes::detail::SpecialtyArtworkFamily::Spell, "CyraHaste"},
	{"core:rashka", "creatureLineSpecialties", "core:efreet", newHorizonsHeroes::detail::SpecialtyArtworkFamily::Creature, "RashkaEfreetLine"},
	{"core:labetha", "nonDamageSpellSpecialties", "new-horizons:guardianSpirit", newHorizonsHeroes::detail::SpecialtyArtworkFamily::Spell, "LabethaGuardianSpirit"},
}};

// Selected ordinary definitions are pinned independently of the live capture
// and presentation helpers. The generic95 registration cases above stay intact.
constexpr std::array<ResolvedArtCase, 44> approvedOrdinaryArtCases = {{
	{"core:gurnisson", "ordinaryCreatureSpecialties", "core:ballista", newHorizonsHeroes::detail::SpecialtyArtworkFamily::Creature, "GurnissonHeavyBattery"},
	{"core:kalt", "ordinaryCreatureSpecialties", "core:waterElemental", newHorizonsHeroes::detail::SpecialtyArtworkFamily::Creature, "KaltTidalRenewal"},
	{"core:valeska", "ordinaryCreatureSpecialties", "core:archer", newHorizonsHeroes::detail::SpecialtyArtworkFamily::Creature, "ValeskaCloseQuartersDrill"},
	{"core:sorsha", "ordinaryCreatureSpecialties", "core:swordsman", newHorizonsHeroes::detail::SpecialtyArtworkFamily::Creature, "SorshaShieldAndSword"},
	{"core:tyris", "ordinaryCreatureSpecialties", "core:cavalier", newHorizonsHeroes::detail::SpecialtyArtworkFamily::Creature, "TyrisLanceFormation"},
	{"core:ufretin", "ordinaryCreatureSpecialties", "core:dwarf", newHorizonsHeroes::detail::SpecialtyArtworkFamily::Creature, "UfretinRunicEndurance"},
	{"core:ryland", "ordinaryCreatureSpecialties", "core:dendroidGuard", newHorizonsHeroes::detail::SpecialtyArtworkFamily::Creature, "RylandLivingBastion"},
	{"core:clancy", "ordinaryCreatureSpecialties", "core:unicorn", newHorizonsHeroes::detail::SpecialtyArtworkFamily::Creature, "ClancyUnicornSanctuary"},
	{"core:aeris", "ordinaryCreatureSpecialties", "core:pegasus", newHorizonsHeroes::detail::SpecialtyArtworkFamily::Creature, "AerisWingbeat"},
	{"core:ingham", "ordinaryCreatureSpecialties", "core:monk", newHorizonsHeroes::detail::SpecialtyArtworkFamily::Creature, "InghamConsecratedTarget"},
	{"core:fiona", "ordinaryCreatureSpecialties", "core:hellHound", newHorizonsHeroes::detail::SpecialtyArtworkFamily::Creature, "FionaPackPursuit"},
	{"core:calh", "ordinaryCreatureSpecialties", "core:gog", newHorizonsHeroes::detail::SpecialtyArtworkFamily::Creature, "CalhScorchingImpact"},
	{"core:nymus", "ordinaryCreatureSpecialties", "core:pitFiend", newHorizonsHeroes::detail::SpecialtyArtworkFamily::Creature, "NymusCruelOverseer"},
	{"core:straker", "ordinaryCreatureSpecialties", "core:walkingDead", newHorizonsHeroes::detail::SpecialtyArtworkFamily::Creature, "StrakerSepulchralGrip"},
	{"core:gretchin", "ordinaryCreatureSpecialties", "core:goblin", newHorizonsHeroes::detail::SpecialtyArtworkFamily::Creature, "GretchinMobPressure"},
	{"core:shiva", "ordinaryCreatureSpecialties", "core:roc", newHorizonsHeroes::detail::SpecialtyArtworkFamily::Creature, "ShivaStormWings"},
	{"core:tyraxor", "ordinaryCreatureSpecialties", "core:goblinWolfRider", newHorizonsHeroes::detail::SpecialtyArtworkFamily::Creature, "TyraxorRidersExploit"},
	{"core:vokial", "ordinaryCreatureSpecialties", "core:vampire", newHorizonsHeroes::detail::SpecialtyArtworkFamily::Creature, "VokialBloodScent"},
	{"core:krellion", "ordinaryCreatureSpecialties", "core:ogre", newHorizonsHeroes::detail::SpecialtyArtworkFamily::Creature, "KrellionOgreBulwark"},
	{"core:drakon", "ordinaryCreatureSpecialties", "core:gnoll", newHorizonsHeroes::detail::SpecialtyArtworkFamily::Creature, "DrakonGnollHarriers"},
	{"core:broghild", "ordinaryCreatureSpecialties", "core:wyvern", newHorizonsHeroes::detail::SpecialtyArtworkFamily::Creature, "BroghildWyvernsPrey"},
	{"core:alkin", "ordinaryCreatureSpecialties", "core:gorgon", newHorizonsHeroes::detail::SpecialtyArtworkFamily::Creature, "AlkinIronHide"},
	{"core:korbac", "ordinaryCreatureSpecialties", "core:serpentFly", newHorizonsHeroes::detail::SpecialtyArtworkFamily::Creature, "KorbacEvasiveFlight"},
	{"core:wystan", "ordinaryCreatureSpecialties", "core:lizardman", newHorizonsHeroes::detail::SpecialtyArtworkFamily::Creature, "WystanMarshSharpshooter"},
	{"core:moandor", "ordinaryCreatureSpecialties", "core:lich", newHorizonsHeroes::detail::SpecialtyArtworkFamily::Creature, "MoandorGraveDust"},
	{"core:galthran", "ordinaryCreatureSpecialties", "core:skeleton", newHorizonsHeroes::detail::SpecialtyArtworkFamily::Creature, "GalthranBoneFormation"},
	{"core:dace", "ordinaryCreatureSpecialties", "core:minotaur", newHorizonsHeroes::detail::SpecialtyArtworkFamily::Creature, "DaceUnbrokenChallenge"},
	{"core:shakti", "ordinaryCreatureSpecialties", "core:troglodyte", newHorizonsHeroes::detail::SpecialtyArtworkFamily::Creature, "ShaktiMassedSpears"},
	{"core:synca", "ordinaryCreatureSpecialties", "core:manticore", newHorizonsHeroes::detail::SpecialtyArtworkFamily::Creature, "SyncaToxicSting"},
	{"core:yog", "ordinaryCreatureSpecialties", "core:cyclop", newHorizonsHeroes::detail::SpecialtyArtworkFamily::Creature, "YogCyclopeanBreach"},
	{"core:jabarkas", "ordinaryCreatureSpecialties", "core:orc", newHorizonsHeroes::detail::SpecialtyArtworkFamily::Creature, "JabarkasCruelVolley"},
	{"core:charna", "ordinaryCreatureSpecialties", "core:wight", newHorizonsHeroes::detail::SpecialtyArtworkFamily::Creature, "CharnaChillingPresence"},
	{"core:thunar", "ordinaryCreatureSpecialties", "core:earthElemental", newHorizonsHeroes::detail::SpecialtyArtworkFamily::Creature, "ThunarEarthshaper"},
	{"core:lacus", "ordinaryCreatureSpecialties", "core:waterElemental", newHorizonsHeroes::detail::SpecialtyArtworkFamily::Creature, "LacusUndertow"},
	{"core:ignissa", "ordinaryCreatureSpecialties", "core:fireElemental", newHorizonsHeroes::detail::SpecialtyArtworkFamily::Creature, "IgnissaEmberbrand"},
	{"core:piquedram", "ordinaryCreatureSpecialties", "core:stoneGargoyle", newHorizonsHeroes::detail::SpecialtyArtworkFamily::Creature, "PiquedramStoneSentinel"},
	{"core:erdamon", "ordinaryCreatureSpecialties", "core:earthElemental", newHorizonsHeroes::detail::SpecialtyArtworkFamily::Creature, "ErdamonStonecaller"},
	{"core:vey", "ordinaryCreatureSpecialties", "core:ogreMage", newHorizonsHeroes::detail::SpecialtyArtworkFamily::Creature, "VeyOgreWarcaller"},
	{"core:josephine", "ordinaryCreatureSpecialties", "core:stoneGolem", newHorizonsHeroes::detail::SpecialtyArtworkFamily::Creature, "JosephineFieldReassembly"},
	{"core:torosar", "ordinaryCreatureSpecialties", "core:ballista", newHorizonsHeroes::detail::SpecialtyArtworkFamily::Creature, "TorosarGunneryProfessor"},
	{"core:theodorus", "ordinaryCreatureSpecialties", "core:mage", newHorizonsHeroes::detail::SpecialtyArtworkFamily::Creature, "TheodorusMeasuredVolley"},
	{"core:lorelei", "ordinaryCreatureSpecialties", "core:harpy", newHorizonsHeroes::detail::SpecialtyArtworkFamily::Creature, "LoreleiFeatheredFeint"},
	{"core:marius", "ordinaryCreatureSpecialties", "core:demon", newHorizonsHeroes::detail::SpecialtyArtworkFamily::Creature, "MariusDemonicSolidarity"},
	{"core:rashka", "ordinaryCreatureSpecialties", "core:efreet", newHorizonsHeroes::detail::SpecialtyArtworkFamily::Creature, "RashkaCinderReprisal"},
}};
const ResolvedArtCase & currentExpectedArt(const ResolvedArtCase & generic)
{
	for(const auto & current : approvedOrdinaryArtCases)
		if(std::string_view(current.hero) == generic.hero) return current;
	return generic;
}

void expectResolvedArt(const CHero & hero, const newHorizonsHeroes::SpecialtyPresentation & metadata,
	const ResolvedArtCase & row)
{
	const std::string artwork = "newHorizons/heroSpecialties/" + std::string(row.stem);
	ASSERT_TRUE(metadata.artwork);
	EXPECT_EQ(*metadata.artwork, artwork);
	using Family = newHorizonsHeroes::detail::SpecialtyArtworkFamily;
	if(row.family == Family::Creature)
	{
		ASSERT_TRUE(metadata.creature);
		EXPECT_EQ(metadata.creature->toCreature()->getJsonKey(), row.target);
	}
	else if(row.family == Family::Spell)
	{
		ASSERT_TRUE(metadata.spell);
		EXPECT_EQ(metadata.spell->toSpell()->getJsonKey(), row.target);
	}
	else
	{
		ASSERT_TRUE(metadata.skill);
		EXPECT_EQ(metadata.skill->toEntity(LIBRARY)->getJsonKey(), row.target);
	}
	const auto view = heroSpecialtyPresentation(hero, metadata);
	EXPECT_EQ(view.animation().getOriginalName(), artwork + "/44");
	EXPECT_EQ(view.animation(true).getOriginalName(), artwork + "/32");
	EXPECT_EQ(view.frame(), 0u);
}
}

TEST_F(NewHorizonsSpecialtyArtBindingTest, ResolvedArtworkLookupRequiresExactHeroFamilyAndTarget)
{
	using namespace newHorizonsHeroes::detail;
	for(const auto & row : resolvedArtCases)
	{
		SCOPED_TRACE(row.hero);
		EXPECT_EQ(resolvedSpecialtyArtwork(row.hero, row.family, row.target),
			"newHorizons/heroSpecialties/" + std::string(row.stem));
		EXPECT_FALSE(resolvedSpecialtyArtwork("core:caitlin", row.family, row.target));
		EXPECT_FALSE(resolvedSpecialtyArtwork(row.hero, row.family, "core:pikeman"));
		const auto wrongFamily = row.family == SpecialtyArtworkFamily::Spell
			? SpecialtyArtworkFamily::Skill : SpecialtyArtworkFamily::Spell;
		EXPECT_FALSE(resolvedSpecialtyArtwork(row.hero, wrongFamily, row.target));
	}
}

namespace
{
const char * hasteReplacement(std::string_view key)
{
	if(key == "core:terek") return "strongman";
	if(key == "core:brissa") return "battleTested";
	if(key == "core:cyra") return "focusMagicSpecialty";
	return nullptr;
}

// Represent the unmodified core spellFixedAdditive producer without registering
// a second hero or replacing any translated strings in the running library.
class HistoricalHastePrototype final : public CHero
{
	const CHero & source;

public:
	explicit HistoricalHastePrototype(const CHero & original) : source(original)
	{
		imageIndex = source.imageIndex;
		heroClass = source.heroClass;
		const SpellID spell(SpellID::HASTE);
		spells.insert(spell);
		auto bonus = std::make_shared<Bonus>();
		bonus->type = BonusType::SPECIAL_PECULIAR_ENCHANT;
		bonus->subtype = BonusSubtypeID(spell);
		bonus->duration = BonusDuration::PERMANENT;
		bonus->source = BonusSource::HERO_SPECIAL;
		bonus->sid = BonusSourceID(source.getId());
		specialty.push_back(bonus);
		nonDamageSpellSpecialtyProducers.push_back({spell, bonus, true});
	}
	std::string getJsonKey() const override { return source.getJsonKey(); }
	HeroTypeID getId() const override { return source.getId(); }
	std::string getSpecialtyNameTranslated() const override { return source.getSpecialtyNameTranslated(); }
	std::string getSpecialtyDescriptionTranslated() const override { return source.getSpecialtyDescriptionTranslated(); }
};

void expectHistoricalHaste(const CGHeroInstance & live, const ResolvedArtCase & row, const char * replacement)
{
	const std::string key = row.hero;
	const JsonNode core(JsonPath::builtin(key == "core:terek" ? "config/heroes/stronghold"
		: key == "core:cyra" ? "config/heroes/tower" : "config/heroes/conflux"));
	const auto & original = core[key.substr(5)]["specialty"];
	ASSERT_EQ(original["spellFixedAdditive"].String(), "haste");
	ASSERT_TRUE(original["spellFixedValues"].isNull());
	const HistoricalHastePrototype hero(*live.getHeroType());
	auto rules = live.getPrimaryGrowthRules();
	ASSERT_EQ(rules["revisedSpecialties"].Struct().erase(replacement), 1u);
	const auto preview = newHorizonsHeroes::resolveSpecialtyPresentation(hero, rules, live.getMagicRules(), std::nullopt);
	expectResolvedArt(hero, preview, row);
	rules.Struct().erase("nonDamageSpellSpecialties");
	rules.Struct().erase("remainingSpellSpecialtyReplacements");
	EXPECT_FALSE(newHorizonsHeroes::resolveSpecialtyPresentation(hero, rules, live.getMagicRules(), std::nullopt).artwork);
}

void expectHasteSuccessor(const CHero & hero, const newHorizonsHeroes::SpecialtyPresentation & metadata)
{
	const auto view = heroSpecialtyPresentation(hero, metadata);
	const auto id = hero.getJsonKey();
	if(id == "core:brissa")
	{
		EXPECT_EQ(metadata.name, "Battle-Tested");
		EXPECT_FALSE(metadata.artwork);
		EXPECT_FALSE(metadata.spell);
		ASSERT_TRUE(metadata.primarySkill);
		EXPECT_EQ(*metadata.primarySkill, PrimarySkill::SPELL_POWER);
		EXPECT_EQ(view.animation().getOriginalName(), "PSKIL42");
		EXPECT_EQ(view.animation(true).getOriginalName(), "PSKIL32");
		EXPECT_EQ(view.frame(), static_cast<size_t>(metadata.primarySkill->getNum()));
		return;
	}
	const bool cyra = id == "core:cyra";
	if(cyra)
	{
		EXPECT_EQ(metadata.name, "Focus Magic");
		ASSERT_TRUE(metadata.spell);
		EXPECT_EQ(metadata.spell->toSpell()->getJsonKey(), "new-horizons:focusMagic");
	}
	else
	{
		ASSERT_EQ(id, "core:terek");
		EXPECT_EQ(metadata.name, "Mens Sana in Corpore Sano");
		EXPECT_FALSE(metadata.spell);
	}
	const std::string artwork = cyra ? "newHorizons/heroSpecialties/CyraHaste"
		: "newHorizons/heroSpecialties/TerekMensSanaInCorporeSano";
	ASSERT_TRUE(metadata.artwork);
	EXPECT_EQ(*metadata.artwork, artwork);
	EXPECT_EQ(view.animation().getOriginalName(), artwork + "/44");
	EXPECT_EQ(view.animation(true).getOriginalName(), artwork + "/32");
	EXPECT_EQ(view.frame(), 0u);
}
}

class ResolvedSpecialtyArtTest : public NewHorizonsSpecialtyArtBindingTest,
	public testing::WithParamInterface<size_t>
{
protected:
	bool historical = false;

	void mapLoaded(CMap * loaded) override
	{
		useRevisedOrders = true;
		HeroCommandFixture::mapLoaded(loaded);
		JsonNode development(JsonPath::builtin("config/newHorizonsHeroes"));
		// Pin the six-row revised family retained by the B5 artwork fixtures
		// (cc2733fc8570), including the three Castle adventure positive controls.
		// Later faction replacements belong to their dedicated artwork tests.
		constexpr char historicalRevised[] = R"({
			"version": 1,
			"lordOfTheCrypts": {"skeletonGrowthPerLevel": 1},
			"levelScaling": {"percentOfBasePerLevel": 3},
			"forcedMarch": {"movementPercent": 20, "movementPercentPerLevel": 2, "maximumMovementPercent": 60, "moralePenalty": 1},
			"wellConnected": {"discountPermille": 50, "discountPermillePerLevel": 5, "maximumDiscountPermille": 150, "combinedDiscountCapPercent": 25},
			"almsOfTheFaithful": {"donationPercent": 20, "donationPercentPerLevel": 2, "maximumDonationPercent": 60}
		})";
		auto revised = JsonNode(historicalRevised, sizeof(historicalRevised) - 1, "HistoricalSpecialtyArtworkRules");
		revised.setModScope(development["revisedSpecialties"].getModScope());
		if(const auto * key = hasteReplacement(resolvedArtCases.at(GetParam()).hero); key && !historical)
			revised[key] = development["revisedSpecialties"][key];
		development["revisedSpecialties"] = std::move(revised);
		// Pin both sides of the artwork comparison before later personal replacements.
		for(const auto * key : {"petrifyingBloodSpecialty", "livingInfernoSpecialty",
			"dreadCavalrySpecialty", "chosenSpecialties"})
			development.Struct().erase(key);
		auto & additional = development["additionalSpecialties"];
		for(const auto * key : {"manaLeeches", "aerialSupremacy", "forestAmbush", "paralyzingGaze", "serpentsEmbrace"})
			additional.Struct().erase(key);
		auto & ordinary = additional["ordinaryCreatureSpecialties"];
		ordinary["ironHideReductionPercent"].Integer() = 30;
		ordinary["featheredFeintPhysicalReductionIgnorePercent"].Integer() = 20;
		if(historical)
		{
			const std::string_view policy = resolvedArtCases.at(GetParam()).policy;
			if(std::string_view(currentExpectedArt(resolvedArtCases.at(GetParam())).policy) == "ordinaryCreatureSpecialties")
				development["additionalSpecialties"].Struct().erase("ordinaryCreatureSpecialties");
			development.Struct().erase(std::string(policy));
			// Revised Castle adventure specialties replace the skill specialty they retire.
			for(const auto * revised : {"forcedMarch", "wellConnected", "almsOfTheFaithful"})
				development["revisedSpecialties"].Struct().erase(revised);
			// Remove dependent opt-ins too, retaining a valid historical context.
			if(policy == "creatureLineSpecialties")
				development.Struct().erase("defaultCreatureLineReplacements");
			if(policy == "damageSpellSpecialties" || policy == "nonDamageSpellSpecialties")
				development.Struct().erase("remainingSpellSpecialtyReplacements");
		}
		development.setOverrideFlag(true);
		loaded->overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS, development);
		JsonNode magic(JsonPath::builtin("config/newHorizonsMagic"));
		// The selected targets were Crusade and hero-cast Haste in this capture.
		magic["spells"].Struct().erase("new-horizons:theChosen");
		magic["spells"]["new-horizons:crusade"].Struct().erase("active");
		magic["spells"]["core:haste"].Struct().erase("heroAccess");
		magic.setOverrideFlag(true);
		loaded->overrideGameSetting(EGameSettings::MAGIC_NEW_HORIZONS, magic);
	}

	void prepare()
	{
		TinyH3M::TinyH3MBuilder builder(EMapFormat::SOD);
		builder.size(36, false).playerActive(PlayerColor(0)).playerActive(PlayerColor(1))
			.hero({5, 5, 0}, HeroTypeID(HeroTypeID::decode(resolvedArtCases.at(GetParam()).hero)), PlayerColor(0))
			.hero({24, 24, 0}, HeroTypeID(HeroTypeID::decode("core:christian")), PlayerColor(1));
		startWithMap(std::move(builder));
	}
};

TEST_P(ResolvedSpecialtyArtTest, CapturedMechanicAndStartingProjectionUseSameArtWithoutMutation)
{
	prepare();
	const auto & row = currentExpectedArt(resolvedArtCases.at(GetParam()));
	SCOPED_TRACE(row.hero);
	const auto * hero = findHeroAt({5, 5, 0});
	ASSERT_NE(hero, nullptr);
	const auto beforeRules = hero->getPrimaryGrowthRules();
	const auto beforeBonuses = hero->getExportedBonusList().toJsonNode();
	const auto metadata = hero->getSpecialtyPresentation();
	const auto preview = newHorizonsHeroes::resolveSpecialtyPresentation(*hero->getHeroType(),
		hero->getPrimaryGrowthRules(), hero->getMagicRules(), metadata.creature);
	if(const auto * successor = hasteReplacement(row.hero))
	{
		expectHistoricalHaste(*hero, row, successor);
		expectHasteSuccessor(*hero->getHeroType(), metadata);
		expectHasteSuccessor(*hero->getHeroType(), preview);
	}
	else
	{
		expectResolvedArt(*hero->getHeroType(), metadata, row);
		expectResolvedArt(*hero->getHeroType(), preview, row);
	}
	EXPECT_EQ(metadata.name, preview.name);
	if(std::string_view(row.hero) == "core:brissa")
	{
		ASSERT_EQ(hero->getBattleTestedSpellPower(), 0);
		EXPECT_EQ(metadata.description, preview.description + " Spell Power earned through Battle-Tested so far is 0.");
	}
	else
		EXPECT_EQ(metadata.description, preview.description);
	EXPECT_EQ(hero->getPrimaryGrowthRules(), beforeRules);
	EXPECT_EQ(hero->getExportedBonusList().toJsonNode(), beforeBonuses);
}

TEST_P(ResolvedSpecialtyArtTest, AbsentCapturedGoverningPoliciesDoNotResurrectInstalledDefaults)
{
	historical = true;
	prepare();
	const auto & row = resolvedArtCases.at(GetParam());
	SCOPED_TRACE(row.hero);
	const auto * hero = findHeroAt({5, 5, 0});
	ASSERT_NE(hero, nullptr);
	EXPECT_FALSE(hero->getSpecialtyPresentation().artwork);
	EXPECT_FALSE(newHorizonsHeroes::resolveSpecialtyPresentation(*hero->getHeroType(),
		JsonNode(), hero->getMagicRules(), std::nullopt).artwork);
}

INSTANTIATE_TEST_SUITE_P(SelectedCurrentMechanics, ResolvedSpecialtyArtTest,
	testing::Range(size_t{0}, resolvedArtCases.size()));

TEST_F(NewHorizonsSpecialtyArtBindingTest, SelectedCreatureArtworkRejectsResolvedWrongLine)
{
	// Isolate the generic creature line. Later named providers resolve their
	// own creature before the caller-supplied line target is consulted.
	auto development = historicalCreatureLineRules();
	for(const auto * key : {"revisedSpecialties", "additionalSpecialties", "petrifyingBloodSpecialty",
		"livingInfernoSpecialty", "dreadCavalrySpecialty", "ghostSpecialty"})
		development.Struct().erase(key);
	const JsonNode magic(JsonPath::builtin("config/newHorizonsMagic"));
	const CreatureID other(CreatureID::decode("core:pikeman"));
	for(const auto & row : resolvedArtCases)
	{
		if(row.family != newHorizonsHeroes::detail::SpecialtyArtworkFamily::Creature)
			continue;
		SCOPED_TRACE(row.hero);
		const auto metadata = newHorizonsHeroes::resolveSpecialtyPresentation(
			prototype(row.hero), development, magic, other);
		EXPECT_EQ(metadata.creature, other);
		EXPECT_FALSE(metadata.artwork);
	}
}

TEST_F(NewHorizonsSpecialtyArtBindingTest, ZubinFireballUsesNativeSpellIcon)
{
	const JsonNode configured(JsonPath::builtin("config/newHorizonsHeroes"));
	const JsonNode magic(JsonPath::builtin("config/newHorizonsMagic"));
	const auto metadata = newHorizonsHeroes::resolveSpecialtyPresentation(
		prototype("core:zubin"), configured, magic, std::nullopt);
	EXPECT_EQ(metadata.spell, SpellID::FIREBALL);
	EXPECT_FALSE(metadata.artwork);
	EXPECT_EQ(metadata.name, SpellID(SpellID::FIREBALL).toSpell()->getNameTranslated());
	EXPECT_NE(metadata.description.find("+15%"), std::string::npos);
	const auto card = heroSpecialtyPresentation(prototype("core:zubin"), metadata);
	EXPECT_EQ(card.animation(), AnimationPath::builtin("SPELLSCR"));
	EXPECT_EQ(card.frame(), SpellID(SpellID::FIREBALL).toSpell()->getIconIndex());
}

TEST_F(NewHorizonsSpecialtyArtBindingTest, SyntheticArmorerIdentityRetainsGenericSkillFallback)
{
	class UnboundPrototype final : public CHero
	{
		const CHero & source;

	public:
		explicit UnboundPrototype(const CHero & original) : CHero(), source(original)
		{
			// Copy presentation metadata only; Entity and registered heroes stay untouched.
			imageIndex = source.imageIndex;
			secondarySkillSpecialtyAlias = source.secondarySkillSpecialtyAlias;
			for(const auto & bonus : source.specialty)
				specialty.push_back(bonus);
		}
		std::string getJsonKey() const override { return "test:unbound-armorer"; }
		HeroTypeID getId() const override { return source.getId(); }
		std::string getSpecialtyNameTranslated() const override { return source.getSpecialtyNameTranslated(); }
		std::string getSpecialtyDescriptionTranslated() const override { return source.getSpecialtyDescriptionTranslated(); }
	};
	const UnboundPrototype hero(prototype("core:mephala"));
	ASSERT_TRUE(hero.secondarySkillSpecialtyAlias);
	const auto & alias = *hero.secondarySkillSpecialtyAlias;
	ASSERT_EQ(alias.skill, SecondarySkill(SecondarySkill::ARMORER));
	ASSERT_FALSE(alias.bonuses.empty());
	for(const auto & bonus : alias.bonuses)
	{
		ASSERT_NE(bonus, nullptr);
		EXPECT_TRUE(vstd::contains(hero.specialty, bonus));
	}
	const JsonNode development(JsonPath::builtin("config/newHorizonsHeroes"));
	const JsonNode magic(JsonPath::builtin("config/newHorizonsMagic"));
	const auto before = hero.specialty.toJsonNode();
	const auto metadata = newHorizonsHeroes::resolveSpecialtyPresentation(
		hero, development, magic, std::nullopt);
	EXPECT_FALSE(metadata.artwork);
	EXPECT_EQ(metadata.skill, alias.skill);
	EXPECT_FALSE(metadata.spell);
	EXPECT_FALSE(metadata.creature);
	const auto view = heroSpecialtyPresentation(hero, metadata);
	EXPECT_EQ(view.animation().getOriginalName(), "SECSKILL");
	EXPECT_EQ(view.animation(true).getOriginalName(), "SECSK32");
	EXPECT_EQ(view.frame(), alias.skill.toEntity(LIBRARY)->getIconIndex());
	EXPECT_EQ(view.name, metadata.name);
	EXPECT_EQ(view.description, metadata.summary.empty() ? metadata.description : metadata.summary);
	EXPECT_EQ(view.details, metadata.summary.empty() ? "" : metadata.description);
	EXPECT_EQ(hero.specialty.toJsonNode(), before);
}


TEST_F(NewHorizonsSpecialtyArtBindingTest, RetainedStrongholdPresentationUsesItsCapturedOrdinaryArtwork)
{
	const JsonNode current(JsonPath::builtin("config/newHorizonsHeroes"));
	const JsonNode magic(JsonPath::builtin("config/newHorizonsMagic"));
	struct RetainedCase
	{
		const char * hero;
		const char * coefficient;
		const char * artwork;
		const char * currentName;
	};
	for(const auto & row : {
		RetainedCase{"core:krellion", "ogreBloodlustPolicyVersion", "KrellionOgreBulwark", "Prizefighter's Roar"},
		RetainedCase{"core:jabarkas", "furyOfTheHordeAttack", "JabarkasCruelVolley", "Fury of the Horde"},
		RetainedCase{"core:vey", "archshamanSpellMastery", "VeyOgreWarcaller", "Archshaman"}})
	{
		SCOPED_TRACE(row.hero);
		const auto & hero = prototype(row.hero);
		const auto expectPair = [&](const JsonNode & captured)
		{
			const auto before = captured;
			const auto metadata = newHorizonsHeroes::resolveSpecialtyPresentation(hero, captured, magic, std::nullopt);
			const std::string artwork = "newHorizons/heroSpecialties/" + std::string(row.artwork);
			EXPECT_EQ(metadata.artwork, artwork);
			EXPECT_EQ(metadata.name, row.currentName);
			const auto view = heroSpecialtyPresentation(hero, metadata);
			EXPECT_EQ(view.animation().getOriginalName(), artwork + "/44");
			EXPECT_EQ(view.animation(true).getOriginalName(), artwork + "/32");
			EXPECT_EQ(view.frame(), 0u);
			EXPECT_EQ(captured, before);
		};
		expectPair(current);
		JsonNode zero = current;
		zero["additionalSpecialties"]["ordinaryCreatureSpecialties"][row.coefficient].Integer() = 0;
		// These three native recipes have fixed, nonzero scalars. A malformed
		// zero capture must retain the shared validator's rejection.
		EXPECT_THROW(newHorizonsHeroes::resolveSpecialtyPresentation(
			hero, zero, magic, std::nullopt), std::runtime_error);

		const auto expectLegacy = [&](const JsonNode & captured)
		{
			newHorizonsHeroes::SpecialtyPresentation expected;
			ASSERT_TRUE(newHorizonsHeroes::resolveOrdinaryCreatureSpecialtyPresentation(hero, captured, expected));
			const auto historical = newHorizonsHeroes::resolveSpecialtyPresentation(hero, captured, magic, std::nullopt);
			EXPECT_EQ(historical.name, expected.name);
			EXPECT_EQ(historical.description, expected.description);
			EXPECT_EQ(historical.summary, expected.summary);
			EXPECT_EQ(historical.creature, expected.creature);
			EXPECT_EQ(historical.artwork, expected.artwork);
		};

		// B8's ordinary recipes and generic scaling remain authoritative.
		// Neither those fields nor unrelated B9 rows opt this hero into growth.
		JsonNode beforeStronghold = current;
		for(const char * key : {"staffbreaker", "battleHungry", "vendetta", "strongman",
			"spiritTeacher", "victorsMomentum", "spoilsOfRage", "fireballPower"})
			beforeStronghold["revisedSpecialties"].Struct().erase(key);
		beforeStronghold["startingSkills"]["startingBookReplacements"].Struct().erase("core:terek");
		beforeStronghold["revisedSpecialties"].Struct().erase("strongholdLevelScaling");
		expectLegacy(beforeStronghold);

		JsonNode mixed = current;
		mixed["revisedSpecialties"]["strongholdLevelScaling"].Struct().erase(row.hero);
		expectLegacy(mixed);
		JsonNode onlyOwn = current;
		onlyOwn["revisedSpecialties"]["strongholdLevelScaling"].Struct().clear();
		onlyOwn["revisedSpecialties"]["strongholdLevelScaling"][row.hero].Bool() = true;
		expectPair(onlyOwn);

		// Earlier, unscaled captures retain the exact ordinary identity and text.
		JsonNode unscaled = beforeStronghold;
		unscaled["revisedSpecialties"].Struct().erase("levelScaling");
		expectLegacy(unscaled);

		// Removing the own coefficient cannot keep the revised description or art
		// solely because unrelated level-scaling or other ordinary rows remain.
		JsonNode omitted = current;
		omitted["additionalSpecialties"]["ordinaryCreatureSpecialties"].Struct().erase(row.coefficient);
		if(std::string_view(row.hero) == "core:jabarkas")
		{
			EXPECT_THROW(newHorizonsHeroes::resolveSpecialtyPresentation(
				hero, omitted, magic, std::nullopt), std::runtime_error);
			for(const char * companion : {"furyOfTheHordeDefense", "furyOfTheHordeDamage", "orcRageMaximumDamagePercent"})
				omitted["additionalSpecialties"]["ordinaryCreatureSpecialties"].Struct().erase(companion);
		}
		const auto missing = newHorizonsHeroes::resolveSpecialtyPresentation(hero, omitted, magic, std::nullopt);
		omitted["additionalSpecialties"].Struct().erase("ordinaryCreatureSpecialties");
		const auto absent = newHorizonsHeroes::resolveSpecialtyPresentation(hero, omitted, magic, std::nullopt);
		EXPECT_EQ(missing.name, absent.name);
		EXPECT_EQ(missing.description, absent.description);
		EXPECT_EQ(missing.artwork, absent.artwork);
		EXPECT_NE(missing.artwork, "newHorizons/heroSpecialties/" + std::string(row.artwork));
	}
}


TEST_F(NewHorizonsSpecialtyArtBindingTest, OrdinaryStrongholdGrowthTextRequiresTheMatchingCapturedOptIn)
{
	const JsonNode current(JsonPath::builtin("config/newHorizonsHeroes"));
	const JsonNode magic(JsonPath::builtin("config/newHorizonsMagic"));
	for(const char * key : {"core:gurnisson", "core:gretchin", "core:shiva", "core:tyraxor"})
	{
		SCOPED_TRACE(key);
		const auto & hero = prototype(key);
		const auto optedIn = newHorizonsHeroes::resolveSpecialtyPresentation(hero, current, magic, std::nullopt);
		ASSERT_TRUE(optedIn.artwork);
		EXPECT_NE(optedIn.description.find("per further level"), std::string::npos);
		JsonNode historical = current;
		historical["revisedSpecialties"].Struct().erase("strongholdLevelScaling");
		const auto before = newHorizonsHeroes::resolveSpecialtyPresentation(hero, historical, magic, std::nullopt);
		EXPECT_EQ(before.artwork, optedIn.artwork);
		EXPECT_EQ(before.name, optedIn.name);
		EXPECT_EQ(before.description.find("per further level"), std::string::npos);
		JsonNode mixed = current;
		mixed["revisedSpecialties"]["strongholdLevelScaling"].Struct().erase(key);
		const auto partial = newHorizonsHeroes::resolveSpecialtyPresentation(hero, mixed, magic, std::nullopt);
		EXPECT_EQ(partial.artwork, before.artwork);
		EXPECT_EQ(partial.name, before.name);
		EXPECT_EQ(partial.description, before.description);
		EXPECT_EQ(partial.summary, before.summary);
	}
}

TEST_F(NewHorizonsSpecialtyArtBindingTest, CapturedConcussiveShotKeepsItsHistoricalChanceAndSelectedArtwork)
{
	JsonNode historical(JsonPath::builtin("config/newHorizonsHeroes"));
	historical["revisedSpecialties"].Struct().erase("staffbreaker");
	const JsonNode magic(JsonPath::builtin("config/newHorizonsMagic"));
	const auto & hero = prototype("core:yog");
	const auto metadata = newHorizonsHeroes::resolveSpecialtyPresentation(hero, historical, magic, std::nullopt);
	EXPECT_EQ(metadata.name, "Concussive Shot");
	EXPECT_EQ(metadata.artwork, "newHorizons/heroSpecialties/YogCyclopeanBreach");
	EXPECT_NE(metadata.description.find("25% chance"), std::string::npos);
	EXPECT_EQ(metadata.description.find("per further level"), std::string::npos);
	EXPECT_EQ(metadata.summary.find("per further level"), std::string::npos);
	historical["revisedSpecialties"].Struct().erase("strongholdLevelScaling");
	const auto before = newHorizonsHeroes::resolveSpecialtyPresentation(hero, historical, magic, std::nullopt);
	EXPECT_EQ(metadata.name, before.name);
	EXPECT_EQ(metadata.description, before.description);
	EXPECT_EQ(metadata.summary, before.summary);
	EXPECT_EQ(metadata.artwork, before.artwork);
}
