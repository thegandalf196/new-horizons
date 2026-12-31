/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "FightSnapshot.h"

#include "../CPlayerState.h"
#include "../bonuses/CBonusSystemNode.h"
#include "../entities/artifact/CArtifactInstance.h"
#include "../gameState/CGameState.h"
#include "../mapObjects/CGHeroInstance.h"
#include "../mapObjects/army/CCommanderInstance.h"
#include "../mapObjects/army/CStackInstance.h"

#include <algorithm>
#include <stdexcept>

namespace tournament
{
namespace
{
void collect(const CArtifactInstance * artifact, std::vector<const CArtifactInstance *> & found)
{
	if(!artifact)
		return;
	found.push_back(artifact);
	for(const auto & part : artifact->getPartsInfo())
		collect(part.getArtifact(), found);
}

void collect(const CArtifactSet & holder, std::vector<const CArtifactInstance *> & found)
{
	for(const auto & [slot, info] : holder.artifactsWorn)
		collect(info.getArt(), found);
	for(const auto & info : holder.artifactsInBackpack)
		collect(info.getArt(), found);
}

std::vector<const CArtifactInstance *> artifactsOf(const CGHeroInstance & hero)
{
	std::vector<const CArtifactInstance *> found;
	collect(hero, found);
	if(const auto * commander = hero.getCommander())
		collect(*commander, found);
	for(const auto & [slot, stack] : hero.Slots())
		collect(*stack, found);
	return found;
}
}

FightSnapshot::NodeState FightSnapshot::captureNode(const CBonusSystemNode & node)
{
	NodeState result;
	for(const auto & bonus : node.getExportedBonusList())
	{
		result.bonuses.push_back(bonus);
		result.values.emplace_back(bonus->val, bonus->turnsRemain);
	}
	return result;
}

void FightSnapshot::restoreNode(CBonusSystemNode & node, const NodeState & state)
{
	const auto known = [](const auto & list, const std::shared_ptr<Bonus> & bonus)
	{
		return std::ranges::find(list, bonus) != list.end();
	};
	std::vector<std::shared_ptr<Bonus>> added;
	for(const auto & bonus : node.getExportedBonusList())
		if(!known(state.bonuses, bonus))
			added.push_back(bonus);
	for(const auto & bonus : added)
		node.removeBonus(bonus);

	for(size_t index = 0; index < state.bonuses.size(); ++index)
	{
		const auto & bonus = state.bonuses[index];
		bonus->val = state.values[index].first;
		bonus->turnsRemain = state.values[index].second;
		if(!known(node.getExportedBonusList(), bonus))
			node.addNewBonus(bonus);
	}
	node.nodeHasChanged();
}

FightSnapshot::HeroState FightSnapshot::captureHero(const CGameState & gs, const CGHeroInstance & hero)
{
	HeroState result;
	result.id = hero.id;
	result.owner = hero.getOwner();
	result.normalSpellPoints = hero.getNormalSpellPoints();
	result.bufferSpellPoints = hero.getBufferSpellPoints();
	result.movement = hero.movementPointsRemaining();
	result.experience = hero.exp;
	result.lastCombatDay = hero.getNewHorizonsLastAcceptedCombatDay();
	result.drillWeek = hero.getTrainingDrillLastWeek();
	result.pursuitMarchDay = hero.getNewHorizonsPursuitMarchLastUseDay();
	result.forcedMarchDay = hero.getNewHorizonsForcedMarchLastUseDay();
	result.forcedMarchPenaltyDay = hero.getNewHorizonsForcedMarchPenaltyDay();
	result.spells = hero.getSpellsInSpellbook();
	for(const auto & [slot, stack] : hero.Slots())
		result.training.emplace(slot, stack->getTrainingReceipt());
	result.bonuses = captureNode(hero);
	for(const auto * artifact : artifactsOf(hero))
		result.artifacts.emplace(artifact->getId(), captureNode(*artifact));
	result.resources = gs.getPlayerState(hero.getOwner())->resources;
	return result;
}

void FightSnapshot::restoreHero(CGameState & gs, const HeroState & state)
{
	auto * hero = gs.getHero(state.id);
	auto * owner = gs.getPlayerState(state.owner);
	if(!hero || !owner)
		throw std::runtime_error("Tournament fight ended without one of its heroes");

	for(const auto & [artifact, bonuses] : state.artifacts)
	{
		auto * instance = gs.getArtInstance(artifact);
		if(!instance)
			throw std::runtime_error("Tournament fight consumed an artifact");
		restoreNode(*instance, bonuses);
	}
	restoreNode(*hero, state.bonuses);

	for(const auto & spell : hero->getSpellsInSpellbook())
		if(!state.spells.contains(spell))
			hero->removeSpellFromSpellbook(spell);
	for(const auto & spell : state.spells)
		hero->addSpellToSpellbook(spell);
	for(const auto & [slot, receipt] : state.training)
		if(auto * stack = hero->getStackPtr(slot))
			stack->setTrainingReceipt(receipt);

	hero->exp = state.experience;
	hero->setMovementPoints(state.movement);
	hero->setNewHorizonsLastAcceptedCombatDay(state.lastCombatDay);
	hero->setTrainingDrillLastWeek(state.drillWeek);
	hero->setNewHorizonsPursuitMarchLastUseDay(state.pursuitMarchDay);
	hero->setNewHorizonsForcedMarchState(state.forcedMarchDay, state.forcedMarchPenaltyDay);
	hero->restoreSpellPointSnapshot(state.normalSpellPoints, state.bufferSpellPoints);
	owner->resources = state.resources;
}

FightSnapshot::FightSnapshot(const CGameState & gs, const CGHeroInstance & first, const CGHeroInstance & second)
	: heroes{captureHero(gs, first), captureHero(gs, second)}
{
}

void FightSnapshot::restore(CGameState & gs) const
{
	for(const auto & state : heroes)
		restoreHero(gs, state);
}
}
