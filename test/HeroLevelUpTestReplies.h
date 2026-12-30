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

#include "../lib/CPlayerState.h"
#include "../lib/entities/hero/NewHorizonsFourOfferProgression.h"
#include "../lib/entities/hero/NewHorizonsPerkRules.h"
#include "../lib/gameState/CGameState.h"
#include "../lib/mapObjects/CGHeroInstance.h"
#include "../lib/networkPacks/PacksForClient.h"
#include "../lib/networkPacks/PacksForServer.h"
#include "../server/CGameHandler.h"
#include "../server/queries/CQuery.h"
#include "../server/queries/HeroLevelUpOffer.h"
#include "../server/queries/QueriesProcessor.h"

#include <algorithm>
#include <cstdint>
#include <memory>
#include <optional>

/// A copy of the choice a hero has open: `hlu` is the pack that offers a level's cards.
struct OpenHeroChoice
{
	QueryID queryID;
	HeroChoiceKind kind = HeroChoiceKind::ADVANCEMENT;
	const CGHeroInstance * hero = nullptr;
	HeroLevelUp hlu;
};

inline std::shared_ptr<OpenHeroChoice> openChoice(const CGHeroInstance * hero)
{
	if(!hero || !hero->getChoices().current)
		return nullptr;
	const auto & current = *hero->getChoices().current;
	return std::make_shared<OpenHeroChoice>(OpenHeroChoice{current.id, current.kind, hero, newHorizonsLevelUp::currentOffer(*hero)});
}

/// The first open choice among the player's heroes.
inline std::shared_ptr<OpenHeroChoice> openChoice(const CGameHandler & handler, PlayerColor player)
{
	for(const auto * hero : handler.gameState().getPlayerState(player)->getHeroes())
		if(auto choice = openChoice(hero))
			return choice;
	return nullptr;
}

/// The same, when it is the Skill or perk of a level.
inline std::shared_ptr<OpenHeroChoice> openLevelUp(const CGameHandler & handler, PlayerColor player)
{
	auto choice = openChoice(handler, player);
	const bool level = choice && (choice->kind == HeroChoiceKind::ADVANCEMENT || choice->kind == HeroChoiceKind::REQUIRED_PERK);
	return level ? choice : nullptr;
}

/// Whether a query or a choice waits for the player.
inline bool hasOpenQuestion(const CGameHandler & handler, PlayerColor player)
{
	return handler.queries->topQuery(player) || openChoice(handler, player);
}

/// Gives the hero an authored offer for its present level, as if the server had opened it.
inline std::shared_ptr<OpenHeroChoice> presentOffer(CGameHandler & handler, const CGHeroInstance * hero, const HeroLevelUp & offer)
{
	HeroChoice choice;
	choice.id = ++handler.QID;
	choice.kind = offer.skills.empty() && !offer.perks.empty() ? HeroChoiceKind::REQUIRED_PERK : HeroChoiceKind::ADVANCEMENT;
	choice.gained.level = static_cast<int32_t>(hero->level);
	choice.gained.primary = offer.primskill;
	choice.gained.gains = offer.primaryGains;
	choice.skills = offer.skills;
	choice.perks = offer.perks;
	choice.perkOfferSeed = offer.perkOfferSeed;
	choice.fourOffers = offer.fourOffers;
	choice.rerollAvailable = offer.optionalRerollAvailable;
	const_cast<CGHeroInstance *>(hero)->accessChoices().current = std::move(choice);
	return openChoice(hero);
}

inline HeroChoiceReply choiceReply(const OpenHeroChoice & choice, std::optional<int32_t> option)
{
	HeroChoiceReply reply;
	reply.player = choice.hero->getOwner();
	reply.hero = choice.hero->id;
	reply.id = choice.queryID;
	reply.option = option;
	return reply;
}

/// Answers through the server's validated command.
inline bool answerChoice(CGameHandler & handler, const std::shared_ptr<OpenHeroChoice> & choice, int32_t option)
{
	return choice && handler.heroChoiceReply(choiceReply(*choice, option));
}

/// Takes the first champion class when the hero is asked for one, for tests about something else.
inline void answerChampionClass(CGameHandler & handler, const CGHeroInstance * hero)
{
	const auto choice = openChoice(hero);
	if(choice && choice->kind == HeroChoiceKind::CHAMPION_CLASS && !answerChoice(handler, choice, 0))
		throw std::runtime_error("The champion class was not accepted");
}

/// Fixtures that only need to clear a hero level-up must answer with a reply
/// the authority accepts. Under four-offer progression reply 0 is the upgrade
/// slot, which is empty whenever no owned Skill can advance (for example a
/// Basic Skill still waiting for its perk tier); the legal replies are then the
/// new-Skill slot and the perk cards. This returns the first legal reply that
/// is not Prodigy, so a fixed experience grant keeps its authored level count.
/// Older rules keep the historical first-card reply.
inline std::optional<int32_t> ordinaryLevelUpReply(const OpenHeroChoice & choice, const CGameState & state)
{
	const auto * hero = choice.hero;
	const bool level = choice.kind == HeroChoiceKind::ADVANCEMENT || choice.kind == HeroChoiceKind::REQUIRED_PERK;
	if(!level || !newHorizonsHeroes::usesFourOfferProgression(hero->getPerkState().getRules()))
		return 0;
	const auto legal = newHorizonsHeroes::legalFourOfferReplies(choice.hlu.fourOffers,
		hero->getPerkState(), newHorizonsHeroes::fourOfferCandidates(state, *hero));
	if(legal.empty())
		return 0; // An empty held offer is acknowledged with 0.
	const auto ordinary = std::find_if(legal.begin(), legal.end(), [&](int32_t candidate)
	{
		const auto selected = newHorizonsHeroes::fourOfferSelection(choice.hlu.fourOffers, hero->getPerkState(), candidate);
		return selected && (!selected->perk || selected->perk->selection.perkId != "new-horizons:learning.prodigy");
	});
	if(ordinary == legal.end())
		return std::nullopt;
	return *ordinary;
}

/// Answers a level-up choice of the player with ordinaryLevelUpReply.
inline bool answerOrdinaryLevelUp(CGameHandler & handler, PlayerColor player)
{
	const auto choice = openLevelUp(handler, player);
	const auto reply = choice ? ordinaryLevelUpReply(*choice, handler.gameState()) : std::nullopt;
	return reply && answerChoice(handler, choice, *reply);
}

/// Whether the server would take this option now.
inline bool isValidReply(const CGameHandler & handler, const OpenHeroChoice & choice, int32_t option)
{
	return choice.hero->getChoices().isCurrent(choice.queryID)
		&& newHorizonsLevelUp::isValidOption(handler, *choice.hero, option);
}
