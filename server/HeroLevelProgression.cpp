/*
 * HeroLevelProgression.cpp, part of VCMI / New Horizons
 * License: GNU General Public License v2.0 or later; see license.txt
 */
#include "StdInc.h"
#include "CGameHandler.h"
#include "queries/HeroLevelUpOffer.h"
#include "../lib/GameLibrary.h"
#include "../lib/CSkillHandler.h"
#include "../lib/CPlayerState.h"
#include "../lib/callback/GameRandomizer.h"
#include "../lib/entities/hero/CHeroHandler.h"
#include "../lib/entities/hero/NewHorizonsFourOfferProgression.h"
#include "../lib/mapObjects/army/CCommanderInstance.h"
#include "../lib/gameState/CGameState.h"
#include "../lib/mapObjects/CGHeroInstance.h"
#include "../lib/mapObjects/CGTownInstance.h"
#include "../lib/mapping/CMap.h"
#include "../lib/networkPacks/PacksForClient.h"
#include "../lib/entities/hero/LeadershipModeContent.h"

void CGameHandler::levelUpHero(const CGHeroInstance * hero, SecondarySkill skill)
{
	if(hero && newHorizonsHeroes::usesPerkRules(hero->getPerkState().getRules()))
	{
		const auto * definition = LIBRARY->skillh->getById(skill);
		if(!definition || !hero->getPerkState().canAdvanceSkillNormally(definition->getJsonKey(),
			hero->getSecSkillLevel(skill)))
			throw std::runtime_error("New Horizons skill advancement requires its preceding perk tier");
	}
	changeSecSkill(hero, skill, 1, ChangeValueMode::RELATIVE);
}

void CGameHandler::changeSecSkill(const CGHeroInstance * hero, SecondarySkill which, int val, ChangeValueMode mode)
{
	if(!hero)
	{
		logGlobal->error("changeSecSkill provided no hero");
		return;
	}
	// No Leadership resolves authored Authority grants to their legal replacement.
	const auto replaced = leadershipModeContent::grantedSkill(hero->cb,
		newHorizonsMagic::replacementSkill(hero->getMagicRules(), which));
	const auto skill = hero->compiledDevelopment()->normalizeRewardSkill(replaced);
	if(!skill)
	{
		logGlobal->warn("Ignoring retired or unavailable secondary skill %s for hero %s",
			SecondarySkill::encode(which.getNum()), hero->nodeName());
		return;
	}
	const int oldRank = hero->getSecSkillLevel(*skill);
	const int targetRank = static_cast<int>(std::clamp<int64_t>(mode == ChangeValueMode::RELATIVE
		? static_cast<int64_t>(oldRank) + val : val, 0, 3));
	if(!newHorizonsLevelUp::admitExternalSkillRank(*hero, *skill, targetRank)) return;
	SetSecSkill change;
	change.id = hero->id;
	change.which = *skill;
	const bool four = newHorizonsHeroes::usesFourOfferProgression(hero->getPerkState().getRules());
	change.val = four ? targetRank : val;
	change.mode = four ? ChangeValueMode::ABSOLUTE : mode;
	sendAndApply(change);
	const int newRank = hero->getSecSkillLevel(*skill);
	if(const auto * town = hero->getVisitedTown()) giveSpells(town, hero, hero == town->getVisitingHero());
	if(hero->getOwner().isValidPlayer())
		changeFogOfWar(hero->getSightCenter(), hero->getSightRadius(), hero->getOwner(), ETileVisibility::REVEALED);
	if(newRank > oldRank) newHorizonsLevelUp::completeSkillRank(*this, hero, *skill);
	if(!decidingHeroes.contains(hero->id))
	{
		refreshHeroChoice(hero);
		openNextHeroChoice(hero);
	}
}

