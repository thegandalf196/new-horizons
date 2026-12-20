/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "CGameHandler.h"
#include "processors/TurnOrderProcessor.h"
#include "../lib/CPlayerState.h"
#include "../lib/GameLibrary.h"
#include "../lib/entities/hero/CHeroHandler.h"
#include "../lib/gameState/CGameState.h"
#include "../lib/mapObjects/CGHeroInstance.h"
#include "../lib/mapObjects/CGTownInstance.h"
#include "../lib/mapObjects/EstatesStewardship.h"
#include "../lib/mapObjects/GovernorResearch.h"
#include "../lib/mapObjects/GovernorProjects.h"
#include "../lib/mapping/CMap.h"
#include "../lib/networkPacks/GovernorResearchPacks.h"
#include "../lib/spells/CSpell.h"

bool CGameHandler::commissionGovernorResearch(ObjectInstanceID townId, SpellID spell, PlayerColor player)
{
	if(newHorizonsGovernors::projectsEnabled(gameInfo()))
		return commissionGovernorProject(townId, newHorizonsGovernors::ProjectType::SPELL_RESEARCH, townId, spell, player);
	const auto reject = [this](const char * reason)
	{
		complain(reason);
		return false;
	};
	const auto * town = gameInfo().getTown(townId);
	if(!town || !player.isValidPlayer() || town->getOwner() != player)
		return reject("Only an owned town may commission research!");
	if(!newHorizonsGovernors::enabled(gameInfo()))
		return reject("Governor research is not enabled in this game!");
	if(!turnOrder->isPlayerMakingTurn(player))
		return reject("Research requires the owner's active turn!");
	if(!newHorizonsEstates::townSteward(*town))
		return reject("Appoint a governor before commissioning research!");
	if(town->governorResearch.activeSpell.hasValue())
		return reject("This town already has a research commission!");
	if(!newHorizonsGovernors::eligibleResearchSpell(*town, spell))
		return reject("This spell cannot be researched in this town!");
	const auto quote = newHorizonsGovernors::quote(gameInfo().getSpellLevel(spell));
	const auto * playerState = gameInfo().getPlayerState(player);
	if(!playerState || !playerState->resources.canAfford(quote.cost))
		return reject("The kingdom cannot afford this research commission!");
	GovernorResearchChanged update;
	update.town = townId;
	update.owner = player;
	update.before = update.after = town->governorResearch;
	update.after.activeSpell = spell;
	update.after.daysCompleted = 0;
	update.cost = quote.cost;
	sendAndApply(update);
	return true;
}

void CGameHandler::giveGovernorResearchSpells(const CGTownInstance * town, const CGHeroInstance * hero)
{
	if(!newHorizonsGovernors::enabled(gameInfo()) || !hero->hasSpellbook())
		return;
	ChangeSpells update;
	update.hid = hero->id;
	update.learn = true;
	for(const auto spell : town->governorResearch.completed)
		if(gameInfo().isAllowed(spell) && hero->canLearnSpell(spell.toSpell()))
			update.spells.insert(spell);
	if(!update.spells.empty())
		sendAndApply(update);
}

void CGameHandler::advanceGovernorResearch()
{
	if(!newHorizonsGovernors::enabled(gameInfo()) || newHorizonsGovernors::projectsEnabled(gameInfo()))
		return;
	for(const auto & [owner, state] : gameState().players)
	{
		for(const auto * town : state.getTowns())
		{
			if(!newHorizonsGovernors::isServing(*town))
				continue;
			const auto * governor = newHorizonsEstates::townSteward(*town);
			if(town->governorResearch.activeSpell.hasValue())
			{
				GovernorResearchChanged update;
				update.town = town->id;
				update.owner = owner;
				update.before = update.after = town->governorResearch;
				const auto spell = update.before.activeSpell;
				const bool eligible = newHorizonsGovernors::canCompleteResearch(*town, spell);
				if(eligible)
					++update.after.daysCompleted;
				const bool finished = eligible && (!newHorizonsGovernors::eligibleResearchSpell(*town, spell)
					|| update.after.daysCompleted >= newHorizonsGovernors::quote(gameInfo().getSpellLevel(spell)).days);
				if(!eligible || finished)
				{
					update.after.activeSpell = SpellID::NONE;
					update.after.daysCompleted = 0;
					if(finished)
						update.after.completed.insert(spell);
				}
				sendAndApply(update);
				if(finished)
				{
					if(const auto * hero = town->getVisitingHero())
						giveGovernorResearchSpells(town, hero);
					if(const auto * hero = town->getGarrisonHero())
						giveGovernorResearchSpells(town, hero);
				}
			}
			const auto levelLimit = gameState().getMap().levelLimit;
			const auto maximum = LIBRARY->heroh->reqExp(levelLimit != 0 ? levelLimit : LIBRARY->heroh->maxSupportedLevel());
			if(governor->exp < maximum)
			{
				const auto experience = std::min<TExpType>(newHorizonsGovernors::serviceExperience(*town, *governor), maximum - governor->exp);
				if(experience > 0)
					giveExperienceWithoutLevelUp(governor, experience);
			}
		}
	}
}
