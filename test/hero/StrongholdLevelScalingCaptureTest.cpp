/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "../OriginalDataRequirement.h"
#include "../../lib/entities/hero/NewHorizonsStrongholdSpecialties.h"
#include "../../lib/entities/hero/NewHorizonsFortressSerialization.h"
#include "../../lib/entities/hero/NewHorizonsConfluxSpecialties.h"
#include "../../lib/entities/hero/NewHorizonsFactionEquipmentShop.h"
#include "../../lib/entities/hero/NewHorizonsRevisedSpecialties.h"
#include "../../lib/nativeRules/CapturedRuleEnvelope.h"
#include "../../lib/serializer/CMemorySerializer.h"
#include "../../lib/GameSettings.h"
#include "../../lib/json/JsonNode.h"
#include "../../lib/filesystem/ResourcePath.h"

namespace
{
using namespace newHorizonsHeroes;
using namespace nativeRules;

constexpr std::array<const char *, 7> heroes{{
	"core:gurnisson", "core:jabarkas", "core:shiva", "core:gretchin",
	"core:krellion", "core:tyraxor", "core:vey"
}};

JsonNode shippedGrowth()
{
	return JsonNode(JsonPath::builtin("config/newHorizonsHeroes"));
}

JsonNode beforeStronghold(JsonNode rules)
{
	for(const auto * key : {"strongholdLevelScaling", "staffbreaker", "battleHungry",
		"vendetta", "strongman", "spiritTeacher", "victorsMomentum", "spoilsOfRage", "fireballPower"})
		rules["revisedSpecialties"].Struct().erase(key);
	// Fortress captures also postdate the historical Dungeon writer used here.
	for(const auto * key : {"fortressLevelScaling", "marshSharpshooter", "holdout", "stoneGaze",
		"witheringHex", "hydraKeeper", "windWitch", "mending", "diligentStudent"})
		rules["revisedSpecialties"].Struct().erase(key);
	// Conflux rows and books likewise did not exist in the Dungeon capture.
	for(const auto * key : {"stormHerald", "avleesGift", "childOfFlame", "stonecallerGrowth",
		"undertowGrowth", "earthshaper", "livingInfernoGrowth", "risingTideGrowth", "wallOfFlame",
		"earthsinger", "battleTested", "wiseBenefactor", "ancientTomes", "goldNose", "confluxLevelScaling"})
		rules["revisedSpecialties"].Struct().erase(key);
	for(const auto * key : {"embalmer", "defaultHeroRosterReplacements"})
		rules["revisedSpecialties"].Struct().erase(key);
	// Clavius kept Lord of the Crypts until Grave Profiteer (format 1197).
	rules["revisedSpecialties"].Struct().erase("graveProfiteer");
	rules["revisedSpecialties"]["lordOfTheCrypts"]["skeletonGrowthPerLevel"].Integer() = 1;
	// So did the Quartermaster roster (format 1179): its marker, offer weights and the
	// Quartermaster starts, which were War Machines with Surgeon.
	rules.Struct().erase("quartermasterPolicy");
	for(auto & [heroClass, row] : rules["skillOfferWeights"].Struct())
		row.Struct().erase("new-horizons:quartermaster");
	for(auto & [hero, profile] : rules["startingSkills"]["startingDevelopmentProfiles"].Struct())
		for(auto & entry : profile["skills"].Vector())
			if(entry["skill"].String() == "new-horizons:quartermaster")
				entry["skill"].String() = "new-horizons:warMachines";
	for(auto & [hero, profile] : rules["startingSkills"]["startingPerkProfiles"].Struct())
		for(auto & choice : profile.Vector())
			if(choice["skill"].String() == "new-horizons:quartermaster")
			{
				choice["skill"].String() = "new-horizons:warMachines";
				choice["perk"].String() = "new-horizons:warMachines.surgeon";
			}
	for(const auto * hero : {"core:terek", "core:voy", "core:merist", "core:brissa", "core:ciele",
		"core:labetha", "core:inteus", "core:aenain", "core:kalt"})
		rules["startingSkills"]["startingBookReplacements"].Struct().erase(hero);
	return rules;
}

JsonNode oneRetainedHero()
{
	auto rules = beforeStronghold(shippedGrowth());
	rules["revisedSpecialties"]["strongholdLevelScaling"]["core:vey"].Bool() = true;
	return rules;
}
}

