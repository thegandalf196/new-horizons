/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "../../HistoricalFactionPerkRules.h"
#include "../../NewHorizonsHistoricalAdventurePolicyTestUtils.h"
#include "../../hero/NewHorizonsHeroRulesFixture.h"
#include "../../../lib/battle/BattleInfo.h"
#include "../../../lib/battle/SideInBattle.h"

namespace historicalBloodrageFixture
{
/// The old Bloodrage codecs precede modern Hero, spell and combat-policy captures.
/// Preserve Bloodrage definitions and selected receipts, with a coherent empty
/// Hero development context and the existing unweighted legacy offer policy.
inline void captureContext(CMap & map)
{
	auto perks = historicalFactionPerkRules(
		map.getSettings().getValue(EGameSettings::HEROES_NEW_HORIZONS_PERKS));
	for(auto & perk : perks["skills"]["new-horizons:command"]["perks"].Vector())
		if(perk["id"].String() == "new-horizons:command.crisisCommand")
			perk["effect"]["status"].String() = "planned";
	map.overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS_PERKS, perks);
	map.overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS, JsonNode());
	captureLegacyPerkOfferPolicy(map);
	map.overrideGameSetting(EGameSettings::COMBAT_HERO_COMMANDS, JsonNode());
	map.overrideGameSetting(EGameSettings::MAGIC_NEW_HORIZONS, JsonNode());
	map.overrideGameSetting(EGameSettings::COMBAT_NEW_HORIZONS_FINAL_LUCK, JsonNode(false));
	map.overrideGameSetting(EGameSettings::COMBAT_MORALE_EXTRA_DAMAGE_PERCENT, JsonNode(100));
	isolateHistoricalAdventurePolicies(map);
}

/// The original counter, cap and threshold formats predate both Army Value and
/// Leadership composition. Verify the live guard before modeling their absence.
inline void capturePreArmyValueSnapshot(BattleInfo & battle)
{
	for(const auto side : {BattleSide::ATTACKER, BattleSide::DEFENDER})
	{
		auto & state = battle.getSide(side);
		ASSERT_TRUE(state.leadershipComposition.captured);
		EXPECT_THROW(state.leadershipComposition.validateSerialization(false), std::runtime_error);
		state.leadershipComposition = {};
		EXPECT_FALSE(state.leadershipComposition.captured);
		state.initialArmyValue.reset();
		state.initialArmyIsWandering = false;
	}
}
}
