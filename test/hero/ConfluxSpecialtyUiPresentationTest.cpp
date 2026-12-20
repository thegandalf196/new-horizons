/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "../OriginalDataRequirement.h"
#include "../../client/windows/HeroSpecialtyPresentation.h"
#include "../../lib/entities/hero/NewHorizonsConfluxSpecialtyPresentation.h"
#include <tuple>

TEST(ConfluxSpecialtyUiPresentation, FormerSpellHeroesUseTheirResolvedCreaturePortraits)
{
	VCMI_TEST_REQUIRE_ORIGINAL_DATA();
	const JsonNode rules(JsonPath::builtin("config/newHorizonsHeroes"));
	for(const auto & [heroKey, creatureKey] : {
		std::pair{"core:ciele", "core:pixie"},
		std::pair{"core:inteus", "core:firebird"},
		std::pair{"core:aenain", "core:airElemental"}})
	{
		SCOPED_TRACE(heroKey);
		const auto * hero = HeroTypeID(HeroTypeID::decode(heroKey)).toHeroType();
		ASSERT_TRUE(hero);
		ASSERT_FALSE(hero->creatureLineSpecialtyAlias);
		newHorizonsHeroes::SpecialtyPresentation metadata;
		ASSERT_TRUE(newHorizonsHeroes::resolveConfluxSpecialtyPresentation(*hero, rules, nullptr, metadata));
		const CreatureID target(CreatureID::decode(creatureKey));
		ASSERT_EQ(metadata.creature, target);
		const auto ui = heroSpecialtyPresentation(*hero, metadata);
		EXPECT_EQ(ui.creature, target);
		EXPECT_EQ(ui.animation().getOriginalName(), "CPRSMALL");
		EXPECT_EQ(ui.animation(true).getOriginalName(), "CPRSMALL");
		EXPECT_EQ(ui.frame(), target.toCreature()->getIconIndex());
	}
}

TEST(ConfluxSpecialtyUiPresentation, UnchangedNativeAliasKeepsItsOriginalSpecialtyArt)
{
	VCMI_TEST_REQUIRE_ORIGINAL_DATA();
	const auto * hero = HeroTypeID(HeroTypeID::decode("core:galthran")).toHeroType();
	ASSERT_TRUE(hero);
	ASSERT_TRUE(hero->creatureLineSpecialtyAlias);
	newHorizonsHeroes::SpecialtyPresentation metadata;
	metadata.creature = hero->creatureLineSpecialtyAlias->creature;
	const auto unchanged = heroSpecialtyPresentation(*hero, metadata);
	EXPECT_FALSE(unchanged.creature);
	EXPECT_EQ(unchanged.animation().getOriginalName(), "UN44");
	EXPECT_EQ(unchanged.animation(true).getOriginalName(), "UN32");
	EXPECT_EQ(unchanged.frame(), static_cast<size_t>(hero->imageIndex));
	metadata.creature = CreatureID(CreatureID::decode("core:pixie"));
	const auto changed = heroSpecialtyPresentation(*hero, metadata);
	EXPECT_EQ(changed.creature, metadata.creature);
	EXPECT_EQ(changed.animation().getOriginalName(), "CPRSMALL");
	EXPECT_EQ(changed.frame(), metadata.creature->toCreature()->getIconIndex());
}

