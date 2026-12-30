/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "CGameHandler.h"
#include "queries/CQuery.h"
#include "queries/HeroLevelUpOffer.h"
#include "queries/QueriesProcessor.h"
#include "../lib/CPlayerState.h"
#include "../lib/ScopeGuard.h"
#include "../lib/battle/BattleInfo.h"
#include "../lib/callback/GameRandomizer.h"
#include "../lib/entities/hero/NewHorizonsFourOfferProgression.h"
#include "../lib/entities/hero/SkillChoiceEligibility.h"
#include "../lib/gameState/CGameState.h"
#include "../lib/mapObjects/CGHeroInstance.h"
#include "../lib/mapObjects/NewHorizonsLevelUpOffer.h"
#include "../lib/mapObjects/army/CCommanderInstance.h"
#include "../lib/networkPacks/PacksForClient.h"
#include "../lib/networkPacks/PacksForServer.h"

// A level's attributes are applied when it is gained. Its choice waits on the hero
// (HeroChoiceQueue) and is made with HeroChoiceReply. No query is ever opened for it,
// so it neither blocks a command nor is blocked by one.

namespace
{
HeroChoiceUpdate choiceUpdate(const CGHeroInstance * hero, HeroChoiceUpdate::Action action)
{
	HeroChoiceUpdate update;
	update.hero = hero->id;
	update.action = action;
	if(hero->getChoices().current)
		update.id = hero->getChoices().current->id;
	return update;
}
}

bool CGameHandler::isAskedForHeroChoices(const CGHeroInstance * hero) const
{
	return hero->getOwner().isValidPlayer() && gameState().getPlayerState(hero->getOwner());
}

bool CGameHandler::isFighting(PlayerColor player) const
{
	for(const auto & query : queries->allQueries())
	{
		const auto type = query->getType();
		if((type == QueryType::Battle || type == QueryType::BattleDialog || type == QueryType::NecromancyChoice)
			&& vstd::contains(query->players, player))
			return true;
	}
	return gameState().getBattle(player) != nullptr;
}

bool CGameHandler::openNextHeroChoice(const CGHeroInstance * hero)
{
	if(hero->getChoices().current)
		return true;
	if(hero->hasPendingCommandLevelEvent())
	{
		HeroCommandProgression event;
		event.hero = hero->id;
		event.level = hero->openedLevel();
		event.authorityRank = hero->getPerkSkillRank("new-horizons:authority");
		sendAndApply(event);
	}
	const bool asked = isAskedForHeroChoices(hero);
	if(openRequiredPerk(hero, asked))
		return true;
	if(!asked)
	{
		if(!hero->gainsLevel() && hero->getCommander() && hero->getCommander()->gainsLevel())
			levelUpCommander(hero->getCommander());
		return false;
	}
	const auto enhancement = newHorizonsHeroes::prepareCommandEnhancementOffer(hero->id, hero->getOwner(),
		hero->getCommandState(), hero->getArmyCommandRules());
	const auto command = hero->getArmyCommand();
	if(enhancement && command && enhancement->milestone <= command->effective())
	{
		HeroCommandEnhancementDialog dialog;
		dialog.offer = *enhancement;
		dialog.queryID = ++QID;
		sendAndApply(dialog);
		return true;
	}
	if(hero->canChooseChampionClass())
	{
		HeroChampionClassDialog dialog;
		dialog.hero = hero->id;
		dialog.queryID = ++QID;
		sendAndApply(dialog);
		return true;
	}
	if(openHeroMastery(hero))
		return true;
	if(!hero->getChoices().levels.empty())
	{
		auto offer = newHorizonsLevelUp::prepareWaitingLevel(*this, hero, hero->getChoices().levels.front());
		offer.queryID = ++QID;
		sendAndApply(offer);
		return true;
	}
	if(!hero->gainsLevel() && hero->getCommander() && hero->getCommander()->gainsLevel())
		levelUpCommander(hero->getCommander());
	return hero->getChoices().current.has_value();
}

