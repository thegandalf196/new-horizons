/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "../../lib/entities/hero/NewHorizonsPerkRules.h"
#include "../../lib/json/JsonNode.h"

namespace
{
JsonNode prayerRules()
{
	JsonNode rules;
	auto & policy = rules["divineMandatePolicy"];
	policy["version"].Integer() = 3;
	policy["potencyFaithBonusByRank"].Vector() = {JsonNode(0), JsonNode(0), JsonNode(3), JsonNode(5)};
	policy["ferventInvocationAdditionalFaith"].Integer() = 5;
	return rules;
}
}

TEST(ConsecratedArmsPolicy, CompleteCapturedFlatRankProfileIsAccepted)
{
	const auto rules = prayerRules();
	EXPECT_NO_THROW(newHorizonsHeroes::validatePassiveFactionPolicies(rules));
}

TEST(ConsecratedArmsPolicy, PartialOrExtendedProfilesAreRejected)
{
	const auto valid = prayerRules();
	for(const auto * missing : {"potencyFaithBonusByRank", "ferventInvocationAdditionalFaith"})
	{
		auto rules = valid;
		rules["divineMandatePolicy"].Struct().erase(missing);
		EXPECT_THROW(newHorizonsHeroes::validatePassiveFactionPolicies(rules), std::runtime_error);
	}
	auto rules = valid;
	rules["divineMandatePolicy"]["extraActions"].Integer() = 1;
	EXPECT_THROW(newHorizonsHeroes::validatePassiveFactionPolicies(rules), std::runtime_error);
}

TEST(ConsecratedArmsPolicy, TheAmountsComeFromTheData)
{
	auto rules = prayerRules();
	rules["divineMandatePolicy"]["potencyFaithBonusByRank"].Vector() = {JsonNode(0), JsonNode(1), JsonNode(4), JsonNode(6)};
	rules["divineMandatePolicy"]["ferventInvocationAdditionalFaith"].Integer() = 7;
	EXPECT_NO_THROW(newHorizonsHeroes::validatePassiveFactionPolicies(rules));
}

TEST(ConsecratedArmsPolicy, UnsupportedValuesAndNumericRepresentationsAreRejected)
{
	for(const auto index : {0u, 1u, 2u, 3u})
		for(const auto & wrong : {JsonNode(-1), JsonNode(101), JsonNode(3.0), JsonNode("3")})
		{
			auto rules = prayerRules();
			rules["divineMandatePolicy"]["potencyFaithBonusByRank"].Vector()[index] = wrong;
			EXPECT_THROW(newHorizonsHeroes::validatePassiveFactionPolicies(rules), std::runtime_error) << index;
		}
	auto falling = prayerRules();
	falling["divineMandatePolicy"]["potencyFaithBonusByRank"].Vector()[3].Integer() = 2;
	EXPECT_THROW(newHorizonsHeroes::validatePassiveFactionPolicies(falling), std::runtime_error);
	for(const int value : {-1, 101})
	{
		auto rules = prayerRules();
		rules["divineMandatePolicy"]["ferventInvocationAdditionalFaith"].Integer() = value;
		EXPECT_THROW(newHorizonsHeroes::validatePassiveFactionPolicies(rules), std::runtime_error);
	}
}
