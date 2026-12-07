/* Part of VCMI engine; GNU General Public License v2.0 or later. */
#include "StdInc.h"
#include "EstatesStewardship.h"
#include "CGTownInstance.h"
#include "CGHeroInstance.h"
#include "GovernorResearch.h"
#include "NewHorizonsEstatesPolicy.h"
#include "../CPlayerState.h"
#include "../StartInfo.h"
#include "../callback/IGameInfoCallback.h"

namespace newHorizonsEstates
{
namespace
{
constexpr auto STEWARDSHIP_SKILL = "new-horizons:estates";
constexpr auto STEWARDSHIP_PERK = "new-horizons:estates.stewardship";
}

bool eligibleSteward(const CGHeroInstance * hero)
{
	if(!hero || !hero->getOwner().isValidPlayer())
		return false;
	const auto & rules = hero->getPerkState().getRules();
	if(hero->cb && townDevelopmentPackageOff(*hero->cb))
		return false;
	if(usesGovernorOnlyStewards(rules))
		return hero->cb && newHorizonsGovernors::enabled(*hero->cb);
	if(usesCoreStewardship(rules))
		return true;
	return hasRevisedPerk(hero, STEWARDSHIP_PERK);
}

bool townDevelopmentPackageOff(const IGameInfoCallback & callback)
{
	if(newHorizonsGovernors::enabled(callback))
		return false;
	if(usesGovernorOnlyStewards(callback.getHeroPerkRules()))
		return true;
	// A beta match started with an explicit Off request (formats 1190 to 1196)
	// predates policy 3 but was never released; it also has no stewards. Older
	// saves without Governors carry no request and keep their remote stewards.
	const auto * start = callback.getStartInfo();
	return start && start->extraOptionsInfo.governors == false;
}

bool stewardsAvailable(const IGameInfoCallback & callback)
{
	return !townDevelopmentPackageOff(callback);
}

int32_t stewardGold(const CGHeroInstance & hero)
{
	if(usesCoreStewardship(hero.getPerkState().getRules())
		&& !hero.hasActivePerk(STEWARDSHIP_SKILL, STEWARDSHIP_PERK))
		return CORE_STEWARD_GOLD;
	return STEWARDSHIP_PERK_GOLD;
}

const CGHeroInstance * townSteward(const CGTownInstance & town)
{
	if(!town.getOwner().isValidPlayer())
		return nullptr;
	const auto * state = town.cb->getPlayerState(town.getOwner());
	if(!state)
		return nullptr;
	const auto it = state->estates.stewards.find(town.id);
	if(it == state->estates.stewards.end())
		return nullptr;
	for(const auto * hero : state->getHeroes())
		if(hero->id == it->second && hero->getOwner() == town.getOwner() && eligibleSteward(hero))
			return hero;
	return nullptr;
}

const CGTownInstance * stewardedTown(const CGHeroInstance & hero)
{
	if(!hero.getOwner().isValidPlayer())
		return nullptr;
	const auto * state = hero.cb->getPlayerState(hero.getOwner());
	if(!state)
		return nullptr;
	for(const auto & [townID, heroID] : state->estates.stewards)
	{
		if(heroID != hero.id)
			continue;
		const auto * town = hero.cb->getTown(townID);
		return town && townSteward(*town) == &hero ? town : nullptr;
	}
	return nullptr;
}
}