bool CGameHandler::openRequiredPerk(const CGHeroInstance * hero, bool asked)
{
	const auto & state = hero->getPerkState();
	const auto open = [&](const std::vector<newHorizonsHeroes::PerkOfferCandidate> & perks, bool perkOnly)
	{
		HeroLevelUp offer;
		offer.player = hero->getOwner();
		offer.heroId = hero->id;
		offer.perks = perks;
		offer.reachedLevel = hero->openedLevel();
		offer.perkOnly = perkOnly;
		offer.queryID = ++QID;
		sendAndApply(offer);
	};
	while(!hero->getChoices().owedPerks.empty())
	{
		const auto tier = hero->getChoices().owedPerks.front();
		auto update = choiceUpdate(hero, HeroChoiceUpdate::Action::OWED_PERKS);
		update.owedPerks.assign(hero->getChoices().owedPerks.begin() + 1, hero->getChoices().owedPerks.end());
		sendAndApply(update);
		if(state.hasPerkForTier(tier.skillId, tier.rank) || hero->getPerkSkillRank(tier.skillId) < tier.rank)
			continue;
		const auto candidates = state.candidatesForSkillTier(tier.skillId, tier.rank);
		if(candidates.empty())
			continue;
		if(asked)
		{
			open(candidates, false);
			return true;
		}
		levelUpHero(hero, candidates, 0, 0);
	}
	if(!newHorizonsHeroes::usesUnifiedSkillProgression(state.getRules()))
		return false;
	for(size_t count = 0; count < newHorizonsHeroes::PERK_MAX_SKILL_COUNT * newHorizonsHeroes::PERK_MAX_PERKS_PER_SKILL; ++count)
	{
		const auto perks = state.nextRequiredPerkOffer([hero](const std::string & skill) { return hero->getPerkSkillRank(skill); });
		if(perks.empty())
			return false;
		if(asked)
		{
			open(perks, true);
			return true;
		}
		// Nobody to ask: the stable order of the captured registry decides, without a random draw.
		levelUpHero(hero, perks, 0, 0);
	}
	throw std::runtime_error("Mandatory perk completion exceeded the captured registry");
}

bool CGameHandler::openHeroMastery(const CGHeroInstance * hero)
{
	if(const auto offer = hero->prepareMasteryOffer())
	{
		if(hero->getSecSkillLevel(offer->skill) != MasteryLevel::EXPERT)
			return false;
		HeroMasteryOffer pack;
		pack.offer = *offer;
		sendAndApply(pack);
	}
	const auto & pending = hero->getMasteryState().pending;
	if(!pending || hero->getSecSkillLevel(pending->skill) != MasteryLevel::EXPERT)
		return false;
	HeroMasteryDialog dialog;
	dialog.offer = *pending;
	dialog.queryID = ++QID;
	sendAndApply(dialog);
	return true;
}

void CGameHandler::withdrawHeroChoice(const CGHeroInstance * hero)
{
	auto update = choiceUpdate(hero, HeroChoiceUpdate::Action::RESOLVED);
	sendAndApply(update);
	sendQueryResolved(update.id);
}

void CGameHandler::refreshHeroChoice(const CGHeroInstance * hero)
{
	const auto & current = hero->getChoices().current;
	if(!current)
		return;
	const auto & state = hero->getPerkState();
	auto offer = newHorizonsLevelUp::currentOffer(*hero);
	switch(current->kind)
	{
	case HeroChoiceKind::MASTERY:
		if(const auto & pending = hero->getMasteryState().pending; !pending || hero->getSecSkillLevel(pending->skill) != MasteryLevel::EXPERT)
			withdrawHeroChoice(hero);
		return;
	case HeroChoiceKind::COMMAND_ENHANCEMENT:
	case HeroChoiceKind::CHAMPION_CLASS:
		if(!newHorizonsLevelUp::isValidOption(*this, *hero, 0))
			withdrawHeroChoice(hero);
		return;
	case HeroChoiceKind::COMMANDER:
		return;
	case HeroChoiceKind::REQUIRED_PERK:
		if(!offer.perkOnly)
			return;
		offer.perks = state.nextRequiredPerkOffer([hero](const std::string & skill) { return hero->getPerkSkillRank(skill); });
		if(offer.perks.empty())
		{
			withdrawHeroChoice(hero);
			return;
		}
		break;
	case HeroChoiceKind::ADVANCEMENT:
	{
		const auto redraw = [&]()
		{
			randomizer->withHeroOfferSeed(hero, offer.offerSeed, [&]() { newHorizonsLevelUp::prepareChoices(*this, hero, offer); });
		};
		if(newHorizonsHeroes::usesFourOfferProgression(state.getRules()))
		{
			// The four draws stay as long as one of them can still be taken.
			if(offer.fourOffers.empty() || !newHorizonsHeroes::legalFourOfferReplies(offer.fourOffers, state,
				newHorizonsHeroes::fourOfferCandidates(gameInfo(), *hero)).empty())
				return;
			redraw();
		}
		else
		{
			std::erase_if(offer.skills, [&](SecondarySkill skill)
				{ return !newHorizonsHeroes::isValidLevelUpSkillChoice(gameInfo(), hero, skill); });
			if(offer.skills.empty() && !current->skills.empty())
				redraw();
		}
		break;
	}
	}
	if(offer.skills == current->skills && offer.perks == current->perks && offer.fourOffers == current->fourOffers)
		return;
	offer.optionalRerollAvailable = offer.optionalRerollAvailable
		&& (!newHorizonsLevelUp::rerollCandidates(*this, *hero, offer, 0).empty()
			|| !newHorizonsLevelUp::rerollCandidates(*this, *hero, offer, 1).empty());
	offer.restoredOffer = true;
	offer.replacesQueryID = offer.queryID;
	offer.queryID = ++QID; // An answer to the earlier cards must not pick one of these.
	sendAndApply(offer);
}