TEST(ConfluxSpecialtyUiPresentation, ArtworkCreaturePrimarySpellSkillAndPrototypeKeepResourceFramePrecedence)
{
	VCMI_TEST_REQUIRE_ORIGINAL_DATA();
	CHero hero;
	hero.imageIndex = 41;
	newHorizonsHeroes::SpecialtyPresentation metadata;
	metadata.creature = CreatureID(CreatureID::decode("core:pixie"));
	metadata.spell = SpellID(SpellID::HASTE);
	metadata.skill = SecondarySkill(SecondarySkill::SORCERY);
	metadata.primarySkill = PrimarySkill::SPELL_POWER;
	metadata.artwork = "newHorizons/heroSpecialties/CieleMagicArrow";
	auto ui = heroSpecialtyPresentation(hero, metadata);
	EXPECT_EQ(ui.animation().getOriginalName(), *metadata.artwork + "/44");
	EXPECT_EQ(ui.animation(true).getOriginalName(), *metadata.artwork + "/32");
	EXPECT_EQ(ui.frame(), 0u);
	metadata.artwork.reset();
	ui = heroSpecialtyPresentation(hero, metadata);
	EXPECT_EQ(ui.animation().getOriginalName(), "CPRSMALL");
	EXPECT_EQ(ui.frame(), metadata.creature->toCreature()->getIconIndex());
	metadata.creature.reset();
	ui = heroSpecialtyPresentation(hero, metadata);
	EXPECT_EQ(ui.animation().getOriginalName(), "PSKIL42");
	EXPECT_EQ(ui.animation(true).getOriginalName(), "PSKIL32");
	EXPECT_EQ(ui.frame(), 2u);
	metadata.primarySkill.reset();
	ui = heroSpecialtyPresentation(hero, metadata);
	EXPECT_EQ(ui.animation().getOriginalName(), "SPELLSCR");
	EXPECT_EQ(ui.animation(true).getOriginalName(), "SPELLSCR");
	EXPECT_EQ(ui.frame(), metadata.spell->toSpell()->getIconIndex());
	metadata.spell.reset();
	ui = heroSpecialtyPresentation(hero, metadata);
	EXPECT_EQ(ui.animation().getOriginalName(), "SECSKILL");
	EXPECT_EQ(ui.animation(true).getOriginalName(), "SECSK32");
	EXPECT_EQ(ui.frame(), metadata.skill->toEntity(LIBRARY)->getIconIndex());
	metadata.skill.reset();
	ui = heroSpecialtyPresentation(hero, metadata);
	EXPECT_EQ(ui.animation().getOriginalName(), "UN44");
	EXPECT_EQ(ui.animation(true).getOriginalName(), "UN32");
	EXPECT_EQ(ui.frame(), 41u);
}

TEST(ConfluxSpecialtyUiPresentation, BattleTestedUsesSpellPowerAndHistoricalFocusUsesTheSpellIcon)
{
	VCMI_TEST_REQUIRE_ORIGINAL_DATA();
	JsonNode rules(JsonPath::builtin("config/newHorizonsHeroes"));
	const JsonNode magic(JsonPath::builtin("config/newHorizonsMagic"));
	const auto * hero = HeroTypeID(HeroTypeID::decode("core:brissa")).toHeroType();
	ASSERT_TRUE(hero);
	const auto current = newHorizonsHeroes::resolveSpecialtyPresentation(*hero, rules, magic, std::nullopt);
	EXPECT_EQ(current.name, "Battle-Tested");
	EXPECT_EQ(current.primarySkill, PrimarySkill::SPELL_POWER);
	const auto currentUi = heroSpecialtyPresentation(*hero, current);
	EXPECT_EQ(currentUi.animation().getOriginalName(), "PSKIL42");
	EXPECT_EQ(currentUi.animation(true).getOriginalName(), "PSKIL32");
	EXPECT_EQ(currentUi.frame(), 2u);
	rules["revisedSpecialties"].Struct().erase("battleTested");
	const auto historical = newHorizonsHeroes::resolveSpecialtyPresentation(*hero, rules, magic, std::nullopt);
	EXPECT_EQ(historical.name, "Focus Magic");
	EXPECT_FALSE(historical.primarySkill);
	// Brissa's selected artwork belongs to Haste, not its Focus Magic successor.
	const SpellID focus(SpellID::decode("new-horizons:focusMagic"));
	ASSERT_TRUE(focus.hasValue());
	ASSERT_EQ(historical.spell, focus);
	EXPECT_FALSE(historical.artwork);
	const auto historicalUi = heroSpecialtyPresentation(*hero, historical);
	EXPECT_EQ(historicalUi.animation().getOriginalName(), "SPELLSCR");
	EXPECT_EQ(historicalUi.animation(true).getOriginalName(), "SPELLSCR");
	EXPECT_EQ(historicalUi.frame(), focus.toSpell()->getIconIndex());
}

