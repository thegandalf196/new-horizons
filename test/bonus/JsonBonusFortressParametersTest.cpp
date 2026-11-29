/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "../OriginalDataRequirement.h"
#include "../../lib/bonuses/Bonus.h"
#include "../../lib/bonuses/BonusParameters.h"
#include "../../lib/battle/NewHorizonsSpecialtyProcs.h"
#include "../../lib/json/JsonBonus.h"

namespace
{
JsonNode poisonJson(BonusType type = BonusType::POISON)
{
	Bonus bonus(BonusDuration::N_TURNS, type, BonusSource::SPELL_EFFECT,
		type == BonusType::POISON ? 60 : -20, BonusSourceID(SpellID(SpellID::POISON)), BonusSubtypeID(),
		type == BonusType::POISON ? BonusValueType::INDEPENDENT_MAX : BonusValueType::PERCENT_TO_ALL);
	bonus.turnsRemain = 3;
	bonus.stacking = "new-horizons:broghild:scaledVenom";
	bonus.parameters = std::make_shared<BonusParameters>(20);
	return bonus.toJsonNode();
}
}

TEST(JsonBonusFortressParametersTest, AuthoredScalarRampSurvivesBothPoisonRecordsAndJsonRoundtrip)
{
	VCMI_TEST_REQUIRE_ORIGINAL_DATA();
	for(const auto type : {BonusType::POISON, BonusType::STACK_HEALTH})
		for(const int step : {1, 20, 100})
		{
			auto json = poisonJson(type);
			json["addInfo"].Integer() = step;
			const auto parsed = JsonUtils::parseBonus(json);
			ASSERT_NE(parsed, nullptr);
			ASSERT_NE(parsed->parameters, nullptr);
			EXPECT_EQ(parsed->parameters->toNumber(), step);
			EXPECT_EQ(parsed->turnsRemain, 3);
			EXPECT_TRUE(newHorizonsSpecialtyProcs::isStrongWyvernPoison(parsed.get()));
			const auto restored = JsonUtils::parseBonus(parsed->toJsonNode());
			ASSERT_NE(restored->parameters, nullptr);
			EXPECT_EQ(restored->parameters->toNumber(), step);
		}
}

TEST(JsonBonusFortressParametersTest, ReservedRampRejectsMissingNonintegerAndOutOfRangePayloads)
{
	VCMI_TEST_REQUIRE_ORIGINAL_DATA();
	for(const auto type : {BonusType::POISON, BonusType::STACK_HEALTH})
	{
		const auto valid = poisonJson(type);
		auto malformed = valid;
		malformed.Struct().erase("addInfo");
		EXPECT_THROW(JsonUtils::parseBonus(malformed), std::runtime_error);
		for(const int step : {0, -1, 101})
		{
			malformed = valid;
			malformed["addInfo"].Integer() = step;
			EXPECT_THROW(JsonUtils::parseBonus(malformed), std::runtime_error);
		}
		for(const auto text : {"20", "wrong"})
		{
			malformed = valid;
			malformed["addInfo"].String() = text;
			EXPECT_THROW(JsonUtils::parseBonus(malformed), std::runtime_error);
		}
		malformed = valid;
		malformed["addInfo"].Float() = 20.0;
		EXPECT_THROW(JsonUtils::parseBonus(malformed), std::runtime_error);
	}
	auto wrongType = poisonJson();
	wrongType["type"].String() = "MORALE";
	EXPECT_THROW(JsonUtils::parseBonus(wrongType), std::runtime_error);
}

TEST(JsonBonusFortressParametersTest, ScalarMetadataDoesNotAuthorizeWrongSourceOrValueType)
{
	VCMI_TEST_REQUIRE_ORIGINAL_DATA();
	for(const auto field : {"sourceType", "valueType"})
	{
		auto json = poisonJson();
		json[field].String() = std::string(field) == "sourceType" ? "OTHER" : "ADDITIVE_VALUE";
		const auto parsed = JsonUtils::parseBonus(json);
		ASSERT_NE(parsed, nullptr);
		EXPECT_THROW(newHorizonsSpecialtyProcs::isStrongWyvernPoison(parsed.get()), std::runtime_error);
	}
}

TEST(JsonBonusFortressParametersTest, HistoricalStrongAndOrdinaryPoisonStillNeedNoScaledRamp)
{
	VCMI_TEST_REQUIRE_ORIGINAL_DATA();
	for(const auto stacking : {"new-horizons:broghild:wyvernVenom", "core:poison"})
	{
		auto json = poisonJson();
		json["stacking"].String() = stacking;
		json.Struct().erase("addInfo");
		const auto parsed = JsonUtils::parseBonus(json);
		ASSERT_NE(parsed, nullptr);
		EXPECT_EQ(parsed->parameters, nullptr);
		EXPECT_EQ(newHorizonsSpecialtyProcs::isStrongWyvernPoison(parsed.get()),
			std::string(stacking) == "new-horizons:broghild:wyvernVenom");
		EXPECT_EQ(parsed->val, 60);
		EXPECT_EQ(parsed->turnsRemain, 3);
	}
}