TEST(StrongholdLevelScalingCapture, MissingAndPartialMapsKeepEachHeroIndependent)
{
	auto current = shippedGrowth();
	const auto compiled = strongholdSpecialtyRules(current);
	EXPECT_EQ(compiled.levelScalingHeroes.size(), heroes.size());
	for(const auto * hero : heroes)
		EXPECT_TRUE(strongholdLevelScalingEnabled(current, hero)) << hero;
	current["revisedSpecialties"].Struct().erase("strongholdLevelScaling");
	for(const auto * hero : heroes)
		EXPECT_FALSE(strongholdLevelScalingEnabled(current, hero)) << hero;
	ASSERT_TRUE(current["revisedSpecialties"]["levelScaling"].isStruct());

	auto partial = oneRetainedHero();
	for(const auto * hero : heroes)
		EXPECT_EQ(strongholdLevelScalingEnabled(partial, hero), std::string_view(hero) == "core:vey");
	partial["additionalSpecialties"]["ordinaryCreatureSpecialties"].Struct().erase("archshamanSpellMastery");
	EXPECT_FALSE(strongholdLevelScalingEnabled(partial, "core:vey"));
	partial = oneRetainedHero();
	partial["revisedSpecialties"].Struct().erase("levelScaling");
	EXPECT_FALSE(strongholdLevelScalingEnabled(partial, "core:vey"));
}

TEST(StrongholdLevelScalingCapture, OrdinaryGrowthUsesTheMatchingMarkerAndKeepsOtherFamilies)
{
	auto rules = shippedGrowth();
	EXPECT_TRUE(ordinaryLevelScalingEnabled(rules, "core:gretchin", "goblinFrenzyDamagePercent"));
	EXPECT_FALSE(ordinaryLevelScalingEnabled(rules, "core:vey", "goblinFrenzyDamagePercent"));
	EXPECT_FALSE(ordinaryLevelScalingEnabled(rules, "core:yog", "cyclopeanStunChancePercent"));
	rules["revisedSpecialties"].Struct().erase("strongholdLevelScaling");
	EXPECT_FALSE(ordinaryLevelScalingEnabled(rules, "core:gretchin", "goblinFrenzyDamagePercent"));
	EXPECT_TRUE(ordinaryLevelScalingEnabled(rules, "core:valeska", "relentlessBarrageDamagePercent"));
	for(const auto * field : {"furyOfTheHordeAttack", "furyOfTheHordeDefense", "furyOfTheHordeDamage", "orcRageMaximumDamagePercent"})
	{
		auto partial = shippedGrowth();
		partial["additionalSpecialties"]["ordinaryCreatureSpecialties"].Struct().erase(field);
		EXPECT_FALSE(strongholdLevelScalingEnabled(partial, "core:jabarkas")) << field;
	}
}

TEST(StrongholdLevelScalingCapture, MalformedAndUnknownOptInsRejectWhilePresenceClaimsTheEpoch)
{
	for(const auto & malformed : {JsonNode(false), JsonNode(0), JsonNode(1), JsonNode("true")})
	{
		auto rules = oneRetainedHero();
		rules["revisedSpecialties"]["strongholdLevelScaling"]["core:vey"] = malformed;
		EXPECT_TRUE(requiresStrongholdSpecialtyFormat(rules));
		EXPECT_THROW(strongholdSpecialtyRules(rules), std::runtime_error);
		EXPECT_THROW(validateRevisedSpecialtiesSerialization(rules), std::runtime_error);
		rules["revisedSpecialties"]["strongholdLevelScaling"] = malformed;
		EXPECT_TRUE(requiresStrongholdSpecialtyFormat(rules));
		EXPECT_THROW(strongholdSpecialtyRules(rules), std::runtime_error);
	}
	auto unknown = oneRetainedHero();
	unknown["revisedSpecialties"]["strongholdLevelScaling"]["core:yog"].Bool() = true;
	EXPECT_THROW(strongholdSpecialtyRules(unknown), std::runtime_error);
	auto empty = oneRetainedHero();
	empty["revisedSpecialties"]["strongholdLevelScaling"].Struct().clear();
	EXPECT_TRUE(requiresStrongholdSpecialtyFormat(empty));
	EXPECT_TRUE(strongholdSpecialtyRules(empty).levelScalingHeroes.empty());
	EXPECT_FALSE(strongholdLevelScalingEnabled(empty, "core:vey"));
}

