/*
 * HeroLevelUpOffer.cpp, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#include "StdInc.h"
#include "HeroLevelUpOffer.h"

#include "../CGameHandler.h"
#include "../../lib/GameLibrary.h"
#include "../../lib/CSkillHandler.h"
#include "../../lib/callback/GameRandomizer.h"
#include "../../lib/callback/IGameInfoCallback.h"
#include "../../lib/entities/hero/NewHorizonsFourOfferProgression.h"
#include "../../lib/entities/hero/SkillChoiceEligibility.h"
#include "../../lib/gameState/CGameState.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/networkPacks/PacksForClient.h"

namespace
{
/// The held cards still belong to this hero and its captured rules.
bool hasValidOffer(const CGHeroInstance & hero, const HeroChoice & choice)
{
	using namespace newHorizonsHeroes;
	const auto & state = hero.getPerkState();
	if(!usesPersistentHeroProgression(state.getRules()))
		return true;
	if(usesFourOfferProgression(state.getRules()))
	{
		validateFourOfferSnapshot(choice.fourOffers, state);
		return choice.kind == HeroChoiceKind::ADVANCEMENT;
	}
	if(choice.kind == HeroChoiceKind::ADVANCEMENT)
		return choice.perks.empty();
	return !choice.perks.empty() && choice.perks == state.nextRequiredPerkOffer([&hero](const std::string & skill)
		{ return hero.getPerkSkillRank(skill); });
}

bool isValidAdvancement(const CGameHandler & handler, const CGHeroInstance & hero, const HeroChoice & choice, int32_t option)
{
	using namespace newHorizonsHeroes;
	if(choice.gained.level != hero.openedLevel() || option < 0 || !hasValidOffer(hero, choice))
		return false;
	if(usesFourOfferProgression(hero.getPerkState().getRules()))
	{
		const auto legal = legalFourOfferReplies(choice.fourOffers, hero.getPerkState(),
			fourOfferCandidates(handler.gameState(), hero));
		return legal.empty() ? option == 0 : vstd::contains(legal, option);
	}
	const size_t cards = choice.skills.size() + choice.perks.size();
	if(cards == 0)
		return option == 0;
	const auto card = static_cast<size_t>(option);
	if(card >= cards)
		return false;
	if(card < choice.skills.size())
		return isValidLevelUpSkillChoice(handler.gameState(), &hero, choice.skills[card]);
	auto validated = hero.getPerkState();
	validated.acceptOffer(choice.perks, card - choice.skills.size(), [&hero](const std::string & skill)
		{ return hero.getPerkSkillRank(skill); }, choice.perkOfferSeed, hero.getPerkOfferWeightContext());
	return true;
}
}

bool newHorizonsLevelUp::isValidOption(const CGameHandler & handler, const CGHeroInstance & hero, int32_t option)
{
	const auto & current = hero.getChoices().current;
	if(!current)
		return false;
	try
	{
		switch(current->kind)
		{
		case HeroChoiceKind::ADVANCEMENT:
		case HeroChoiceKind::REQUIRED_PERK:
			return isValidAdvancement(handler, hero, *current, option);
		case HeroChoiceKind::MASTERY:
		{
			const auto & state = hero.getMasteryState();
			return state.pending && newHorizonsHeroes::validateMasteryReply(*state.pending, hero.id, hero.getOwner(),
				state.pending->sequence, static_cast<uint32_t>(hero.openedLevel()), hero.getSecSkillLevel(state.pending->skill),
				state.hasChoice(state.pending->skill), option) == newHorizonsHeroes::MasteryReplyError::NONE;
		}
		case HeroChoiceKind::COMMAND_ENHANCEMENT:
		{
			const auto offer = newHorizonsHeroes::prepareCommandEnhancementOffer(hero.id, hero.getOwner(),
				hero.getCommandState(), hero.getArmyCommandRules());
			const auto command = hero.getArmyCommand();
			return offer && command && newHorizonsHeroes::validCommandEnhancementReply(*offer, hero.id, hero.getOwner(),
				offer->milestone, option, hero.getCommandState(), hero.getArmyCommandRules(), command->effective());
		}
		case HeroChoiceKind::CHAMPION_CLASS:
			return hero.canChooseChampionClass() && option >= 0
				&& static_cast<size_t>(option) < hero.getChampionClassRules()->classes.size();
		case HeroChoiceKind::COMMANDER:
			return hero.getCommander() && option >= 0 && static_cast<size_t>(option) < current->commanderSkills.size();
		default:
			return false;
		}
	}
	catch(const std::exception & error)
	{
		logGlobal->warn("Hero %s: refused choice %d: %s", hero.getNameTextID(), option, error.what());
		return false;
	}
}

std::set<SecondarySkill> newHorizonsLevelUp::rerollCandidates(const CGameHandler & handler, const CGHeroInstance & hero,
	const HeroLevelUp & offer, size_t skillIndex)
{
	if(!newHorizonsHeroes::usesFourOfferProgression(hero.getPerkState().getRules()))
		return offer.skills.empty() ? std::set<SecondarySkill>{}
			: newHorizonsHeroes::connoisseurSkillCandidates(handler.gameState(), hero, offer.skills);
	std::set<SecondarySkill> result;
	if(skillIndex < offer.fourOffers.skills.size())
		for(const auto & candidate : newHorizonsHeroes::fourOfferRerollCandidates(offer.fourOffers,
			newHorizonsHeroes::fourOfferCandidates(handler.gameState(), hero), skillIndex))
			result.insert(candidate.skill);
	return result;
}

bool newHorizonsLevelUp::mayExchangeOffer(const CGHeroInstance & hero)
{
	return hero.hasActivePerk("new-horizons:learning", "new-horizons:learning.connoisseur")
		|| hero.hasBonusOfType(BonusType::LEVEL_OFFER_SWAP);
}

bool newHorizonsLevelUp::canReroll(const CGameHandler & handler, const CGHeroInstance & hero)
{
	const auto & current = hero.getChoices().current;
	if(!current || current->kind != HeroChoiceKind::ADVANCEMENT || !current->rerollAvailable || current->answer
		|| !newHorizonsHeroes::quickStudyRerollInterval(hero.getPerkState().getRules())
		|| !mayExchangeOffer(hero))
		return false;
	const auto offer = currentOffer(hero);
	return !rerollCandidates(handler, hero, offer, 0).empty() || !rerollCandidates(handler, hero, offer, 1).empty();
}

HeroLevelUp newHorizonsLevelUp::currentOffer(const CGHeroInstance & hero)
{
	const auto & current = hero.getChoices().current.value();
	HeroLevelUp offer;
	offer.queryID = current.id;
	offer.player = hero.getOwner();
	offer.heroId = hero.id;
	offer.primskill = current.gained.primary;
	offer.primaryGains = current.gained.gains;
	offer.offerSeed = current.gained.offerSeed;
	offer.reachedLevel = current.gained.level;
	offer.skills = current.skills;
	offer.perks = current.perks;
	offer.perkOfferSeed = current.perkOfferSeed;
	offer.fourOffers = current.fourOffers;
	offer.optionalRerollAvailable = current.rerollAvailable;
	offer.perkOnly = current.kind == HeroChoiceKind::REQUIRED_PERK
		&& newHorizonsHeroes::usesUnifiedSkillProgression(hero.getPerkState().getRules());
	return offer;
}

void newHorizonsLevelUp::prepareChoices(CGameHandler & handler, const CGHeroInstance * hero, HeroLevelUp & hlu)
{
	if(newHorizonsHeroes::usesFourOfferProgression(hero->getPerkState().getRules()))
	{
		hlu.fourOffers = handler.randomizer->rollFourOfferProgression(hero);
		return;
	}
	hlu.skills = handler.randomizer->rollSecondarySkills(hero);
	if(!newHorizonsHeroes::usesPerkRules(hero->getPerkState().getRules()))
		return;

	const auto & perkState = hero->getPerkState();
	std::erase_if(hlu.skills, [hero, &perkState](SecondarySkill skill)
	{
		const auto * definition = LIBRARY->skillh->getById(skill);
		return !definition || !perkState.canAdvanceSkillNormally(definition->getJsonKey(),
			hero->getSecSkillLevel(skill));
	});
	const size_t maxSkillChoices = static_cast<size_t>(perkState.getRules()["maxSkillChoices"].Integer());
	if(hlu.skills.size() > maxSkillChoices)
		hlu.skills.resize(maxSkillChoices);
	// In the unified progression system, level-up offers only secondary skills.
	// Perks are selected in the follow-up modal for the newly acquired rank.
	hlu.perks.clear();
	hlu.perkOfferSeed = 0;
}
