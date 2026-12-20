/*
 * MapQueries.cpp, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#include "StdInc.h"
#include "MapQueries.h"

#include "QueriesProcessor.h"
#include "../CGameHandler.h"
#include "../TurnTimerHandler.h"
#include "../../lib/GameLibrary.h"
#include "../../lib/CSkillHandler.h"
#include "../../lib/entities/hero/SkillChoiceEligibility.h"
#include "../../lib/entities/hero/NewHorizonsFourOfferProgression.h"
#include "../../lib/callback/IGameInfoCallback.h"
#include "../../lib/gameState/CGameState.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/mapObjects/MiscObjects.h"
#include "../../lib/networkPacks/PacksForServer.h"
#include "../../lib/CPlayerState.h"

#include "HeroLevelUpOffer.h"
#include "../../lib/callback/GameRandomizer.h"

CHeroLevelUpDialogQuery::CHeroLevelUpDialogQuery(CGameHandler * owner, const HeroLevelUp & Hlu,
	const CGHeroInstance * Hero, bool generatedLevelUp):
	CDialogQuery(owner, TYPE), hero(Hero)
{
	hlu = Hlu;
	addPlayer(hero->tempOwner);
	const auto & rules = hero->getPerkState().getRules();
	if(generatedLevelUp && newHorizonsHeroes::usesPerkRules(rules)
		&& !newHorizonsHeroes::usesPersistentHeroProgression(rules) && hasOptionalPolicy()
		&& !hlu.skills.empty() && hlu.perks.empty() && hlu.perkOfferSeed == 0
		&& !hlu.perkOnly && !hlu.restoredOffer && hlu.fourOffers.empty() && hlu.replacesQueryID == QueryID::NONE
		&& hlu.heroId == hero->id && hlu.player == hero->getOwner() && hlu.reachedLevel == hero->level + 1)
		issuedSkillCards = hlu.skills;
	if(newHorizonsHeroes::usesPersistentHeroProgression(hero->getPerkState().getRules()))
	{
		hlu.queryID = queryID;
		gh->rememberHeroProgressionOffer(hlu);
	}
}

bool CHeroLevelUpDialogQuery::blocksPack(const CPackForServer * pack) const
{
	if(!hero) return false;
	if(newHorizonsHeroes::usesPersistentHeroProgression(hero->getPerkState().getRules())
		&& dynamic_cast<const SaveGame *>(pack) && gh->gameState().currentBattles.empty())
	{
		for(const auto & query : owner->allQueries())
		{
			const auto * progression = dynamic_cast<const CHeroLevelUpDialogQuery *>(query.get());
			if(!progression || !newHorizonsHeroes::usesPersistentHeroProgression(progression->hero->getPerkState().getRules()))
				return true;
		}
		return false;
	}
	return CDialogQuery::blocksPack(pack);
}

bool CHeroLevelUpDialogQuery::hasOptionalPolicy() const
{
	if(!hero) return false;
	return newHorizonsHeroes::quickStudyRerollInterval(hero->getPerkState().getRules()).has_value();
}

bool CHeroLevelUpDialogQuery::canReroll() const
{
	if(!hero) return false;
	const auto interval = newHorizonsHeroes::quickStudyRerollInterval(hero->getPerkState().getRules());
	return prompted && !answer && hlu.optionalRerollAvailable && interval
		&& hlu.reachedLevel == hero->level && (!hlu.skills.empty() || !hlu.fourOffers.empty())
		&& hero->hasActivePerk("new-horizons:learning", "new-horizons:learning.connoisseur")
		&& (!rerollCandidates().empty()
			|| (newHorizonsHeroes::usesFourOfferProgression(hero->getPerkState().getRules()) && !rerollCandidates(1).empty()));
}

bool CHeroLevelUpDialogQuery::hasValidOffer() const
{
	if(hlu.perkOfferSeed < 0)
		return false;
	if(newHorizonsHeroes::usesFourOfferProgression(hero->getPerkState().getRules()))
	{
		if(!hlu.skills.empty() || !hlu.perks.empty() || hlu.perkOnly || hlu.perkOfferSeed != 0) return false;
		newHorizonsHeroes::validateFourOfferSnapshot(hlu.fourOffers, hero->getPerkState());
		return true;
	}
	for(auto skill : hlu.skills)
		if(!newHorizonsHeroes::isValidLevelUpSkillChoice(gh->gameInfo(), hero, skill))
			return false;
	if(newHorizonsHeroes::usesUnifiedSkillProgression(hero->getPerkState().getRules()))
	{
		if(!hlu.perkOnly) return hlu.perks.empty();
		return hlu.skills.empty() && !hlu.perks.empty()
			&& hlu.perks == hero->getPerkState().nextRequiredPerkOffer([this](const std::string & skill)
				{ return hero->getPerkSkillRank(skill); });
	}
	// The server prepared a skill-only transaction. A fresh lottery here
	// could invent perks which were never offered and reject a valid reply.
	if(issuedSkillCards)
		return !issuedSkillCards->empty() && hlu.skills == *issuedSkillCards
			&& hlu.perks.empty() && hlu.perkOfferSeed == 0 && hlu.fourOffers.empty()
			&& !hlu.perkOnly && !hlu.restoredOffer && hlu.replacesQueryID == QueryID::NONE
			&& hlu.heroId == hero->id && hlu.player == hero->getOwner() && hlu.queryID == queryID;
	return hlu.perks == hero->getPerkState().prepareOffer([this](const std::string & skill)
		{ return hero->getPerkSkillRank(skill); }, hlu.perkOfferSeed, perkWeightContext());
}

bool CHeroLevelUpDialogQuery::confirmCurrentOffer(PlayerColor player, QueryID requestedID) const
{
	if(!hero) return false;
	const auto * currentHero = gh->gameInfo().getHero(hlu.heroId);
	if(!currentHero || currentHero != hero || currentHero->getOwner() != player
		|| hlu.player != player || !vstd::contains(players, player)
		|| owner->topQuery(player).get() != this || requestedID != queryID
		|| hlu.queryID != queryID || queryID < 0 || !prompted || answer
		|| hlu.replacesQueryID != QueryID::NONE || hlu.reachedLevel != currentHero->level
		|| !hasOptionalPolicy())
		return false;
	try
	{
		if(!hasValidOffer())
			return false;
	}
	catch(const std::runtime_error &)
	{
		return false; // An invalid held offer cannot confirm a safe retry.
	}

	// Re-expose the held offer, not a newly generated pool or a spent reroll.
	// Equal query IDs distinguish this non-growing confirmation from replacement.
	auto confirmation = hlu;
	confirmation.replacesQueryID = queryID;
	confirmation.optionalRerollAvailable = canReroll();
	gh->sendAndApply(confirmation);
	return true;
}

std::set<SecondarySkill> CHeroLevelUpDialogQuery::rerollCandidates(size_t skillIndex) const
{
	if(!hero) return {};
	if(newHorizonsHeroes::usesFourOfferProgression(hero->getPerkState().getRules()))
	{
		std::set<SecondarySkill> result;
		for(const auto & candidate : newHorizonsHeroes::fourOfferRerollCandidates(hlu.fourOffers,
			newHorizonsHeroes::fourOfferCandidates(gh->gameInfo(), *hero), skillIndex))
			result.insert(candidate.skill);
		return result;
	}
	return newHorizonsHeroes::connoisseurSkillCandidates(gh->gameInfo(), *hero, hlu.skills);
}

bool CHeroLevelUpDialogQuery::requestReroll(PlayerColor player, size_t skillIndex)
{
	if(!hero) return false;
	if(!vstd::contains(players, player) || hero->getOwner() != player
		|| owner->topQuery(player).get() != this)
		return false;
	if(!canReroll())
	{
		confirmCurrentOffer(player, queryID);
		return false;
	}
	const bool four = newHorizonsHeroes::usesFourOfferProgression(hero->getPerkState().getRules());
	if(skillIndex >= (four ? hlu.fourOffers.skills.size() : hlu.skills.size()) || !hasValidOffer())
		return false;
	const auto candidates = rerollCandidates(skillIndex);
	// Rejection, including no legal alternative, is mutation- and RNG-free.
	if(candidates.empty())
		return false;
	auto replacement = hlu;
	const auto skill = gh->randomizer->rollSecondarySkillForLevelup(hero, candidates);
	if(four)
	{
		replacement.fourOffers.skills[skillIndex] = skill;
		replacement.fourOffers.targetRanks[skillIndex] = hero->getSecSkillLevel(skill) + 1;
	}
	else replacement.skills[skillIndex] = skill;
	replacement.optionalRerollAvailable = false;
	replacement.replacesQueryID = queryID;
	replacement.queryID = ++gh->QID;
	queryID = replacement.queryID;
	hlu = std::move(replacement);
	if(issuedSkillCards)
		*issuedSkillCards = hlu.skills;
	gh->sendAndApply(hlu);
	gh->rememberHeroProgressionOffer(hlu);
	hlu.replacesQueryID = QueryID::NONE;
	return true;
}

void newHorizonsLevelUp::validateNoPendingOptionalOffer(const CGameHandler & handler)
{
	for(const auto & query : handler.queries->allQueries())
	{
		const auto * levelUp = dynamic_cast<const CHeroLevelUpDialogQuery *>(query.get());
		const bool savedProgression = levelUp
			&& newHorizonsHeroes::usesPersistentHeroProgression(levelUp->hero->getPerkState().getRules());
		if(!handler.pendingHeroLevelUps.empty() && !savedProgression)
			throw std::runtime_error("Cannot save pending progression while another transient query is active");
		if(levelUp && levelUp->hasOptionalPolicy() && !savedProgression)
			throw std::runtime_error("Choose a level-up option before saving: optional offers are not persistent");
	}
	handler.validatePendingHeroProgression();
}

const newHorizonsHeroes::PerkState::OfferWeightContext & CHeroLevelUpDialogQuery::perkWeightContext() const
{
	auto current = hero->getPerkOfferWeightContext();
	const auto & normalization = hero->getPerkState().getRules()["perkOfferNormalization"];
	if(current.mode == cachedPerkWeightContext.mode
		&& current.referenceWeights == cachedPerkWeightContext.referenceWeights
		&& normalization == cachedPerkNormalization)
		current.normalizedWeights = cachedPerkWeightContext.normalizedWeights;
	cachedPerkWeightContext = std::move(current);
	cachedPerkNormalization = normalization;
	return cachedPerkWeightContext;
}

void CHeroLevelUpDialogQuery::refreshChoicesBeforePrompt()
{
	if(newHorizonsHeroes::usesFourOfferProgression(hero->getPerkState().getRules()))
	{
		if(!hasValidOffer()) throw std::runtime_error("Stale four-offer hero progression");
		hlu.optionalRerollAvailable = hlu.optionalRerollAvailable
			&& (!rerollCandidates(0).empty() || !rerollCandidates(1).empty());
		return; // Keep the original four draws; inspection never rerolls a group.
	}
	const auto invalidSkill = [this](SecondarySkill skill)
	{
		return !newHorizonsHeroes::isValidLevelUpSkillChoice(gh->gameInfo(), hero, skill);
	};
	std::erase_if(hlu.skills, invalidSkill);
	if(issuedSkillCards)
		std::erase_if(*issuedSkillCards, invalidSkill);

	if(newHorizonsHeroes::usesPerkRules(hero->getPerkState().getRules()))
	{
		if(newHorizonsHeroes::usesUnifiedSkillProgression(hero->getPerkState().getRules()) && hlu.perkOnly)
			hlu.perks = hero->getPerkState().nextRequiredPerkOffer([this](const std::string & skill)
				{ return hero->getPerkSkillRank(skill); });
		if(!hlu.skills.empty())
		{
			// Major System Rework Part VII: Primary level-up dialog offers ONLY skills.
			// Perks are never offered alongside skills.
			hlu.perks.clear();
		}
		// If hlu.skills is empty, hlu.perks holds the full tier pool of eligible perks
		// for the newly acquired rank. Retain it authoritative without prepareOffer() overwriting it.
	}
	else
	{
		hlu.perks.clear();
	}

	// All current Skill cards are excluded from the shared replacement pool,
	// so every valid card index has the same availability. Publish authority.
	hlu.optionalRerollAvailable = hlu.optionalRerollAvailable && !rerollCandidates().empty();
}

bool CHeroLevelUpDialogQuery::isValidReply(std::optional<int32_t> reply) const
{
	if(!hero) return false;
	if(newHorizonsHeroes::usesPersistentHeroProgression(hero->getPerkState().getRules()))
	{
		if(!prompted || !hero->getOwner().isValidPlayer() || hero->getOwner() != hlu.player
			|| owner->topQuery(hero->getOwner()).get() != this || hlu.reachedLevel != hero->level)
			return false;
		try { if(!hasValidOffer()) return false; }
		catch(const std::exception &) { return false; }
	}
	if(hasOptionalPolicy() && (!prompted || hero->getOwner() != hlu.player || hero->level != hlu.reachedLevel))
		return false;
	if(!reply || *reply < 0)
		return false;
	if(newHorizonsHeroes::usesFourOfferProgression(hero->getPerkState().getRules()))
	{
		const auto legal = newHorizonsHeroes::legalFourOfferReplies(hlu.fourOffers, hero->getPerkState(),
			newHorizonsHeroes::fourOfferCandidates(gh->gameInfo(), *hero));
		return legal.empty() ? *reply == 0 : vstd::contains(legal, *reply);
	}
	const size_t choiceCount = hlu.skills.size() + hlu.perks.size();
	if(choiceCount == 0)
		return *reply == 0;
	const size_t choice = static_cast<size_t>(*reply);
	if(choice >= choiceCount)
		return false;
	if(choice < hlu.skills.size())
		return newHorizonsHeroes::isValidLevelUpSkillChoice(gh->gameInfo(), hero, hlu.skills[choice]);
	try
	{
		auto validated = hero->getPerkState();
		validated.acceptOffer(hlu.perks, choice - hlu.skills.size(), [this](const std::string & skillId)
		{
			return hero->getPerkSkillRank(skillId);
		}, hlu.perkOfferSeed, perkWeightContext());
		return true;
	}
	catch(const std::exception &)
	{
		return false;
	}
}

void CHeroLevelUpDialogQuery::onRemoval(PlayerColor color)
{
	if(!hero) return;
	assert(answer);
	gh->pendingHeroLevelUps.erase(hero->id);
	if(newHorizonsHeroes::usesFourOfferProgression(hero->getPerkState().getRules()))
	{
		newHorizonsLevelUp::applyFourOfferChoice(*gh, hero, hlu.fourOffers, *answer);
		gh->sendQueryResolved(queryID);
		gh->heroLevelUpChoiceDone(hero);
		return;
	}
	if(hlu.skills.empty() && hlu.perks.empty())
	{
		gh->sendQueryResolved(queryID);
		logGlobal->trace("Completing hero level-up query. %s gains no secondary skill", hero->getNameTextID());
		gh->heroLevelUpChoiceDone(hero);
		return;
	}

	const size_t choice = static_cast<size_t>(*answer);
	if(choice < hlu.skills.size())
	{
		logGlobal->trace("Completing hero level-up query. %s gains skill %d", hero->getNameTextID(), answer.value());
		const auto skill = hlu.skills[choice];
		gh->levelUpHero(hero, skill, false);
		gh->sendQueryResolved(queryID);

		if(newHorizonsHeroes::usesPerkRules(hero->getPerkState().getRules()))
		{
			for(const auto & q : gh->queries->allQueries())
			{
				if(q->getType() == TYPE && static_cast<const CHeroLevelUpDialogQuery &>(*q).hero->id == hero->id)
					return;
			}
		}

		gh->heroLevelUpChoiceDone(hero);
		return;
	}
	const size_t perkChoice = choice - hlu.skills.size();
	auto validated = hero->getPerkState();
	validated.acceptOffer(hlu.perks, perkChoice, [this](const std::string & skillId)
	{
		return hero->getPerkSkillRank(skillId);
	}, hlu.perkOfferSeed, perkWeightContext());
	logGlobal->trace("Completing hero level-up query. %s gains perk %s", hero->getNameTextID(),
		hlu.perks.at(perkChoice).selection.perkId);
	// HeroPerkChosen is the authoritative state transition. It must precede the
	// query acknowledgement so clients never observe a resolved choice against
	// the old perk state. Progression chaining remains after the acknowledgement
	// to preserve the existing level-up packet ordering.
	gh->levelUpHero(hero, hlu.perks, perkChoice, hlu.perkOfferSeed, false);
	gh->sendQueryResolved(queryID);
	gh->heroLevelUpChoiceDone(hero);
}

void CHeroLevelUpDialogQuery::onAdded(PlayerColor color)
{
	if(!hero) return;
	if(prompted || answer)
		return;

	if(owner->topQuery(color).get() != this)
		return;

	const auto * player = gh->gameInfo().getPlayerState(color);
	if((!player || player->isHuman()) && !gh->uiReadyForDialogs.contains(color))
		return;

	refreshChoicesBeforePrompt();
	prompted = true;
	hlu.queryID = queryID;
	gh->sendAndApply(hlu);
	if(newHorizonsHeroes::usesPersistentHeroProgression(hero->getPerkState().getRules()))
	{
		hlu.restoredOffer = true;
		gh->rememberHeroProgressionOffer(hlu);
	}
}

void CHeroLevelUpDialogQuery::onExposure(QueryPtr topQuery)
{
	if(!hero) return;
	if(answer)
	{
		owner->popIfTop(*this);
		return;
	}

	if(prompted)
		return;

	for(auto color : players)
	{
		if(owner->topQuery(color).get() != this)
			continue;

		const auto * player = gh->gameInfo().getPlayerState(color);
		if((!player || player->isHuman()) && !gh->uiReadyForDialogs.contains(color))
			continue;

		refreshChoicesBeforePrompt();
		prompted = true;
		hlu.queryID = queryID;
		gh->sendAndApply(hlu);
		if(newHorizonsHeroes::usesPersistentHeroProgression(hero->getPerkState().getRules()))
		{
			hlu.restoredOffer = true;
			gh->rememberHeroProgressionOffer(hlu);
		}
		break;
	}
}

void CHeroLevelUpDialogQuery::notifyObjectAboutRemoval(const CGObjectInstance * visitedObject, const CGHeroInstance * visitingHero) const
{
	if(!hero) return;
	visitedObject->heroLevelUpDone(*gh, visitingHero);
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