TEST(StrongholdLevelScalingCapture, MixedPoolRoundtripKeepsCapturedAbsenceAndRejectsOlderWriterBeforePrefix)
{
	VCMI_TEST_REQUIRE_ORIGINAL_DATA();
	const auto historical = beforeStronghold(shippedGrowth());
	const auto partial = oneRetainedHero();
	ASSERT_FALSE(requiresStrongholdSpecialtyFormat(historical));
	ASSERT_FALSE(requiresFortressSpecialtyFormat(historical));
	ASSERT_FALSE(requiresFortressSpecialtyFormat(partial));
	ASSERT_FALSE(requiresConfluxSpecialtyFormat(historical));
	ASSERT_FALSE(requiresConfluxSpecialtyFormat(partial));
	ASSERT_FALSE(requiresFactionEquipmentFormat(historical));
	ASSERT_FALSE(requiresFactionEquipmentFormat(partial));
	ASSERT_TRUE(requiresStrongholdSpecialtyFormat(partial));
	CapturedRulePool pool;
	const auto oldId = pool.intern(CapturedRuleKind::WorldDevelopment, historical);
	const auto newId = pool.intern(CapturedRuleKind::WorldDevelopment, partial);
	ASSERT_NE(oldId, newId);
	CMemorySerializer older;
	older.oser.version = ESerializationVersion::NEW_HORIZONS_DUNGEON_SPECIALTIES;
	EXPECT_THROW(older.oser & pool, std::runtime_error);
	EXPECT_TRUE(older.extractBuffer().empty());
	CMemorySerializer current;
	ASSERT_NO_THROW(current.oser & pool);
	CapturedRulePool restored;
	ASSERT_NO_THROW(current.iser & restored);
	EXPECT_TRUE(equalCapturedDocuments(restored.document(oldId, CapturedRuleKind::WorldDevelopment)->document(), historical));
	EXPECT_TRUE(equalCapturedDocuments(restored.document(newId, CapturedRuleKind::WorldDevelopment)->document(), partial));
	EXPECT_FALSE(strongholdLevelScalingEnabled(restored.document(oldId, CapturedRuleKind::WorldDevelopment)->document(), "core:vey"));
	EXPECT_TRUE(strongholdLevelScalingEnabled(restored.document(newId, CapturedRuleKind::WorldDevelopment)->document(), "core:vey"));

	CapturedRulePool oldPool;
	oldPool.intern(CapturedRuleKind::WorldDevelopment, historical);
	CMemorySerializer legacy;
	legacy.oser.version = ESerializationVersion::NEW_HORIZONS_DUNGEON_SPECIALTIES;
	legacy.iser.version = legacy.oser.version;
	ASSERT_NO_THROW(legacy.oser & oldPool);
	CapturedRulePool loadedLegacy;
	ASSERT_NO_THROW(legacy.iser & loadedLegacy);
	EXPECT_TRUE(equalCapturedDocuments(loadedLegacy.document(1, CapturedRuleKind::WorldDevelopment)->document(), historical));
}

TEST(StrongholdLevelScalingCapture, ForgedHistoricalReaderRejectsWithoutReplacingExistingCaptures)
{
	VCMI_TEST_REQUIRE_ORIGINAL_DATA();
	const auto partial = oneRetainedHero();
	CMemorySerializer forged;
	forged.oser.version = ESerializationVersion::NEW_HORIZONS_DUNGEON_SPECIALTIES;
	forged.iser.version = forged.oser.version;
	forged.oser & int64_t{1} & int64_t{static_cast<int64_t>(CapturedRuleKind::WorldDevelopment)} & partial & int64_t{0};
	CapturedRulePool decoded;
	const auto oldId = decoded.intern(CapturedRuleKind::WorldDevelopment, beforeStronghold(shippedGrowth()));
	const auto owner = decoded.document(oldId, CapturedRuleKind::WorldDevelopment);
	EXPECT_THROW(forged.iser & decoded, std::runtime_error);
	EXPECT_EQ(decoded.documentCount(), 1u);
	EXPECT_EQ(decoded.document(oldId, CapturedRuleKind::WorldDevelopment), owner);

	GameSettings settings;
	settings.addOverride(EGameSettings::HEROES_NEW_HORIZONS, partial);
	CMemorySerializer unsupported;
	unsupported.oser.version = ESerializationVersion::NEW_HORIZONS_DUNGEON_SPECIALTIES;
	EXPECT_THROW(settings.serialize(unsupported.oser), std::runtime_error);
	EXPECT_TRUE(unsupported.extractBuffer().empty());
}
