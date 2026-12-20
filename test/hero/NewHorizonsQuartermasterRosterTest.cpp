/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
// Quartermaster roster, Supply and migration (claude-docs proposals/quartermaster-skill-20261130.md).
#include "StdInc.h"
#include "../OriginalDataRequirement.h"
#include "../../lib/battle/CartEffectState.h"
#include "../../lib/battle/NewHorizonsCartEffects.h"
#include "../../lib/entities/hero/NewHorizonsPerkRules.h"
#include "../../lib/entities/hero/NewHorizonsQuartermaster.h"
#include "../../lib/entities/hero/NewHorizonsQuartermasterMigration.h"
#include "../../lib/json/JsonNode.h"
#include "../../lib/GameLibrary.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/modding/CModHandler.h"
#include "../../lib/constants/StringConstants.h"

namespace
{
using newHorizonsHeroes::PerkSelection;
constexpr auto QM_ROSTER_WAR_MACHINES = "new-horizons:warMachines";
constexpr auto QM_ROSTER_QUARTERMASTER = "new-horizons:quartermaster";

std::vector<std::string> quartermasterRosterPerkIds(const JsonNode & rules, const char * skill)
{
	std::vector<std::string> result;
	for(const auto & perk : rules["skills"][skill]["perks"].Vector())
		result.push_back(perk["id"].String());
	return result;
}

/// A Beta 12 equipment-era registry: the shipped one without the Quartermaster
/// marker and Skill, with the old War Machines pool (Surgeon ... Triage).
JsonNode beta12Registry(const JsonNode & shipped)
{
	JsonNode result = shipped;
	result.Struct().erase("quartermasterPolicy");
	result.Struct().erase("supportMachinePolicy");
	result["skills"].Struct().erase(QM_ROSTER_QUARTERMASTER);
	auto & perks = result["skills"][QM_ROSTER_WAR_MACHINES]["perks"].Vector();
	perks.clear();
	for(const auto * id : {"masterGunner", "precisionBombardment", "surgeon", "quartermaster", "piercingBolts",
		"breachmaker", "battlefieldMedic", "fieldWorkshop", "triage", "counterBattery"})
	{
		JsonNode perk;
		perk["id"].String() = std::string(QM_ROSTER_WAR_MACHINES) + "." + id;
		perks.push_back(perk);
	}
	return result;
}
}

// Section 1: Basic +20, Advanced +40 total, Expert +60 total.
TEST(NewHorizonsQuartermasterRoster, SupplyFollowsRank)
{
	EXPECT_EQ(newHorizonsQuartermaster::supplyForRank(0), 0);
	EXPECT_EQ(newHorizonsQuartermaster::supplyForRank(1), 20);
	EXPECT_EQ(newHorizonsQuartermaster::supplyForRank(2), 40);
	EXPECT_EQ(newHorizonsQuartermaster::supplyForRank(3), 60);
	EXPECT_EQ(newHorizonsQuartermaster::supplyForRank(7), 60);
}

TEST(NewHorizonsQuartermasterRoster, StockPrototypesNeedNoOptionalSkillAndOlderRostersStillMerge)
{
	VCMI_TEST_REQUIRE_ORIGINAL_DATA();
	const CGHeroInstance hero(nullptr);
	using Skills = std::vector<std::pair<SecondarySkill, ui8>>;
	const Skills stock{{SecondarySkill(SecondarySkill::PATHFINDING), 1}, {SecondarySkill(SecondarySkill::ARCHERY), 2}};
	EXPECT_EQ(newHorizonsQuartermaster::prototypeSkillsForRoster(hero, stock), stock);

	if(vstd::contains(LIBRARY->modh->getActiveMods(), GameConstants::NEW_HORIZONS_MOD_SCOPE))
	{
		const SecondarySkill quartermaster(SecondarySkill::decode(QM_ROSTER_QUARTERMASTER));
		const SecondarySkill machines(SecondarySkill::decode(QM_ROSTER_WAR_MACHINES));
		ASSERT_NE(quartermaster, machines);
		const Skills both{{machines, 1}, {quartermaster, 2}};
		const Skills expected{{machines, 2}};
		EXPECT_EQ(newHorizonsQuartermaster::prototypeSkillsForRoster(hero, both), expected);
	}
}

TEST(NewHorizonsQuartermasterRoster, MachineDurabilityIsAnExplicitCapturedRule)
{
	VCMI_TEST_REQUIRE_ORIGINAL_DATA();
	JsonNode rules(JsonPath::builtin("config/newHorizonsPerks"));
	ASSERT_EQ(rules["supportMachinePolicy"].Integer(), 2);
	EXPECT_NO_THROW(newHorizonsHeroes::validatePerkRules(rules));
	rules.Struct().erase("supportMachinePolicy");
	EXPECT_NO_THROW(newHorizonsHeroes::validatePerkRules(rules));
	for(const auto & invalid : {JsonNode(0), JsonNode(3), JsonNode(2.0), JsonNode(true), JsonNode()})
	{
		rules["supportMachinePolicy"] = invalid;
		EXPECT_THROW(newHorizonsHeroes::validatePerkRules(rules), std::runtime_error);
	}
}