TEST(ConfluxSpecialtyUiPresentation, AllRetainedConfluxEffectsKeepTheirSelectedNativePairs)
{
	VCMI_TEST_REQUIRE_ORIGINAL_DATA();
	const JsonNode rules(JsonPath::builtin("config/newHorizonsHeroes"));
	const JsonNode magic(JsonPath::builtin("config/newHorizonsMagic"));
	struct Row { const char * hero; const char * name; const char * artwork; };
	for(const auto & row : {
		Row{"core:pasis", "Prismatic Screen", "PasisPrismaticScreen"},
		Row{"core:monere", "Prismatic Vanguard", "MonerePrismaticVanguard"},
		Row{"core:ignissa", "Emberbrand", "IgnissaEmberbrand"},
		Row{"core:thunar", "Stonecaller", "ThunarEarthshaper"},
		Row{"core:erdamon", "Earthshaper", "ErdamonStonecaller"},
		Row{"core:lacus", "Undertow", "LacusUndertow"},
		Row{"core:kalt", "Rising Tide", "KaltTidalRenewal"},
		Row{"core:fiur", "Living Inferno", "FiurLivingInferno"},
		Row{"core:luna", "Wall of Flame", "LunaFireWall"}})
	{
		SCOPED_TRACE(row.hero);
		const auto * hero = HeroTypeID(HeroTypeID::decode(row.hero)).toHeroType();
		ASSERT_TRUE(hero);
		const auto metadata = newHorizonsHeroes::resolveSpecialtyPresentation(*hero, rules, magic, std::nullopt);
		EXPECT_EQ(metadata.name, row.name);
		const std::string art = "newHorizons/heroSpecialties/" + std::string(row.artwork);
		ASSERT_EQ(metadata.artwork, art);
		const auto ui = heroSpecialtyPresentation(*hero, metadata);
		EXPECT_EQ(ui.animation().getOriginalName(), art + "/44");
		EXPECT_EQ(ui.animation(true).getOriginalName(), art + "/32");
		EXPECT_EQ(ui.frame(), 0u);
		EXPECT_EQ(ui.name, metadata.name);
		EXPECT_EQ(ui.description, metadata.description);
	}
}

TEST(ConfluxSpecialtyUiPresentation, RetainedScalingAbsenceKeepsHistoricalArtAndWholeAbsenceKeepsPrototype)
{
	VCMI_TEST_REQUIRE_ORIGINAL_DATA();
	const JsonNode installed(JsonPath::builtin("config/newHorizonsHeroes"));
	const JsonNode magic(JsonPath::builtin("config/newHorizonsMagic"));
	for(const auto & [heroKey, policy, artwork] : {
		std::tuple{"core:lacus", "undertowGrowth", "LacusUndertow"},
		std::tuple{"core:kalt", "risingTideGrowth", "KaltTidalRenewal"},
		std::tuple{"core:luna", "wallOfFlame", "LunaFireWall"}})
	{
		SCOPED_TRACE(heroKey);
		const auto * hero = HeroTypeID(HeroTypeID::decode(heroKey)).toHeroType();
		ASSERT_TRUE(hero);
		const auto current = newHorizonsHeroes::resolveSpecialtyPresentation(*hero, installed, magic, std::nullopt);
		auto historical = installed;
		historical["revisedSpecialties"].Struct().erase(policy);
		const auto captured = newHorizonsHeroes::resolveSpecialtyPresentation(*hero, historical, magic, std::nullopt);
		EXPECT_EQ(captured.artwork, "newHorizons/heroSpecialties/" + std::string(artwork));
		EXPECT_NE(current.description, captured.description);
		const auto absent = newHorizonsHeroes::resolveSpecialtyPresentation(*hero, JsonNode(), JsonNode(), std::nullopt);
		EXPECT_FALSE(absent.artwork);
		EXPECT_EQ(absent.name, hero->getSpecialtyNameTranslated());
		const auto ui = heroSpecialtyPresentation(*hero, absent);
		EXPECT_EQ(ui.animation().getOriginalName(), "UN44");
		EXPECT_EQ(ui.animation(true).getOriginalName(), "UN32");
		EXPECT_EQ(ui.frame(), static_cast<size_t>(hero->imageIndex));
	}
}

TEST(ConfluxSpecialtyUiPresentation, MissingOrdinaryCaptureCannotInventRetainedLacusOrKaltArtwork)
{
	VCMI_TEST_REQUIRE_ORIGINAL_DATA();
	const JsonNode installed(JsonPath::builtin("config/newHorizonsHeroes"));
	const JsonNode magic(JsonPath::builtin("config/newHorizonsMagic"));
	for(const auto & [heroKey, coefficient] : {
		std::pair{"core:lacus", "undertowDefensePerAttack"},
		std::pair{"core:kalt", "risingTideCreaturesPerRound"}})
	{
		SCOPED_TRACE(heroKey);
		const auto * hero = HeroTypeID(HeroTypeID::decode(heroKey)).toHeroType();
		ASSERT_TRUE(hero);
		auto missing = installed;
		missing["additionalSpecialties"]["ordinaryCreatureSpecialties"].Struct().erase(coefficient);
		const auto partial = newHorizonsHeroes::resolveSpecialtyPresentation(*hero, missing, magic, std::nullopt);
		missing["additionalSpecialties"].Struct().erase("ordinaryCreatureSpecialties");
		const auto historical = newHorizonsHeroes::resolveSpecialtyPresentation(*hero, missing, magic, std::nullopt);
		EXPECT_EQ(partial.artwork, historical.artwork);
		EXPECT_EQ(partial.name, historical.name);
		EXPECT_EQ(partial.description, historical.description);
	}
}
