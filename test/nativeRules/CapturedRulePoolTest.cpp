/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "../OriginalDataRequirement.h"
#include "../../lib/nativeRules/CapturedRuleEnvelope.h"
#include "../../lib/serializer/CMemorySerializer.h"
#include "../../lib/spells/NewHorizonsMetamagicDoubleCast.h"
#include "../../lib/entities/hero/NewHorizonsRevisedSpecialties.h"
#include "../../lib/entities/hero/NewHorizonsNecropolisCombatSpecialties.h"
#include "../../lib/entities/hero/NewHorizonsDungeonSpecialties.h"
#include "../../lib/entities/hero/NewHorizonsStrongholdSpecialties.h"
#include "../../lib/entities/hero/NewHorizonsFortressSerialization.h"
#include "../../lib/entities/hero/NewHorizonsConfluxSpecialties.h"
#include "../OverkillRandomPrayerRules.h"
#include "../../lib/entities/hero/NewHorizonsCapabilityRules.h"
#include "../../lib/CCreatureHandler.h"

namespace
{
using namespace nativeRules;
using MasteryRef = CapturedRuleRef<CapturedRuleKind::Mastery>;

CapturedRuleSet emptyComposition(CapturedRulePool & pool)
{
	CapturedRuleSet set;
	set.documents = {pool.intern(CapturedRuleKind::Mastery, JsonNode()),
		pool.intern(CapturedRuleKind::Perks, JsonNode()),
		pool.intern(CapturedRuleKind::ResolvedCapability, JsonNode()),
		pool.intern(CapturedRuleKind::ResolvedDevelopment, JsonNode())};
	return set;
}
}

TEST(CapturedRulePool, ExactIdentityIncludesNestedScopeOverrideAndNumericType)
{
	JsonNode original;
	original["child"]["number"].Integer() = 1;
	JsonNode changed = original;
	EXPECT_TRUE(equalCapturedDocuments(original, changed));
	changed["child"].setModScope("another-scope", false);
	EXPECT_EQ(original, changed); // Ordinary JSON equality omits this metadata.
	EXPECT_FALSE(equalCapturedDocuments(original, changed));
	changed = original;
	changed["child"]["number"].setOverrideFlag(true);
	EXPECT_FALSE(equalCapturedDocuments(original, changed));
	changed = original;
	changed["child"]["number"].Float() = 1.0;
	EXPECT_FALSE(equalCapturedDocuments(original, changed));
}

TEST(CapturedRulePool, ComponentsAndCompositionsShareOnlyExactCaptures)
{
	CapturedRulePool pool;
	const auto first = emptyComposition(pool);
	const auto second = emptyComposition(pool);
	EXPECT_EQ(pool.documentCount(), 4);
	EXPECT_EQ(pool.intern(first), pool.intern(second));
	EXPECT_EQ(pool.ruleSetCount(), 1);
	JsonNode scopedNull;
	scopedNull.setModScope("captured-origin", false);
	auto distinct = first;
	distinct.documents[0] = pool.intern(CapturedRuleKind::Mastery, scopedNull);
	EXPECT_NE(pool.intern(first), pool.intern(distinct));
	EXPECT_EQ(pool.documentCount(), 5);
	EXPECT_EQ(pool.ruleSetCount(), 2);
	EXPECT_THROW(pool.document(first.documents[0], CapturedRuleKind::Perks), std::runtime_error);
	EXPECT_THROW(pool.ruleSet(0), std::runtime_error);
}

TEST(CapturedRulePool, PooledReferencesRoundtripAndRestoreHandlerScope)
{
	CapturedRulePool pool;
	const auto id = pool.intern(CapturedRuleKind::Mastery, JsonNode());
	MasteryRef source;
	source.bind(pool.document(id, CapturedRuleKind::Mastery));
	CMemorySerializer memory;
	memory.oser & pool;
	{
		CapturedRuleWireScope scope(memory.oser, pool);
		memory.oser & source;
		memory.oser & source;
	}
	EXPECT_EQ(wireRulePool(memory.oser), nullptr);
	CapturedRulePool decoded;
	memory.iser & decoded;
	MasteryRef first, second;
	{
		CapturedRuleWireScope scope(memory.iser, decoded);
		memory.iser & first;
		memory.iser & second;
	}
	EXPECT_EQ(wireRulePool(memory.iser), nullptr);
	EXPECT_EQ(first.owner(), second.owner());
	EXPECT_EQ(first.owner(), decoded.document(id, CapturedRuleKind::Mastery));
}

