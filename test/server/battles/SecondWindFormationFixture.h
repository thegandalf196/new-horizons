/* Part of VCMI / New Horizons. GPL-2.0-or-later. See license.txt. */
#pragma once

#include "HeroCommandFixture.h"
#include "HistoricalPassiveDivineRules.h"
#include "../../hero/PinnedStartingPerks.h"

class SecondWindFormationFixture : public HeroCommandFixture
{
protected:
	void mapLoaded(CMap * map) override
	{
		HeroCommandFixture::mapLoaded(map);
		// The Formation controls exercise unified progression and passive
		// Divine Mandate 2, before four-offer advancement and Consecrated Arms.
		JsonNode perks(JsonPath::builtin("config/newHorizonsPerks"));
		perks.Struct().erase("fourOfferProgressionVersion");
		perks["unifiedSkillProgressionVersion"].Integer() = 1;
		captureHistoricalPassiveDivineRules(perks);
		map->overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS, heroesForPinnedPerks(perks));
		map->overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS_PERKS, perks);
	}

	void selectBasicAuthority()
	{
		constexpr auto authority = "new-horizons:authority";
		constexpr auto massedRanks = "new-horizons:authority.massedRanks";
		const auto & rules = attackerSideHero->getPerkState().getRules();
		ASSERT_EQ(rules["commandAuthorityPolicy"]["version"].Integer(), 1);
		ASSERT_EQ(rules["unifiedSkillProgressionVersion"].Integer(), 1);
		ASSERT_EQ(rules["warfarePolicyVersion"].Integer(), 1);
		ASSERT_EQ(rules["divineMandatePolicy"]["version"].Integer(), 2);
		ASSERT_EQ(attackerSideHero->getPerkSkillRank(authority), 0);
		// Use ordinary rank advancement and a real legal Basic-tier offer.
		gameHandler->levelUpHero(attackerSideHero, SecondarySkill(SecondarySkill::decode(authority)), false);
		ASSERT_EQ(attackerSideHero->getPerkSkillRank(authority), MasteryLevel::BASIC);
		const auto offers = attackerSideHero->getPerkState().candidatesForSkillTier(authority, 1);
		ASSERT_EQ(offers.size(), 4u);
		for(size_t choice = 0; choice < offers.size(); ++choice)
		{
			if(offers[choice].selection.perkId != massedRanks) continue;
			gameHandler->levelUpHero(attackerSideHero, offers, choice, 0, false);
			ASSERT_TRUE(attackerSideHero->hasActivePerk(authority, massedRanks));
			return;
		}
		FAIL() << "No legal Basic Authority Massed Ranks offer";
	}
};
