/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "GovernorResearch.h"
#include "GovernorProjects.h"
#include "GovernorAppointments.h"
#include "CGHeroInstance.h"
#include "CGTownInstance.h"
#include "EstatesStewardship.h"
#include "../GameLibrary.h"
#include "../IGameSettings.h"
#include "../gameState/CGameState.h"
#include "../mapping/CMap.h"
#include "../callback/IGameInfoCallback.h"
#include "../spells/CSpellHandler.h"
#include "../spells/NewHorizonsMagic.h"
#include "../spells/NewHorizonsSpellAvailability.h"

namespace newHorizonsGovernors
{
bool enabled(const IGameInfoCallback & callback)
{
	return callback.getSettings().getBoolean(EGameSettings::TOWNS_GOVERNOR_RESEARCH_POC)
		|| callback.getSettings().getBoolean(EGameSettings::TOWNS_GOVERNORS);
}

int radius(const CGTownInstance & town)
{
	return 5 + 2 * static_cast<int>(town.fortLevel());
}

bool containsTile(const CGTownInstance & town, const int3 & tile)
{
	const auto center = town.visitablePos();
	if(center.z != tile.z)
		return false;
	const int64_t dx = static_cast<int64_t>(center.x) - tile.x;
	const int64_t dy = static_cast<int64_t>(center.y) - tile.y;
	const int64_t reach = radius(town);
	return dx * dx + dy * dy <= reach * reach;
}

bool isInside(const CGTownInstance & town, const CGHeroInstance & hero)
{
	return hero.getVisitedTown() == &town || containsTile(town, hero.visitablePos());
}

bool canAppoint(const CGTownInstance & town, const CGHeroInstance & hero)
{
	if(governorsModeEnabled(*town.cb))
		return canAppointGovernor(town, hero);
	return town.getOwner().isValidPlayer() && hero.getOwner() == town.getOwner()
		&& newHorizonsEstates::eligibleSteward(&hero)
		&& (town.getVisitingHero() == &hero || town.getGarrisonHero() == &hero);
}

bool isServing(const CGTownInstance & town)
{
	const auto * hero = newHorizonsEstates::townSteward(town);
	if(!hero || !town.getOwner().isValidPlayer() || hero->getOwner() != town.getOwner())
		return false;
	if(town.getVisitingHero() == hero || town.getGarrisonHero() == hero)
		return true;
	return projectTracksEnabled(*town.cb)
		&& town.cb->gameState().getMap().governorJurisdictionTown(hero->visitablePos()) == town.id;
}

bool canCompleteResearch(const CGTownInstance & town, SpellID spellId)
{
	if(!enabled(*town.cb) || !spellId.hasValue() || static_cast<size_t>(spellId.getNum()) >= LIBRARY->spellh->objects.size())
		return false;
	const auto * spell = LIBRARY->spellh->objects.at(spellId.getNum()).get();
	const auto & rules = town.cb->getMagicRules();
	if(!spell || !spell->isCommonHeroSpell() || spell->isAdventure()
		|| !town.cb->isAllowed(spellId)
		|| !newHorizonsMagic::spellAllowedBySavedRoster(rules, spellId)
		|| !newHorizonsMagic::spellAvailableForOrdinaryAcquisition(rules, spellId))
		return false;
	const int level = town.cb->getSpellLevel(spellId);
	if(level < 1 || level > town.mageGuildLevel() || level > GameConstants::SPELL_LEVELS
		|| town.governorResearch.completed.contains(spellId))
		return false;
	const auto preferred = newHorizonsMagic::preferredSchools(rules, town.getFactionID());
	const auto schools = newHorizonsMagic::spellSchools(rules, spellId);
	if(!(projectTracksEnabled(*town.cb) && currentLevel(town, ProjectType::RESEARCH_PROGRAM) >= 3)
		&& !std::any_of(schools.begin(), schools.end(), [&preferred](SpellSchool school) { return vstd::contains(preferred, school); }))
		return false;
	return true;
}

bool eligibleResearchSpell(const CGTownInstance & town, SpellID spellId)
{
	if(!canCompleteResearch(town, spellId))
		return false;
	if(town.hasBuilt(BuildingSubID::AURORA_BOREALIS) && town.hasBuilt(BuildingID::MAGES_GUILD_1))
		return false;
	for(int row = 0; row < town.mageGuildLevel() && static_cast<size_t>(row) < town.spells.size(); ++row)
	{
		const auto & spells = town.spells.at(row);
		const int count = std::min<int>(town.spellsAtLevel(row + 1, true), spells.size());
		if(std::find(spells.begin(), spells.begin() + count, spellId) != spells.begin() + count)
			return false;
	}
	return true;
}

std::vector<SpellID> candidates(const CGTownInstance & town)
{
	std::vector<SpellID> result;
	for(const auto & spell : LIBRARY->spellh->objects)
		if(spell && eligibleResearchSpell(town, spell->getId()))
			result.push_back(spell->getId());
	std::ranges::sort(result, [&town](SpellID left, SpellID right)
	{
		const int leftLevel = town.cb->getSpellLevel(left);
		const int rightLevel = town.cb->getSpellLevel(right);
		return leftLevel != rightLevel ? leftLevel < rightLevel : left < right;
	});
	return result;
}

ResearchQuote quote(int spellLevel)
{
	if(spellLevel < 1 || spellLevel > GameConstants::SPELL_LEVELS)
		throw std::invalid_argument("Invalid governor research spell level");
	ResearchQuote result;
	result.cost[EGameResID::GOLD] = 1000 * spellLevel;
	result.cost[EGameResID::GEMS] = spellLevel + 1;
	result.days = spellLevel + 1;
	return result;
}
}