TEST(CapturedRulePool, StandaloneReferencesOwnTheirCaptureAfterSourceDestruction)
{
	std::vector<std::byte> bytes;
	{
		MasteryRef source(JsonNode{});
		CMemorySerializer memory;
		memory.oser & source;
		bytes = memory.extractBuffer();
	}
	MasteryRef decoded;
	CMemorySerializer reader(std::move(bytes));
	reader.iser & decoded;
	ASSERT_TRUE(decoded.owner());
	EXPECT_TRUE(decoded.document().isNull());
	EXPECT_EQ(wireRulePool(reader.iser), nullptr);
}

TEST(CapturedRulePool, MissingTableAndWrongKindRejectWithoutReplacingReference)
{
	MasteryRef original(JsonNode{});
	const auto owner = original.owner();
	CMemorySerializer missing;
	missing.oser & true;
	missing.oser & uint32_t{1};
	EXPECT_THROW(missing.iser & original, std::runtime_error);
	EXPECT_EQ(original.owner(), owner);
	CapturedRulePool pool;
	const auto wrong = pool.intern(CapturedRuleKind::ResolvedCapability, JsonNode());
	CMemorySerializer wrongKind;
	wrongKind.oser & true;
	wrongKind.oser & wrong;
	{
		CapturedRuleWireScope scope(wrongKind.iser, pool);
		EXPECT_THROW(wrongKind.iser & original, std::runtime_error);
	}
	EXPECT_EQ(original.owner(), owner);
	EXPECT_EQ(wireRulePool(wrongKind.iser), nullptr);
}

TEST(CapturedRulePool, InvalidTableAdmissionPreservesExistingPool)
{
	CapturedRulePool pool;
	const auto id = pool.intern(CapturedRuleKind::Mastery, JsonNode());
	const auto before = pool.document(id, CapturedRuleKind::Mastery);
	CMemorySerializer invalid;
	invalid.oser & uint32_t{1};
	invalid.oser & static_cast<CapturedRuleKind>(999);
	invalid.oser & JsonNode{};
	invalid.oser & uint32_t{0};
	EXPECT_THROW(invalid.iser & pool, std::runtime_error);
	EXPECT_EQ(pool.documentCount(), 1);
	EXPECT_EQ(pool.document(id, CapturedRuleKind::Mastery), before);
}

