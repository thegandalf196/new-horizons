/* Part of VCMI engine; GNU General Public License v2.0 or later. */
#include "StdInc.h"
#include "GameStatePackVisitor.h"
#include "CGameState.h"
#include "../CPlayerState.h"
#include "../callback/IGameInfoCallback.h"
#include "../mapObjects/CGTownInstance.h"
#include "../mapObjects/GovernorResearch.h"
#include "../mapObjects/EstatesStewardship.h"

namespace
{
void validateResearchTransition(const CGTownInstance & town, const GovernorResearchChanged & pack)
{
	using namespace newHorizonsGovernors;
	if(pack.before.activeSpell == SpellID::NONE)
	{
		if(pack.after.activeSpell == SpellID::NONE || pack.after.daysCompleted != 0
			|| pack.before.completed != pack.after.completed || !newHorizonsEstates::townSteward(town)
			|| !eligibleResearchSpell(town, pack.after.activeSpell)
			|| pack.cost != quote(town.cb->getSpellLevel(pack.after.activeSpell)).cost)
			throw std::runtime_error("Invalid Governor research commission");
		return;
	}

	if(!pack.cost.empty())
		throw std::runtime_error("Governor research progress cannot charge again");
	const bool remainsEligible = canCompleteResearch(town, pack.before.activeSpell);
	if(pack.after.activeSpell == SpellID::NONE && pack.after.completed == pack.before.completed)
	{
		if(remainsEligible)
			throw std::runtime_error("Cannot cancel an eligible Governor research commission");
		return;
	}
	if(!remainsEligible || !isServing(town))
		throw std::runtime_error("Governor research cannot advance without eligible service");
	const auto duration = quote(town.cb->getSpellLevel(pack.before.activeSpell)).days;
	const int64_t nextDay = static_cast<int64_t>(pack.before.daysCompleted) + 1;
	const bool taughtElsewhere = !eligibleResearchSpell(town, pack.before.activeSpell);
	if(pack.after.activeSpell == pack.before.activeSpell)
	{
		if(pack.after.daysCompleted != nextDay || nextDay >= duration
			|| taughtElsewhere || pack.after.completed != pack.before.completed)
			throw std::runtime_error("Invalid Governor research daily progress");
		return;
	}

	auto expectedCompleted = pack.before.completed;
	expectedCompleted.insert(pack.before.activeSpell);
	if(pack.after.activeSpell != SpellID::NONE || nextDay > duration
		|| (nextDay != duration && !taughtElsewhere)
		|| pack.after.completed != expectedCompleted)
		throw std::runtime_error("Invalid Governor research completion");
}
}

void GameStatePackVisitor::visitGovernorResearchChanged(GovernorResearchChanged & pack)
{
	pack.before.validate();
	pack.after.validate();
	auto * town = gs.getTown(pack.town);
	if(!town || !pack.owner.isValidPlayer() || town->getOwner() != pack.owner
		|| !gs.players.contains(pack.owner) || !newHorizonsGovernors::enabled(*town->cb))
		throw std::runtime_error("Governor research update requires an owned enabled town");
	if(town->governorResearch != pack.before)
		throw std::runtime_error("Stale Governor research update");
	auto & state = gs.players.at(pack.owner);
	for(const auto amount : pack.cost)
		if(amount < 0)
			throw std::runtime_error("Negative Governor research payment");
	if(!state.resources.canAfford(pack.cost))
		throw std::runtime_error("Unaffordable Governor research payment");
	validateResearchTransition(*town, pack);

	// Finish allocations before debiting the treasury, then install the prepared state.
	auto candidate = pack.after;
	state.resources -= pack.cost;
	town->governorResearch = std::move(candidate);
}
