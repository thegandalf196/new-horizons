/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "HeroCommandFixture.h"
#include "../../../lib/entities/hero/NewHorizonsSpecialtyArtwork.h"
#include "../../../client/windows/HeroSpecialtyPresentation.h"
#include "../../../lib/GameConstants.h"
#include "../../../lib/modding/CModHandler.h"
#include <tuple>

namespace newHorizonsThirteenSpecialtyArtTest
{

namespace
{
using ArtCase = std::tuple<const char *, const char *, const char *>;
class NewHorizonsThirteenSpecialtyArtTest : public HeroCommandFixture,
	public ::testing::WithParamInterface<ArtCase>
{
protected:
	void SetUp() override
	{
		HeroCommandFixture::SetUp();
		if(!vstd::contains(LIBRARY->modh->getActiveMods(), GameConstants::NEW_HORIZONS_MOD_SCOPE))
			GTEST_SKIP() << "Requires New Horizons content";
	}
	const CHero & prototype() const
	{
		return *HeroTypeID(HeroTypeID::decode(std::get<0>(GetParam()))).toHeroType();
	}
	JsonNode capturedRules() const
	{
		JsonNode rules(JsonPath::builtin("config/newHorizonsHeroes"));
		rules["revisedSpecialties"].Struct().erase("inexhaustibleKnowledge");
		auto & additional = rules["additionalSpecialties"];
		additional["preparedCreatureSpecialties"]["heroes"].Struct().erase("core:fiona");
		additional["ordinaryCreatureSpecialties"]["packPursuitSpeed"].Integer() = 5;
		return rules;
	}

	void expectSelected(const JsonNode & rules)
	{
		const auto & hero = prototype();
		const auto metadata = newHorizonsHeroes::resolveSpecialtyPresentation(hero, rules, JsonNode(), std::nullopt);
		const std::string stem = "newHorizons/heroSpecialties/" + std::string(std::get<2>(GetParam()));
		ASSERT_EQ(metadata.artwork, stem);
		const auto view = heroSpecialtyPresentation(hero, metadata);
		EXPECT_EQ(view.animation().getOriginalName(), stem + "/44");
		EXPECT_EQ(view.animation(true).getOriginalName(), stem + "/32");
		EXPECT_EQ(view.frame(), 0u);
		EXPECT_EQ(view.name, metadata.name);
		EXPECT_EQ(view.details.empty() ? view.description : view.details, metadata.description);
		if(metadata.summary.empty())
			EXPECT_TRUE(view.details.empty());
		else
			EXPECT_EQ(view.description, metadata.summary);
	}
};
TEST_P(NewHorizonsThirteenSpecialtyArtTest, CurrentPolicySelectsExactNativePair)
{
	const auto rules = capturedRules();
	expectSelected(rules);
}
TEST_P(NewHorizonsThirteenSpecialtyArtTest, ZeroCapturedCoefficientKeepsSelectedPair)
{
	auto rules = capturedRules();
	const std::string_view key = std::get<1>(GetParam());
	auto zero = rules;
	zero["additionalSpecialties"]["ordinaryCreatureSpecialties"][std::get<1>(GetParam())].Integer() = 0;
	if(key == "chillingPresenceReductionPercent" || key == "boneFormationFirstBandSize"
		|| key == "packPursuitSpeed" || key == "archshamanSpellMastery"
		|| key == "undertowDefensePerAttack" || key == "wyvernVenomPolicyVersion"
		|| key == "goblinFrenzyDamagePercent" || key == "dispellingShotMageChancePercent")
	{
		// A fixed or positive-only row rejects zero before any artwork is selected.
		EXPECT_THROW(newHorizonsHeroes::resolveSpecialtyPresentation(prototype(), zero, JsonNode(), std::nullopt),
			std::runtime_error);
		expectSelected(rules);
	}
	else
		expectSelected(zero);
}
TEST_P(NewHorizonsThirteenSpecialtyArtTest, MissingCapturedCoefficientRetainsHistoricalPresentation)
{
	auto rules = capturedRules();
	auto & policy = rules["additionalSpecialties"]["ordinaryCreatureSpecialties"].Struct();
	const std::string_view key = std::get<1>(GetParam());
	policy.erase(std::get<1>(GetParam()));
	if(key == "chillingPresenceReductionPercent")
	{
		policy.erase("chillingPresenceMoraleReduction");
		policy.erase("chillingPresenceLuckReduction");
	}
	if(key == "dispellingShotMageChancePercent")
	{
		EXPECT_THROW(newHorizonsHeroes::resolveSpecialtyPresentation(prototype(), rules, JsonNode(), std::nullopt),
			std::runtime_error);
		ASSERT_EQ(policy.erase("dispellingShotArchMageChancePercent"), 1u);
	}
	if(key == "boneFormationFirstBandSize")
		for(const auto * field : {"boneFormationFirstBandLimit", "boneFormationSecondBandSize",
			"boneFormationSecondBandLimit", "boneFormationRemainingBandSize"})
			policy.erase(field);
	const auto metadata = newHorizonsHeroes::resolveSpecialtyPresentation(prototype(), rules, JsonNode(), std::nullopt);
	rules["additionalSpecialties"].Struct().erase("ordinaryCreatureSpecialties");
	const auto historical = newHorizonsHeroes::resolveSpecialtyPresentation(prototype(), rules, JsonNode(), std::nullopt);
	EXPECT_EQ(metadata.artwork, historical.artwork);
	EXPECT_EQ(metadata.name, historical.name);
	EXPECT_EQ(metadata.description, historical.description);
	const auto view = heroSpecialtyPresentation(prototype(), metadata);
	const auto oldView = heroSpecialtyPresentation(prototype(), historical);
	EXPECT_EQ(view.animation().getOriginalName(), oldView.animation().getOriginalName());
	EXPECT_EQ(view.animation(true).getOriginalName(), oldView.animation(true).getOriginalName());
	EXPECT_EQ(view.frame(), oldView.frame());
}
TEST_P(NewHorizonsThirteenSpecialtyArtTest, AbsentConversionContextRetainsPrototypePresentation)
{
	const auto & hero = prototype();
	const auto metadata = newHorizonsHeroes::resolveSpecialtyPresentation(hero, JsonNode(), JsonNode(), std::nullopt);
	EXPECT_FALSE(metadata.artwork);
	EXPECT_EQ(metadata.name, hero.getSpecialtyNameTranslated());
	const auto view = heroSpecialtyPresentation(hero, metadata);
	EXPECT_EQ(view.animation().getOriginalName(), "UN44");
	EXPECT_EQ(view.animation(true).getOriginalName(), "UN32");
	EXPECT_EQ(view.frame(), static_cast<size_t>(hero.imageIndex));
}
INSTANTIATE_TEST_SUITE_P(SelectedThirteen, NewHorizonsThirteenSpecialtyArtTest, ::testing::Values(
	ArtCase{"core:ryland", "treantmootProtection", "RylandLivingBastion"},
	ArtCase{"core:charna", "chillingPresenceReductionPercent", "CharnaChillingPresence"},
	ArtCase{"core:galthran", "boneFormationFirstBandSize", "GalthranBoneFormation"},
	ArtCase{"core:shakti", "massedSpearsDamagePercent", "ShaktiMassedSpears"},
	ArtCase{"core:fiona", "packPursuitSpeed", "FionaPackPursuit"},
	ArtCase{"core:vokial", "bloodScentMaximumDamagePercent", "VokialBloodScent"},
	ArtCase{"core:piquedram", "stoneSentinelReductionPercent", "PiquedramStoneSentinel"},
	ArtCase{"core:vey", "archshamanSpellMastery", "VeyOgreWarcaller"},
	ArtCase{"core:lacus", "undertowDefensePerAttack", "LacusUndertow"},
	ArtCase{"core:broghild", "wyvernVenomPolicyVersion", "BroghildWyvernsPrey"},
	ArtCase{"core:gretchin", "goblinFrenzyDamagePercent", "GretchinMobPressure"},
	ArtCase{"core:aeris", "perfectMountMagicalDamageImmunity", "AerisWingbeat"},
	ArtCase{"core:theodorus", "dispellingShotMageChancePercent", "TheodorusMeasuredVolley"}
));
}
}