TEST(CapturedRulePool, ResistanceRulesMinimumAndWriterRejectEarlierFormats)
{
	EXPECT_EQ(ESerializationVersion::CURRENT, ESerializationVersion::NEW_HORIZONS_MAP_RICHNESS);
	EXPECT_EQ(static_cast<int>(ESerializationVersion::CURRENT), 1229);
	EXPECT_EQ(static_cast<int>(ESerializationVersion::NEW_HORIZONS_CHAMPION_CLASSES), 1228);
	EXPECT_EQ(static_cast<int>(ESerializationVersion::NEW_HORIZONS_STANCES), 1227);
	EXPECT_EQ(static_cast<int>(ESerializationVersion::NEW_HORIZONS_SMALL_ATTRIBUTES), 1226);
	EXPECT_EQ(static_cast<int>(ESerializationVersion::NEW_HORIZONS_TOURNAMENT_RETURN), 1225);
	EXPECT_EQ(static_cast<int>(ESerializationVersion::NEW_HORIZONS_SEALED_LANDS), 1224);
	EXPECT_EQ(static_cast<int>(ESerializationVersion::NEW_HORIZONS_DIFFICULTY_CHOICES), 1223);
	EXPECT_EQ(static_cast<int>(ESerializationVersion::NEW_HORIZONS_MERCHANT_RESERVATIONS), 1222);
	EXPECT_EQ(static_cast<int>(ESerializationVersion::NEW_HORIZONS_TOURNAMENT), 1221);
	EXPECT_EQ(static_cast<int>(ESerializationVersion::NEW_HORIZONS_HERO_SIGHTINGS), 1220);
	EXPECT_EQ(static_cast<int>(ESerializationVersion::NEW_HORIZONS_WEEKLY_STRUCTURES), 1219);
	EXPECT_EQ(static_cast<int>(ESerializationVersion::NEW_HORIZONS_REMEMBERED_OBJECTS), 1218);
	EXPECT_EQ(static_cast<int>(ESerializationVersion::NEW_HORIZONS_ITEM_EFFECTS), 1217);
	EXPECT_EQ(static_cast<int>(ESerializationVersion::NEW_HORIZONS_OUTFITS), 1216);
	EXPECT_EQ(static_cast<int>(ESerializationVersion::NEW_HORIZONS_ITEM_MOVEMENT), 1215);
	EXPECT_EQ(static_cast<int>(ESerializationVersion::NEW_HORIZONS_PENDING_HERO_CHOICES), 1214);
	EXPECT_EQ(static_cast<int>(ESerializationVersion::NEW_HORIZONS_INSPECTED_NEUTRAL_ARMIES), 1213);
	EXPECT_EQ(static_cast<int>(ESerializationVersion::NEW_HORIZONS_HAZARDOUS_BEASTS), 1212);
	EXPECT_EQ(static_cast<int>(ESerializationVersion::NEW_HORIZONS_OPPORTUNITY_ATTACK), 1211);
	EXPECT_EQ(static_cast<int>(ESerializationVersion::NEW_HORIZONS_UNIFIED_ACTIVATION), 1210);
	EXPECT_EQ(static_cast<int>(ESerializationVersion::NEW_HORIZONS_RESISTANCE_RULES), 1209);
	EXPECT_EQ(static_cast<int>(ESerializationVersion::NEW_HORIZONS_CLEAVE_STATE), 1208);
	EXPECT_EQ(static_cast<int>(ESerializationVersion::NEW_HORIZONS_MAGIC_SHOT_AND_GROUNDING), 1207);
	EXPECT_EQ(static_cast<int>(ESerializationVersion::NEW_HORIZONS_RESISTANCE), 1206);
	EXPECT_EQ(static_cast<int>(ESerializationVersion::NEW_HORIZONS_REINFORCED_MACHINES), 1205);
	EXPECT_EQ(static_cast<int>(ESerializationVersion::NEW_HORIZONS_TOWN_NAME_SPECIALIZATIONS), 1204);
	EXPECT_EQ(static_cast<int>(ESerializationVersion::NEW_HORIZONS_ELEMENTAL_TIDES), 1202);
	EXPECT_EQ(static_cast<int>(ESerializationVersion::NEW_HORIZONS_TENT_ACTIONS), 1201);
	EXPECT_EQ(static_cast<int>(ESerializationVersion::NEW_HORIZONS_GOVERNOR_FACTION_PROGRAMS), 1200);
	EXPECT_EQ(static_cast<int>(ESerializationVersion::NEW_HORIZONS_HOUSE_OF_WISDOM_REFRESH), 1199);
	EXPECT_EQ(static_cast<int>(ESerializationVersion::NEW_HORIZONS_STANDING_CART_EFFECTS), 1198);
	EXPECT_EQ(static_cast<int>(ESerializationVersion::NEW_HORIZONS_GOVERNOR_ONLY_STEWARDS), 1197);
	EXPECT_EQ(static_cast<int>(ESerializationVersion::NEW_HORIZONS_SUPPORT_MACHINE_MARKERS), 1196);
	EXPECT_EQ(static_cast<int>(ESerializationVersion::NEW_HORIZONS_ELEMENTAL_NEXUS), 1195);
	EXPECT_EQ(static_cast<int>(ESerializationVersion::NEW_HORIZONS_SECRET_TUNNEL), 1194);
	EXPECT_EQ(static_cast<int>(ESerializationVersion::NEW_HORIZONS_GOVERNOR_PROJECT_EXPANSION), 1193);
	EXPECT_EQ(static_cast<int>(ESerializationVersion::NEW_HORIZONS_CARAVANS_OPTION), 1192);
	EXPECT_EQ(static_cast<int>(ESerializationVersion::NEW_HORIZONS_DAYS_MARCH_OPTION), 1191);
	EXPECT_EQ(static_cast<int>(ESerializationVersion::NEW_HORIZONS_GOVERNORS_OPTION), 1190);
	EXPECT_EQ(static_cast<int>(ESerializationVersion::NEW_HORIZONS_LEADERSHIP_MODES), 1189);
	EXPECT_EQ(static_cast<int>(ESerializationVersion::NEW_HORIZONS_LEADERSHIP_BYPASS), 1188);
	EXPECT_EQ(static_cast<int>(ESerializationVersion::NEW_HORIZONS_GOVERNOR_TERRAIN_PROTOTYPES), 1187);
	EXPECT_EQ(static_cast<int>(ESerializationVersion::NEW_HORIZONS_FIRST_TAVERN_HIRE), 1185);
	EXPECT_EQ(static_cast<int>(ESerializationVersion::NEW_HORIZONS_TOWN_SPECIALIZATIONS), 1186);
	EXPECT_EQ(static_cast<int>(ESerializationVersion::NEW_HORIZONS_WARCAST), 1168);
	EXPECT_EQ(static_cast<int>(ESerializationVersion::NEW_HORIZONS_SYLVAN_AMBUSH), 1167);
	EXPECT_EQ(static_cast<int>(ESerializationVersion::NEW_HORIZONS_REVISED_SPECIALTIES), 1166);
	EXPECT_EQ(static_cast<int>(ESerializationVersion::NEW_HORIZONS_DOUBLE_CAST_CHOSEN_PRAYERS), 1165);
	EXPECT_EQ(ESerializationVersion::MINIMAL, ESerializationVersion::NEW_HORIZONS_CHAMPION_CLASSES);
	EXPECT_LE(ESerializationVersion::MINIMAL, ESerializationVersion::CURRENT);
	EXPECT_LT(ESerializationVersion::NEW_HORIZONS_CLEAVE_STATE, ESerializationVersion::MINIMAL);
	EXPECT_LT(ESerializationVersion::NEW_HORIZONS_CONSECRATED_ARMS, ESerializationVersion::MINIMAL);
}

