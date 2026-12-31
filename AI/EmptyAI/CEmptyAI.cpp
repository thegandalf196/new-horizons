/*
 * CEmptyAI.cpp, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#include "StdInc.h"
#include "CEmptyAI.h"
#include "../ChampionClassChoice.h"
#include "../CommandEnhancementChoice.h"
#include "../PerkChoice.h"
#include "../../lib/networkPacks/Component.h"
#include "../../lib/entities/hero/NewHorizonsMasteryEffects.h"
#include "../../lib/mapObjects/CGHeroInstance.h"

#include "../../lib/CRandomGenerator.h"
#include "../../lib/CStack.h"
#include "../../lib/battle/BattleAction.h"
#include "../../lib/battle/CPlayerBattleCallback.h"
#include "../../lib/callback/CCallback.h"

void CEmptyAI::initGameInterface(std::shared_ptr<Environment> ENV, std::shared_ptr<CCallback> CB)
{
	cb = CB;
	env = ENV;
	human=false;
	playerID = *cb->getPlayerID();
}

void CEmptyAI::yourTurn(QueryID queryID)
{
	cb->selectionMade(0, queryID);
	for(const auto * hero : cb->getHeroesInfo())
		choices.ask(*this, *hero);
	cb->endTurn();
}

void CEmptyAI::heroChoicePending(const CGHeroInstance * hero)
{
	choices.ask(*this, *hero);
}

void CEmptyAI::activeStack(const BattleID & battleID, const CStack * stack)
{
	cb->battleMakeUnitAction(battleID, BattleAction::makeDefend(stack));
}

void CEmptyAI::yourTacticPhase(const BattleID & battleID, int distance)
{
	cb->battleMakeTacticAction(battleID, BattleAction::makeEndOFTacticPhase(cb->getBattle(battleID)->battleGetTacticsSide()));
}

void CEmptyAI::heroGotMastery(const newHorizonsHeroes::MasteryOffer & offer, QueryID queryID)
{
	if(const auto * hero = cb->getHero(offer.hero))
		cb->chooseHeroMastery(offer.hero, queryID, offer.sequence, newHorizonsHeroes::chooseMasteryForArmy(offer, *hero, cb.get()));
}

void CEmptyAI::heroGotCommandEnhancement(const newHorizonsHeroes::CommandEnhancementOffer & offer, QueryID queryID)
{
	if(const auto * hero = cb->getHero(offer.hero); hero && hero->getOwner() == offer.player)
		cb->chooseCommandEnhancement(offer.hero, queryID, offer.milestone, commandAI::chooseEnhancement(offer, *hero));
}

void CEmptyAI::heroGotChampionClass(const CGHeroInstance * hero, QueryID queryID)
{
	cb->chooseForHero(hero->id, queryID, championClassAI::choose(*hero));
}

void CEmptyAI::heroGotLevel(const CGHeroInstance *hero, PrimarySkill pskill, std::vector<SecondarySkill> &skills,
	const std::vector<newHorizonsHeroes::PerkOfferCandidate> & perks, QueryID queryID)
{
	if(skills.empty() && !perks.empty())
	{
		const auto selected = hero ? heroPerkAI::firstEligible(*hero, perks) : std::nullopt;
		cb->selectionMade(selected ? static_cast<int>(*selected) : -1, queryID);
		return;
	}
	if(perks.empty() && !skills.empty())
	{
		cb->selectionMade(CRandomGenerator::getDefault().nextInt(static_cast<int>(skills.size()) - 1), queryID);
		return;
	}
	const int choiceCount = static_cast<int>(skills.size() + perks.size());
	cb->selectionMade(choiceCount > 1 ? CRandomGenerator::getDefault().nextInt(choiceCount - 1) : 0, queryID);
}

void CEmptyAI::commanderGotLevel(const CCommanderInstance * commander, std::vector<ui32> skills, QueryID queryID)
{
	cb->selectionMade(CRandomGenerator::getDefault().nextInt((int)skills.size() - 1), queryID);
}

void CEmptyAI::heroGotFourOfferLevel(const CGHeroInstance * hero, PrimarySkill,
	const newHorizonsHeroes::FourOfferProgressionOffer & offers, QueryID queryID,
	bool, QueryID replacesQueryID, int)
{
	if(replacesQueryID >= 0) return;
	if(!hero) return;
	const auto legal = newHorizonsHeroes::legalFourOfferReplies(offers, hero->getPerkState(),
		newHorizonsHeroes::fourOfferCandidates(*cb, *hero));
	const int32_t reply = legal.empty() ? 0 : legal.front();
	cb->selectionMade(reply, queryID);
}

void CEmptyAI::showBlockingDialog(const std::string &text, const std::vector<Component> &components, QueryID askID, const int soundID, bool selection, bool cancel, bool safeToAutoaccept)
{
	if(!selection && cancel)
	{
		// Keep the stub AI deterministic while still respecting the teaching
		// contract: an Expert skill cannot be advanced, so decline it; a skill
		// that can still gain a rank is accepted.
		for(const auto & component : components)
			if(component.type == ComponentType::SEC_SKILL && component.value && *component.value >= MasteryLevel::EXPERT)
			{
				cb->selectionMade(0, askID);
				return;
			}
		cb->selectionMade(1, askID);
		return;
	}

	cb->selectionMade(0, askID);
}

void CEmptyAI::showTeleportDialog(const CGHeroInstance * hero, TeleportChannelID channel, TTeleportExitsList exits, bool impassable, QueryID askID)
{
	cb->selectionMade(0, askID);
}

void CEmptyAI::showGarrisonDialog(const CArmedInstance * up, const CGHeroInstance * down, bool removableUnits, QueryID queryID, const MetaString & customTitle)
{
	cb->selectionMade(0, queryID);
}

void CEmptyAI::showMapObjectSelectDialog(QueryID askID, const Component & icon, const MetaString & title, const MetaString & description, const std::vector<ObjectInstanceID> & objects)
{
	cb->selectionMade(0, askID);
}

std::optional<BattleAction> CEmptyAI::makeSurrenderRetreatDecision(const BattleID & battleID, const BattleStateInfoForRetreat & battleState)
{
	return std::nullopt;
}
