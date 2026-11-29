/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "../OriginalDataRequirement.h"
#include "../../lib/entities/hero/NewHorizonsFortressSpecialties.h"
#include "../../lib/json/JsonNode.h"
#include "../../lib/entities/hero/NewHorizonsFortressSerialization.h"
#include "../../lib/GameSettings.h"
#include "../../lib/filesystem/ResourcePath.h"
#include "../../lib/serializer/CMemorySerializer.h"
#include "../../lib/bonuses/Bonus.h"
#include "../../lib/bonuses/BonusSerializationContext.h"

namespace
{
JsonNode fortressTestRow()
{
	const std::string text = R"({
		"marshSharpshooter":{"damagePercent":10},
		"holdout":{"protectionBonusPermille":200},
		"stoneGaze":{"chanceBonusBasisPoints":500,"chanceBonusBasisPointsPerLevel":50,"maximumChanceBonusBasisPoints":1500},
		"witheringHex":{"damagePercent":3,"damagePercentPerLevel":3,"maximumDamagePercent":60},
		"hydraKeeper":{"healBasisPoints":500,"healBasisPointsPerLevel":25,"maximumHealBasisPoints":1000},
		"fortressLevelScaling":{"enabled":true}
	})";
	return JsonNode(text.data(), text.size(), "Fortress rules test");
}
}
TEST(FortressSpecialtyRules, ValidatesFractionalScalingAndRejectsInvertedCaps)
{
	auto row = fortressTestRow();
	EXPECT_NO_THROW(newHorizonsHeroes::validateFortressSpecialtyRows(row));
	row["stoneGaze"]["maximumChanceBonusBasisPoints"].Integer() = 400;
	EXPECT_THROW(newHorizonsHeroes::validateFortressSpecialtyRows(row), std::runtime_error);
}
TEST(FortressSpecialtyRules, MissingRowsRemainOptional)
{
	JsonNode row;
	row.Struct();
	EXPECT_NO_THROW(newHorizonsHeroes::validateFortressSpecialtyRows(row));
}
TEST(FortressSpecialtyRules, ScaledPoisonRefusesHistoricalCodec)
{
	Bonus scaled(BonusDuration::N_TURNS, BonusType::POISON, BonusSource::SPELL_EFFECT, 60, BonusSourceID());
	scaled.stacking = "new-horizons:broghild:scaledVenom";
	BonusSerializationContext old{true, true};
	EXPECT_THROW(newHorizonsHeroes::validateFortressBonusSerialization(scaled, old), std::runtime_error);
	old.fortressSpecialtiesSupported = true;
	EXPECT_NO_THROW(newHorizonsHeroes::validateFortressBonusSerialization(scaled, old));
}

TEST(FortressSpecialtyRules, EachNewBookRequiresTheFortressWriterWithoutOptionalRows)
{
	VCMI_TEST_REQUIRE_ORIGINAL_DATA();
	JsonNode authored(JsonPath::builtin("config/newHorizonsHeroes"));
	auto & rows = authored["revisedSpecialties"].Struct();
	for(const auto * key : {"fortressLevelScaling", "marshSharpshooter", "holdout", "stoneGaze",
		"witheringHex", "hydraKeeper", "windWitch", "mending", "diligentStudent"})
		rows.erase(key);
	const auto & books = authored["startingSkills"]["startingBookReplacements"];
	for(const auto * hero : {"core:voy", "core:merist"})
	{
		JsonNode book;
		book["startingSkills"]["startingBookReplacements"][hero] = books[hero];
		ASSERT_FALSE(books[hero]["from"].String().empty());
		EXPECT_TRUE(newHorizonsHeroes::requiresFortressSpecialtyFormat(book));
		for(const auto * kind : {"newHorizons", "newHorizonsPerks"})
		{
			JsonNode overlay;
			overlay["heroes"][kind] = book;
			EXPECT_TRUE(newHorizonsHeroes::requiresFortressSpecialtyFormat(overlay));
		}
	}
	GameSettings settings;
	settings.addOverride(EGameSettings::HEROES_NEW_HORIZONS, authored);
	CMemorySerializer current;
	ASSERT_NO_THROW(settings.serialize(current.oser));
	GameSettings restored;
	ASSERT_NO_THROW(restored.serialize(current.iser));
	EXPECT_EQ(settings.getValue(EGameSettings::HEROES_NEW_HORIZONS), restored.getValue(EGameSettings::HEROES_NEW_HORIZONS));
	CMemorySerializer previous;
	previous.oser.version = ESerializationVersion::NEW_HORIZONS_STRONGHOLD_SPECIALTIES;
	EXPECT_THROW(settings.serialize(previous.oser), std::runtime_error);
	EXPECT_TRUE(previous.extractBuffer().empty());
}