namespace
{
/// Captures written before format 1179 never held the 34th Skill, Quartermaster;
/// its starts and Surgeon belonged to War Machines.
JsonNode beforeQuartermaster(JsonNode rules)
{
	constexpr auto quartermaster = "new-horizons:quartermaster";
	rules.Struct().erase("quartermasterPolicy");
	if(rules.Struct().contains("skills"))
		rules["skills"].Struct().erase(quartermaster);
	if(rules.Struct().contains("skillOfferWeights"))
		for(auto & [heroClass, row] : rules["skillOfferWeights"].Struct())
			row.Struct().erase(quartermaster);
	auto & starts = rules["startingSkills"];
	if(starts.isStruct())
	{
		for(auto & [hero, profile] : starts["startingPerkProfiles"].Struct())
			for(auto & choice : profile.Vector())
				if(choice["skill"].String() == quartermaster)
				{
					choice["skill"].String() = "new-horizons:warMachines";
					choice["perk"].String() = "new-horizons:warMachines.surgeon";
				}
		for(auto & [hero, profile] : starts["startingDevelopmentProfiles"].Struct())
			for(auto & entry : profile["skills"].Vector())
				if(entry["skill"].String() == quartermaster)
					entry["skill"].String() = "new-horizons:warMachines";
	}
	else
		rules.Struct().erase("startingSkills");
	return rules;
}

/// Captures written before format 1168 never held the 33rd Skill, Warcasting.
JsonNode beforeWarcast(JsonNode rules)
{
	rules = beforeQuartermaster(std::move(rules));
	rules.Struct().erase("warcastPolicy");
	if(rules.Struct().contains("skills"))
		rules["skills"].Struct().erase("new-horizons:warcast");
	if(rules.Struct().contains("skillOfferWeights"))
		for(auto & [heroClass, row] : rules["skillOfferWeights"].Struct())
			row.Struct().erase("new-horizons:warcast");
	return rules;
}
}