void CGameHandler::levelUpHero(const CGHeroInstance * hero,
	const std::vector<newHorizonsHeroes::PerkOfferCandidate> & offer, size_t choice, uint64_t seed)
{
	if(!hero)
		throw std::runtime_error("Cannot choose a perk for a missing hero");
	const auto rankLookup = [hero](const std::string & skillId)
	{
		return hero->getPerkSkillRank(skillId);
	};
	// Validate without mutating authoritative state. The replicated pack below is
	// the sole state-change path for the server and every connected client.
	auto validated = hero->getPerkState();
	validated.acceptOffer(offer, choice, rankLookup, seed, hero->getPerkOfferWeightContext());

	HeroPerkChosen chosen;
	chosen.hero = hero->id;
	chosen.selection = offer.at(choice).selection;
	const bool prodigy = chosen.selection.perkId == "new-horizons:learning.prodigy";
	const int previousSight = hero->getSightRadius();
	sendAndApply(chosen);
	if(prodigy)
		pendingProdigyLevels[hero->id] = 3;
	if(hero->getOwner().isValidPlayer() && hero->getSightRadius() > previousSight)
		changeFogOfWar(hero->getSightCenter(), hero->getSightRadius(), hero->getOwner(), ETileVisibility::REVEALED);
}

bool CGameHandler::grantProdigyLevel(const CGHeroInstance * hero)
{
	const auto pending = pendingProdigyLevels.find(hero->id);
	if(pending == pendingProdigyLevels.end())
		return false;
	ui32 maximum = LIBRARY->heroh->maxSupportedLevel();
	if(gameState().getMap().levelLimit > 0)
		maximum = std::min<ui32>(maximum, gameState().getMap().levelLimit);
	if(hero->level >= maximum || pending->second == 0)
	{
		pendingProdigyLevels.erase(pending);
		return false;
	}
	// Spend before publishing XP: nested progression cannot replay the event.
	if(--pending->second == 0)
		pendingProdigyLevels.erase(pending);
	giveExperienceWithoutLevelUp(hero, static_cast<TExpType>(LIBRARY->heroh->reqExp(hero->level + 1)
		- LIBRARY->heroh->reqExp(hero->level)));
	return hero->gainsLevel();
}

void CGameHandler::gainHeroLevel(const CGHeroInstance * hero)
{
	openNextHeroChoice(hero); // What the hero owes already is asked before the new level's choice.
	if(hero->getChoices().current)
	{
		HeroLevelGained pack;
		pack.hero = hero->id;
		pack.gained = newHorizonsLevelUp::gainAttributes(*this, hero);
		sendAndApply(pack);
		return;
	}
	auto offer = newHorizonsLevelUp::prepareLevelUp(*this, hero);
	if(isAskedForHeroChoices(hero))
	{
		offer.queryID = ++QID;
		sendAndApply(offer);
		return;
	}
	sendAndApply(offer);
	if(newHorizonsHeroes::usesFourOfferProgression(hero->getPerkState().getRules()))
		newHorizonsLevelUp::applyFirstFourOfferChoice(*this, hero, offer.fourOffers);
	else if(!offer.skills.empty())
		levelUpHero(hero, offer.skills.front());
	else if(!offer.perks.empty())
		levelUpHero(hero, offer.perks, 0, offer.perkOfferSeed);
	openNextHeroChoice(hero);
}

void CGameHandler::expGiven(const CGHeroInstance * hero)
{
	while(hero->gainsLevel() || grantProdigyLevel(hero))
		gainHeroLevel(hero);
	openNextHeroChoice(hero);
}

void CGameHandler::validatePendingProdigyLevels() const
{
	for(const auto & [id, count] : pendingProdigyLevels)
	{
		const auto * hero = gameState().getHero(id);
		if(!hero || count < 1 || count > 3
			|| !hero->hasActivePerk("new-horizons:learning", "new-horizons:learning.prodigy"))
			throw std::runtime_error("Invalid pending Prodigy progression");
	}
}