// Sections 2 and 3: the exact pools; the revised table (2026-12-08) keeps every identifier at its tier.
TEST(NewHorizonsQuartermasterRoster, ShippedPoolsMatchTheAcceptedTables)
{
	VCMI_TEST_REQUIRE_ORIGINAL_DATA();
	const JsonNode rules(JsonPath::builtin("config/newHorizonsPerks"));
	ASSERT_TRUE(newHorizonsHeroes::usesQuartermasterPolicy(rules));
	EXPECT_EQ(newHorizonsHeroes::canonicalSkillCount(rules), newHorizonsHeroes::PERK_QUARTERMASTER_SKILL_COUNT);
	const std::vector<std::string> quartermaster{
		"new-horizons:quartermaster.surgeon", "new-horizons:quartermaster.swiftOrderlies",
		"new-horizons:quartermaster.reinforcedPavilion", "new-horizons:quartermaster.wellStocked",
		"new-horizons:quartermaster.battlefieldMedic", "new-horizons:quartermaster.fieldWorkshop",
		"new-horizons:quartermaster.readyReserves", "new-horizons:quartermaster.forager",
		"new-horizons:quartermaster.triage", "new-horizons:quartermaster.supplyLine"};
	EXPECT_EQ(quartermasterRosterPerkIds(rules, QM_ROSTER_QUARTERMASTER), quartermaster);
	const std::vector<std::string> warMachines{
		"new-horizons:warMachines.masterGunner", "new-horizons:warMachines.precisionBombardment",
		"new-horizons:warMachines.spellMarkedQuarry", "new-horizons:warMachines.spellConduit",
		"new-horizons:warMachines.piercingBolts", "new-horizons:warMachines.breachmaker",
		"new-horizons:warMachines.manaBolts", "new-horizons:warMachines.runicBolts",
		"new-horizons:warMachines.counterBattery", "new-horizons:warMachines.arcaneVolley"};
	EXPECT_EQ(quartermasterRosterPerkIds(rules, QM_ROSTER_WAR_MACHINES), warMachines);
	for(const auto & perk : rules["skills"][QM_ROSTER_QUARTERMASTER]["perks"].Vector())
		if(perk["id"].String() == "new-horizons:quartermaster.readyReserves")
			EXPECT_EQ(perk["requires"].String(), "advanced");
}

// Final offer-weight table (derived from Heroes III).
TEST(NewHorizonsQuartermasterRoster, ClassWeightsMatchTheFinalTable)
{
	VCMI_TEST_REQUIRE_ORIGINAL_DATA();
	const JsonNode heroes(JsonPath::builtin("config/newHorizonsHeroes"));
	const std::map<std::string, std::pair<int, int>> expected{
		{"core:knight", {5, 3}}, {"core:cleric", {3, 7}}, {"core:ranger", {3, 5}}, {"core:druid", {2, 7}},
		{"core:alchemist", {3, 4}}, {"core:wizard", {2, 7}}, {"core:demoniac", {4, 4}}, {"core:heretic", {3, 6}},
		{"core:deathknight", {4, 3}}, {"core:necromancer", {3, 3}}, {"core:overlord", {6, 3}},
		{"core:warlock", {3, 5}}, {"core:barbarian", {5, 4}}, {"core:battlemage", {3, 5}},
		{"core:beastmaster", {5, 6}}, {"core:witch", {3, 7}}, {"core:planeswalker", {6, 3}},
		{"core:elementalist", {3, 4}}};
	ASSERT_EQ(heroes["skillOfferWeights"].Struct().size(), expected.size());
	for(const auto & [heroClass, weights] : expected)
	{
		EXPECT_EQ(heroes["skillOfferWeights"][heroClass][QM_ROSTER_WAR_MACHINES].Integer(), weights.first) << heroClass;
		EXPECT_EQ(heroes["skillOfferWeights"][heroClass][QM_ROSTER_QUARTERMASTER].Integer(), weights.second) << heroClass;
	}
}