TEST(CapturedRulePool, RevisedSpecialtyRulesRefuseTheDoubleCastFormat)
{
	VCMI_TEST_REQUIRE_ORIGINAL_DATA();
	const JsonNode perks(JsonPath::builtin("config/newHorizonsPerks"));
	const JsonNode heroes(JsonPath::builtin("config/newHorizonsHeroes"));
	ASSERT_TRUE(newHorizonsHeroes::requiresRevisedSpecialtyFormat(perks));
	ASSERT_TRUE(newHorizonsHeroes::requiresRevisedSpecialtyFormat(heroes));
	EXPECT_FALSE(newHorizonsHeroes::requiresRevisedSpecialtyFormat(overkillRandomPrayerRules()));
	EXPECT_FALSE(newHorizonsHeroes::requiresRevisedSpecialtyFormat(overkillRandomPrayerHeroes()));
	for(const auto & [kind, document] : {std::pair{CapturedRuleKind::Perks, perks}})
	{
		CapturedRulePool pool;
		pool.intern(kind, document);
		CMemorySerializer older;
		older.oser.version = ESerializationVersion::NEW_HORIZONS_DOUBLE_CAST_CHOSEN_PRAYERS;
		EXPECT_THROW(older.oser & pool, std::runtime_error);
		CMemorySerializer forged;
		forged.oser.version = ESerializationVersion::NEW_HORIZONS_DOUBLE_CAST_CHOSEN_PRAYERS;
		forged.iser.version = ESerializationVersion::NEW_HORIZONS_DOUBLE_CAST_CHOSEN_PRAYERS;
		forged.oser & int64_t{1} & int64_t{static_cast<int64_t>(kind)} & document & int64_t{0};
		CapturedRulePool decoded;
		EXPECT_THROW(forged.iser & decoded, std::runtime_error);
		CMemorySerializer current;
		ASSERT_NO_THROW(current.oser & pool);
		CapturedRulePool restored;
		EXPECT_NO_THROW(current.iser & restored);
	}
}