bool CGameHandler::rerollHeroChoice(const CGHeroInstance * hero, size_t skillIndex)
{
	auto offer = newHorizonsLevelUp::currentOffer(*hero);
	offer.replacesQueryID = offer.queryID;
	const auto refuse = [&]()
	{
		// Shows the held cards again, so that the window that asked can go on.
		if(hero->getChoices().current->kind == HeroChoiceKind::ADVANCEMENT
			&& newHorizonsHeroes::quickStudyRerollInterval(hero->getPerkState().getRules()))
		{
			offer.optionalRerollAvailable = newHorizonsLevelUp::canReroll(*this, *hero);
			sendAndApply(offer);
		}
		return false;
	};
	if(!newHorizonsLevelUp::canReroll(*this, *hero))
		return refuse();
	const bool four = newHorizonsHeroes::usesFourOfferProgression(hero->getPerkState().getRules());
	const auto candidates = newHorizonsLevelUp::rerollCandidates(*this, *hero, offer, skillIndex);
	if(skillIndex >= (four ? offer.fourOffers.skills.size() : offer.skills.size()) || candidates.empty())
		return refuse();
	SecondarySkill skill;
	// Another number than the offer's own, or the reroll would repeat its first draw.
	static constexpr int32_t REROLL_STREAM = 0x2545F491;
	randomizer->withHeroOfferSeed(hero, offer.offerSeed ^ REROLL_STREAM, [&]()
		{ skill = randomizer->rollSecondarySkillForLevelup(hero, candidates); });
	if(four)
	{
		offer.fourOffers.skills[skillIndex] = skill;
		offer.fourOffers.targetRanks[skillIndex] = hero->getSecSkillLevel(skill) + 1;
	}
	else
		offer.skills[skillIndex] = skill;
	offer.optionalRerollAvailable = false;
	offer.queryID = ++QID;
	sendAndApply(offer);
	return true;
}

bool CGameHandler::heroChoiceReply(const HeroChoiceReply & reply)
{
	const auto * hero = gameInfo().getHero(reply.hero);
	if(!hero || !reply.player.isValidPlayer() || hero->getOwner() != reply.player)
	{
		complain("A hero's choice belongs to another player!");
		return false;
	}
	if(!hero->getChoices().isCurrent(reply.id))
	{
		complain("This is not the hero's current choice!");
		return false;
	}
	if(!reply.option)
	{
		if(hero->getChoices().current->kind == HeroChoiceKind::CHAMPION_CLASS)
		{
			complain("The champion class cannot be put off!");
			return false;
		}
		if(!hero->getChoices().current->postponed)
		{
			auto update = choiceUpdate(hero, HeroChoiceUpdate::Action::POSTPONED);
			sendAndApply(update);
		}
		return true;
	}
	if(*reply.option <= newHorizonsLevelUp::REROLL_REPLY)
		return rerollHeroChoice(hero, static_cast<size_t>(static_cast<int64_t>(newHorizonsLevelUp::REROLL_REPLY) - *reply.option));
	if(!newHorizonsLevelUp::isValidOption(*this, *hero, *reply.option))
	{
		complain("Invalid hero choice!");
		return false;
	}
	if(isFighting(reply.player))
	{
		// The battle keeps the hero it started with. The answer is part of the hero's saved
		// state: loading, or fighting the battle again, cannot lose it.
		auto update = choiceUpdate(hero, HeroChoiceUpdate::Action::ANSWERED);
		update.answer = HeroChoiceAnswer{reply.player, *reply.option};
		sendAndApply(update);
		return true;
	}
	applyHeroChoice(hero, *reply.option);
	return true;
}

