/*
 * HeroLevelUpTestReplies.h, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#pragma once

#include "../lib/entities/hero/NewHorizonsFourOfferProgression.h"
#include "../lib/entities/hero/NewHorizonsPerkRules.h"
#include "../lib/gameState/CGameState.h"
#include "../lib/mapObjects/CGHeroInstance.h"
#include "../server/CGameHandler.h"
#include "../server/queries/MapQueries.h"

#include <algorithm>
#include <cstdint>
#include <optional>

/// Fixtures that only need to clear a hero level-up must answer with a reply
/// the authority accepts. Under four-offer progression reply 0 is the upgrade
/// slot, which is empty whenever no owned Skill can advance (for example a
/// Basic Skill still waiting for its perk tier); the legal replies are then the
/// new-Skill slot and the perk cards. This returns the first legal reply that
/// is not Prodigy, so a fixed experience grant keeps its authored level count.
/// Older rules keep the historical first-card reply.
inline std::optional<int32_t> ordinaryLevelUpReply(const CHeroLevelUpDialogQuery & query, const CGameState & state)
{
	const auto * hero = state.getHero(query.hlu.heroId);
	if(!hero || !newHorizonsHeroes::usesFourOfferProgression(hero->getPerkState().getRules()))
		return 0;
	const auto legal = newHorizonsHeroes::legalFourOfferReplies(query.hlu.fourOffers,
		hero->getPerkState(), newHorizonsHeroes::fourOfferCandidates(state, *hero));
	if(legal.empty())
		return 0; // An empty held offer is acknowledged with 0.
	const auto ordinary = std::find_if(legal.begin(), legal.end(), [&](int32_t candidate)
	{
		const auto choice = newHorizonsHeroes::fourOfferSelection(query.hlu.fourOffers, hero->getPerkState(), candidate);
		return choice && (!choice->perk || choice->perk->selection.perkId != "new-horizons:learning.prodigy");
	});
	if(ordinary == legal.end())
		return std::nullopt;
	return *ordinary;
}

/// Answers a top query that must be a hero level-up with ordinaryLevelUpReply.
inline bool answerOrdinaryLevelUp(CGameHandler & handler, const QueryPtr & query, const CGameState & state,
	PlayerColor player)
{
	const auto levelUp = std::dynamic_pointer_cast<CHeroLevelUpDialogQuery>(query);
	const auto reply = levelUp ? ordinaryLevelUpReply(*levelUp, state) : std::nullopt;
	return reply && handler.queryReply(query->queryID, *reply, player);
}