TEST(CapturedRulePool, ActivatedOrdinaryCoefficientsRoundtripAndOlderCapturesStayWithoutThem)
{
	VCMI_TEST_REQUIRE_ORIGINAL_DATA();
	const auto policy = [](const CapturedRulePool & pool, auto id) -> const JsonNode &
	{
		return pool.document(id, CapturedRuleKind::WorldDevelopment)->document()["additionalSpecialties"]["ordinaryCreatureSpecialties"];
	};
	const JsonNode shipped(JsonPath::builtin("config/newHorizonsHeroes"));
	CapturedRulePool pool;
	const auto id = pool.intern(CapturedRuleKind::WorldDevelopment, shipped);
	ASSERT_TRUE(newHorizonsHeroes::requiresNecropolisSpecialtyFormat(shipped));
	ASSERT_TRUE(newHorizonsHeroes::requiresDungeonSpecialtyFormat(shipped));
	ASSERT_TRUE(newHorizonsHeroes::requiresStrongholdSpecialtyFormat(shipped));
	CMemorySerializer preceding;
	preceding.oser.version = ESerializationVersion::NEW_HORIZONS_MARCH_LEFT;
	EXPECT_THROW(preceding.oser & pool, std::runtime_error);
	CMemorySerializer current;
	ASSERT_NO_THROW(current.oser & pool);
	CapturedRulePool restored;
	ASSERT_NO_THROW(current.iser & restored);
	EXPECT_TRUE(equalCapturedDocuments(restored.document(id, CapturedRuleKind::WorldDevelopment)->document(), shipped));
	for(const auto & row : activatedOrdinarySpecialties())
		for(const auto & [key, value] : row.coefficients)
			EXPECT_EQ(policy(restored, id)[key].Integer(), value) << key;

	// 1164 and 1165 saves keep their captured absence; nothing is synthesized on load.
	auto older = beforeWarcast(overkillRandomPrayerHeroes());
	// Aislinn's Life Drain book replacement was absent before the Necropolis revision.
	older["startingSkills"]["startingBookReplacements"].Struct().erase("core:aislinn");
	// Dungeon, Stronghold, Fortress and Conflux books postdate both historical epochs.
	for(const auto * hero : {"core:alamar", "core:jeddite", "core:deemer", "core:terek", "core:voy", "core:merist",
		"core:brissa", "core:ciele", "core:labetha", "core:inteus", "core:aenain", "core:kalt"})
		older["startingSkills"]["startingBookReplacements"].Struct().erase(hero);
	ASSERT_FALSE(newHorizonsHeroes::requiresNecropolisSpecialtyFormat(older));
	ASSERT_FALSE(newHorizonsHeroes::requiresDungeonSpecialtyFormat(older));
	ASSERT_FALSE(newHorizonsHeroes::requiresStrongholdSpecialtyFormat(older));
	ASSERT_FALSE(newHorizonsHeroes::requiresFortressSpecialtyFormat(older));
	ASSERT_FALSE(newHorizonsHeroes::requiresConfluxSpecialtyFormat(older));
	for(const auto version : {ESerializationVersion::NEW_HORIZONS_CONSECRATED_ARMS,
		ESerializationVersion::NEW_HORIZONS_DOUBLE_CAST_CHOSEN_PRAYERS, ESerializationVersion::CURRENT})
	{
		CapturedRulePool legacy;
		const auto legacyId = legacy.intern(CapturedRuleKind::WorldDevelopment, older);
		CMemorySerializer stored;
		stored.oser.version = version;
		stored.iser.version = version;
		ASSERT_NO_THROW(stored.oser & legacy);
		CapturedRulePool loaded;
		ASSERT_NO_THROW(stored.iser & loaded);
		EXPECT_TRUE(equalCapturedDocuments(loaded.document(legacyId, CapturedRuleKind::WorldDevelopment)->document(), older));
		for(const auto & row : activatedOrdinarySpecialties())
			for(const auto & [key, value] : row.coefficients)
				EXPECT_FALSE(policy(loaded, legacyId).Struct().contains(key)) << key;
	}
}