void CGameHandler::applyHeroChoice(const CGHeroInstance * hero, int32_t option)
{
	const auto choice = hero->getChoices().current.value();
	{
		decidingHeroes.insert(hero->id);
		const auto restore = vstd::makeScopeGuard([&]() { decidingHeroes.erase(hero->id); });
		switch(choice.kind)
		{
		case HeroChoiceKind::ADVANCEMENT:
		case HeroChoiceKind::REQUIRED_PERK:
			if(newHorizonsHeroes::usesFourOfferProgression(hero->getPerkState().getRules()))
				newHorizonsLevelUp::applyFourOfferChoice(*this, hero, choice.fourOffers, option);
			else if(static_cast<size_t>(option) < choice.skills.size())
				levelUpHero(hero, choice.skills[option]);
			else if(!choice.perks.empty())
				levelUpHero(hero, choice.perks, static_cast<size_t>(option) - choice.skills.size(), choice.perkOfferSeed);
			break;
		case HeroChoiceKind::MASTERY:
		{
			HeroMasteryChosen chosen;
			chosen.hero = hero->id;
			chosen.sequence = hero->getMasteryState().pending.value().sequence;
			chosen.choice = option;
			sendAndApply(chosen);
			break;
		}
		case HeroChoiceKind::COMMAND_ENHANCEMENT:
		{
			HeroCommandEnhancementChosen chosen;
			chosen.offer = newHorizonsHeroes::prepareCommandEnhancementOffer(hero->id, hero->getOwner(),
				hero->getCommandState(), hero->getArmyCommandRules()).value();
			chosen.choice = option;
			sendAndApply(chosen);
			break;
		}
		case HeroChoiceKind::CHAMPION_CLASS:
		{
			HeroChampionClassChosen chosen;
			chosen.hero = hero->id;
			chosen.championClass = hero->getChampionClassRules()->classes.at(option).id;
			sendAndApply(chosen);
			break;
		}
		case HeroChoiceKind::COMMANDER:
			levelUpCommander(hero->getCommander(), static_cast<int>(choice.commanderSkills.at(option)));
			break;
		}
		// The changed hero comes first: a closed window never shows the state before the choice.
		withdrawHeroChoice(hero);
	}
	expGiven(hero);
}

void CGameHandler::resumeHeroProgression(PlayerColor player)
{
	if(!player.isValidPlayer() || queries->topQuery(player))
		return;
	const auto * state = gameInfo().getPlayerState(player);
	if(!state || (state->isHuman() && !uiReadyForDialogs.contains(player)))
		return;
	// A battle another participant has not accepted yet has not applied its results.
	// Its query resumes every participant once it has left the last stack.
	if(isFighting(player))
		return;
	const auto heroes = state->getHeroes();
	for(const auto * hero : heroes)
	{
		const auto & current = hero->getChoices().current;
		if(current && !current->id.hasValue())
			adoptHeroChoices(hero); // From an earlier scenario.
		if(current && current->answer)
		{
			const auto answer = *current->answer;
			if(answer.player == player && newHorizonsLevelUp::isValidOption(*this, *hero, answer.option))
				applyHeroChoice(hero, answer.option);
			else
			{
				auto update = choiceUpdate(hero, HeroChoiceUpdate::Action::ANSWERED);
				sendAndApply(update);
			}
		}
		if(!current || hero->gainsLevel())
			expGiven(hero);
	}
}

void CGameHandler::releaseHeroChoices(const CGHeroInstance * hero)
{
	// The choices stay with the hero. Only the player who could make them forgets the request.
	if(hero && hero->getChoices().current && hero->getChoices().current->id.hasValue())
		sendQueryResolved(hero->getChoices().current->id);
}

void CGameHandler::adoptHeroChoices(const CGHeroInstance * hero)
{
	if(!hero || !isAskedForHeroChoices(hero))
		return;
	if(!hero->getChoices().current)
	{
		openNextHeroChoice(hero);
		return;
	}
	if(hero->getChoices().current->kind == HeroChoiceKind::MASTERY)
		if(const auto offer = hero->prepareMasteryOffer())
		{
			HeroMasteryOffer pack; // The same options for the hero's new identity.
			pack.offer = *offer;
			sendAndApply(pack);
		}
	auto update = choiceUpdate(hero, HeroChoiceUpdate::Action::RENUMBERED);
	update.id = ++QID;
	sendAndApply(update);
}

void CGameHandler::adoptSavedHeroProgression(const std::map<ObjectInstanceID, HeroLevelUp> & saved)
{
	for(const auto & [id, savedOffer] : saved)
	{
		auto * hero = gs->getHero(id);
		if(!hero || savedOffer.heroId != id
			|| !newHorizonsHeroes::usesPersistentHeroProgression(hero->getPerkState().getRules()))
			throw std::runtime_error("Saved hero progression has no matching hero");
		auto offer = savedOffer;
		offer.queryID = ++QID;
		offer.replacesQueryID = QueryID::NONE;
		// The format had no offer number. A reroll needs one that every load of this save repeats.
		offer.offerSeed = id.getNum() * 7919 + offer.reachedLevel;
		newHorizonsHeroes::applyLevelUpOffer(hero, offer);
	}
}