// Section 4: migrated perks move at the tier each needs; the earliest of a tier stays.
TEST(NewHorizonsQuartermasterRoster, SelectionMigrationKeepsEarliestPerTier)
{
	const std::vector<PerkSelection> selected{
		{QM_ROSTER_WAR_MACHINES, "new-horizons:warMachines.quartermaster"},
		{"new-horizons:luck", "new-horizons:luck.gambler"},
		{QM_ROSTER_WAR_MACHINES, "new-horizons:warMachines.battlefieldMedic"},
		{QM_ROSTER_WAR_MACHINES, "new-horizons:warMachines.triage"}};
	const auto moved = newHorizonsQuartermaster::migratedSelections(selected, true);
	EXPECT_EQ(moved.quartermasterRank, 3);
	EXPECT_EQ(moved.refunded, 1);
	const std::vector<PerkSelection> expected{
		{"new-horizons:luck", "new-horizons:luck.gambler"},
		{QM_ROSTER_QUARTERMASTER, "new-horizons:quartermaster.readyReserves"},
		{QM_ROSTER_QUARTERMASTER, "new-horizons:quartermaster.triage"}};
	EXPECT_EQ(moved.selections, expected);
}

// Provisional: with every Skill slot taken, the moved perks are refunded as War Machines slots.
TEST(NewHorizonsQuartermasterRoster, SelectionMigrationWithoutFreeSlotRefundsEveryMovedPerk)
{
	const std::vector<PerkSelection> selected{
		{QM_ROSTER_WAR_MACHINES, "new-horizons:warMachines.masterGunner"}, {QM_ROSTER_WAR_MACHINES, "new-horizons:warMachines.surgeon"}};
	const auto moved = newHorizonsQuartermaster::migratedSelections(selected, false);
	EXPECT_EQ(moved.quartermasterRank, 0);
	EXPECT_EQ(moved.refunded, 1);
	ASSERT_EQ(moved.selections.size(), 1u);
	EXPECT_EQ(moved.selections.front().perkId, "new-horizons:warMachines.masterGunner");
}

TEST(NewHorizonsQuartermasterRoster, OnlyBeta12RegistriesMigrate)
{
	VCMI_TEST_REQUIRE_ORIGINAL_DATA();
	const JsonNode shipped(JsonPath::builtin("config/newHorizonsPerks"));
	EXPECT_FALSE(newHorizonsQuartermaster::needsRosterMigration(shipped));
	const auto beta12 = beta12Registry(shipped);
	ASSERT_TRUE(newHorizonsQuartermaster::needsRosterMigration(beta12));
	auto older = beta12;
	older["skills"][QM_ROSTER_WAR_MACHINES]["perks"].Vector().pop_back();
	older["skills"][QM_ROSTER_WAR_MACHINES]["perks"].Vector().pop_back(); // without Triage: a historical epoch
	EXPECT_FALSE(newHorizonsQuartermaster::needsRosterMigration(older));
	const auto migrated = newHorizonsQuartermaster::migratedPerkRules(beta12, shipped);
	EXPECT_TRUE(newHorizonsHeroes::usesQuartermasterPolicy(migrated));
	EXPECT_EQ(quartermasterRosterPerkIds(migrated, QM_ROSTER_WAR_MACHINES), quartermasterRosterPerkIds(shipped, QM_ROSTER_WAR_MACHINES));
	EXPECT_EQ(quartermasterRosterPerkIds(migrated, QM_ROSTER_QUARTERMASTER), quartermasterRosterPerkIds(shipped, QM_ROSTER_QUARTERMASTER));
	EXPECT_FALSE(newHorizonsQuartermaster::needsRosterMigration(migrated));
}

// The revised table (2026-12-08) keeps each identifier at its tier, so a capture of the
// original table (Surgeon first) takes the shipped names and texts and nothing else.
TEST(NewHorizonsQuartermasterRoster, OriginalTableCaptureTakesTheRevisedTexts)
{
	VCMI_TEST_REQUIRE_ORIGINAL_DATA();
	const JsonNode shipped(JsonPath::builtin("config/newHorizonsPerks"));
	auto original = shipped;
	auto & perks = original["skills"][QM_ROSTER_QUARTERMASTER]["perks"].Vector();
	EXPECT_EQ(perks.front()["name"].String(), "Quartermaster's Contacts");
	perks.front()["name"].String() = "Surgeon";
	perks.back()["description"].String() = "Supply Line";
	EXPECT_FALSE(newHorizonsQuartermaster::needsPerkTableRefresh(shipped, shipped));
	ASSERT_TRUE(newHorizonsQuartermaster::needsPerkTableRefresh(original, shipped));
	EXPECT_EQ(newHorizonsQuartermaster::refreshedPerkTable(original, shipped), shipped);
	auto moved = original;
	auto & list = moved["skills"][QM_ROSTER_QUARTERMASTER]["perks"].Vector();
	const JsonNode advanced = list[4]["requires"];
	list[4]["requires"] = list[8]["requires"];
	list[8]["requires"] = advanced;
	EXPECT_FALSE(newHorizonsQuartermaster::needsPerkTableRefresh(moved, shipped));
	EXPECT_THROW(newHorizonsQuartermaster::refreshedPerkTable(moved, shipped), std::runtime_error);
}