TEST(CapturedRulePool, ResolvedCapabilityWrittenBeforeACreatureExistedLoadsWithItsRows)
{
	VCMI_TEST_REQUIRE_ORIGINAL_DATA();
	const JsonNode world(JsonPath::builtin("config/newHorizonsCapabilities"));
	const auto knight = HeroClassID(HeroClassID::decode("core:knight"));
	const CreatureID faerie(CreatureID::decode("new-horizons:faerie"));
	const auto fresh = newHorizonsHeroes::resolveCapabilityRules(world, knight);
	auto saved = fresh;
	for(const auto * table : {"resolvedCreatureRequirements", "resolvedCreatureLines"})
		ASSERT_EQ(saved["leadership"][table].Struct().erase(faerie.toCreature()->getJsonKey()), 1u) << table;
	CapturedRulePool strict;
	EXPECT_THROW(strict.intern(CapturedRuleKind::ResolvedCapability, saved), std::runtime_error);

	// The table as a Beta 18 writer stored it: the pool itself cannot hold such a document.
	for(const auto version : {ESerializationVersion::NEW_HORIZONS_LEADERSHIP_BYPASS, ESerializationVersion::CURRENT})
	{
		CMemorySerializer wire;
		wire.oser.version = version;
		wire.iser.version = version;
		wire.oser & int64_t{1};
		wire.oser & static_cast<int64_t>(CapturedRuleKind::ResolvedCapability);
		wire.oser & saved;
		wire.oser & int64_t{0};
		CapturedRulePool loaded;
		ASSERT_NO_THROW(wire.iser & loaded);
		ASSERT_EQ(loaded.documentCount(), 1u);
		const auto & document = loaded.document(1, CapturedRuleKind::ResolvedCapability)->document();
		EXPECT_TRUE(equalCapturedDocuments(document, fresh));
		EXPECT_EQ(newHorizonsHeroes::capabilityCreatureLeadershipRequirement(document, faerie), 45);
		// A hero of that class captured after the load shares the loaded document.
		const auto worldId = loaded.intern(CapturedRuleKind::WorldCapability, world);
		EXPECT_EQ(loaded.captureCapability(worldId, knight), loaded.document(1, CapturedRuleKind::ResolvedCapability));
		EXPECT_EQ(loaded.documentCount(), 2u);
	}

	// A forged stored row still refuses the whole table and keeps the previous pool.
	auto forged = saved;
	forged["leadership"]["resolvedCreatureRequirements"]["core:skeletonWarrior"].Integer() = 1;
	CMemorySerializer wire;
	wire.oser & int64_t{1};
	wire.oser & static_cast<int64_t>(CapturedRuleKind::ResolvedCapability);
	wire.oser & forged;
	wire.oser & int64_t{0};
	CapturedRulePool kept;
	kept.intern(CapturedRuleKind::Mastery, JsonNode());
	EXPECT_THROW(wire.iser & kept, std::runtime_error);
	EXPECT_EQ(kept.documentCount(), 1u);
}

TEST(CapturedRulePool, DungeonDocumentsRejectHistoricalWriterAndForgedHistoricalReader)
{
	VCMI_TEST_REQUIRE_ORIGINAL_DATA();
	const JsonNode shipped(JsonPath::builtin("config/newHorizonsHeroes"));
	ASSERT_TRUE(newHorizonsHeroes::requiresDungeonSpecialtyFormat(shipped));
	CapturedRulePool current;
	current.intern(CapturedRuleKind::WorldDevelopment, shipped);
	CMemorySerializer historical;
	historical.oser.version = ESerializationVersion::NEW_HORIZONS_NECROPOLIS_SPECIALTIES;
	EXPECT_THROW(historical.oser & current, std::runtime_error);
	EXPECT_TRUE(historical.extractBuffer().empty());

	// Forge an old envelope carrying the unchanged current document. Rejection
	// must not replace an already valid destination pool with partial state.
	CMemorySerializer forged;
	forged.oser.version = ESerializationVersion::NEW_HORIZONS_NECROPOLIS_SPECIALTIES;
	forged.iser.version = ESerializationVersion::NEW_HORIZONS_NECROPOLIS_SPECIALTIES;
	forged.oser & int64_t{1} & int64_t{static_cast<int64_t>(CapturedRuleKind::WorldDevelopment)}
		& shipped & int64_t{0};
	CapturedRulePool decoded;
	const auto existingId = decoded.intern(CapturedRuleKind::Mastery, JsonNode());
	const auto existing = decoded.document(existingId, CapturedRuleKind::Mastery);
	EXPECT_THROW(forged.iser & decoded, std::runtime_error);
	EXPECT_EQ(decoded.documentCount(), 1u);
	EXPECT_EQ(decoded.document(existingId, CapturedRuleKind::Mastery), existing);
}

TEST(CapturedRulePool, WideAndNegativeWireIdentitiesCannotAliasValidSmallReferences)
{
	CapturedRulePool pool;
	pool.intern(CapturedRuleKind::Mastery, JsonNode());
	for(const int64_t invalid : {-1LL, 0LL, 4294967297LL})
	{
		MasteryRef target(JsonNode{});
		const auto original = target.owner();
		CMemorySerializer wire;
		wire.oser & true;
		wire.oser & invalid;
		CapturedRuleWireScope scope(wire.iser, pool);
		EXPECT_THROW(wire.iser & target, std::runtime_error);
		EXPECT_EQ(target.owner(), original);
	}
}
