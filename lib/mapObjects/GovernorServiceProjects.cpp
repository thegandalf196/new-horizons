/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "GovernorProjectExpansion.h"
#include "GovernorProjectBalance.h"
#include "GovernorResearch.h"
#include "CGHeroInstance.h"
#include "CGTownInstance.h"
#include "EstatesStewardship.h"
#include "../CPlayerState.h"
#include "../bonuses/Bonus.h"
#include "../callback/IGameInfoCallback.h"
#include "../entities/hero/NewHorizonsCapabilityRules.h"
#include "../gameState/CGameState.h"
#include "../mapping/CMap.h"

#include <limits>

namespace newHorizonsGovernors
{
namespace
{
const BonusSourceID drillSource()
{
	return BonusSourceID(Obj(Obj::TOWN));
}

/// One point from rank 1, two from rank 3 and three at rank 5.
int drillPoints(const CGTownInstance & town, int rank)
{
	return (std::max(0, rank) + 1) / 2 * detail::balance(*town.cb, "armoryDrillsSkillPerRank", 1);
}

int drillSkill(const CGTownInstance & town)
{
	return drillPoints(town, activeExpansionRank(town, ProjectType::ARMORY_DRILLS));
}

bool ossuaryTown(const CGTownInstance & town)
{
	return town.getFactionID() == FactionID::NECROPOLIS && town.allowsTrade(EMarketMode::CREATURE_UNDEAD)
		&& newHorizonsHeroes::capabilitySkeletonTransformerHealthPercent(town.cb->getHeroCapabilityRules()).has_value();
}

int drillLabel(const CGTownInstance & town, int rank)
{
	return drillPoints(town, rank);
}
}

bool hasArmoryDrill(const CGHeroInstance & hero)
{
	return hero.hasBonusFrom(BonusSource::OBJECT_TYPE, drillSource());
}

bool canDrillHero(const CGTownInstance & town, const CGHeroInstance & hero)
{
	return drillSkill(town) > 0 && town.hasBuilt(BuildingID::BLACKSMITH) && hero.getOwner() == town.getOwner()
		&& (town.getVisitingHero() == &hero || town.getGarrisonHero() == &hero)
		&& newHorizonsEstates::townSteward(town) != &hero && !hasArmoryDrill(hero)
		&& weeklyAllowanceRemaining(town, ProjectType::ARMORY_DRILLS) > 0;
}

std::vector<Bonus> armoryDrillBonuses(const CGTownInstance & town)
{
	std::vector<Bonus> result;
	const int skill = drillSkill(town);
	if(skill <= 0)
		return result;
	for(const auto primary : {PrimarySkill::ATTACK, PrimarySkill::DEFENSE})
	{
		Bonus drill(BonusDuration::ONE_BATTLE | BonusDuration::ONE_WEEK, BonusType::PRIMARY_SKILL, BonusSource::OBJECT_TYPE,
			skill, drillSource(), BonusSubtypeID(primary));
		drill.stacking = "new-horizons:armoryDrills";
		drill.description = MetaString::createFromRawString("Armory Drills");
		result.push_back(std::move(drill));
	}
	return result;
}

bool scriptoriumSource(const CGTownInstance & town, SpellID spell)
{
	const auto owner = town.getOwner();
	const auto & players = town.cb->gameState().players;
	const auto kingdom = players.find(owner);
	if(!owner.isValidPlayer() || kingdom == players.end())
		return false;
	return std::ranges::any_of(kingdom->second.getTowns(), [&](const CGTownInstance * source)
	{
		return source && source != &town && source->getOwner() == owner && source->governorResearch.completed.contains(spell);
	});
}

std::vector<SpellID> scriptoriumCandidates(const CGTownInstance & town)
{
	std::vector<SpellID> result;
	if(!projectExpansionEnabled(*town.cb))
		return result;
	for(const auto spell : candidates(town))
		if(scriptoriumSource(town, spell))
			result.push_back(spell);
	return result;
}

int64_t ossuaryRitesRemaining(const CGTownInstance & town)
{
	return ossuaryTown(town) ? weeklyAllowanceRemaining(town, ProjectType::OSSUARY_RITES) : 0;
}
}

namespace newHorizonsGovernors::detail
{
std::optional<ProjectQuote> serviceProjectQuote(const CGTownInstance & town, ProjectType type)
{
	if((type == ProjectType::ARMORY_DRILLS && !town.hasBuilt(BuildingID::BLACKSMITH))
		|| (type == ProjectType::OSSUARY_RITES && !ossuaryTown(town)))
		return std::nullopt;
	auto quote = expansionRankQuote(town, type);
	if(!quote)
		return std::nullopt;
	const int rank = quote->targetLevel;
	quote->nextCapacity = type == ProjectType::ARMORY_DRILLS ? drillLabel(town, rank)
		: type == ProjectType::OSSUARY_RITES ? weeklyAllowanceCapacity(*town.cb, type, rank) : 1;
	if(type == ProjectType::ARMORY_DRILLS)
		quote->effectDescription = "Drill bonus +" + std::to_string(drillLabel(town, rank - 1)) + " -> +"
			+ std::to_string(drillLabel(town, rank)) + " Attack and Defense for the next battle or until the week ends.\n"
			+ std::to_string(balance(*town.cb, "armoryDrillsPerWeek", 1))
			+ " drill per week: a friendly hero other than the governor who arrives here, or stands here at dawn, is drilled."
			" Drills do not stack.\nRequires the governor within this district.";
	else
		quote->effectDescription = "Ossuary Rites: the Skeleton Transformer here converts the first "
			+ std::to_string(weeklyAllowanceCapacity(*town.cb, type, rank)) + " sacrificed hit points each week at full value"
			" instead of the normal share (currently " + std::to_string(weeklyAllowanceCapacity(*town.cb, type, rank - 1))
			+ "). Necromancy is unchanged.\nRequires the governor within this district.";
	return quote;
}

std::optional<ProjectQuote> scriptoriumQuote(const CGTownInstance & town, SpellID spell)
{
	if(!eligibleResearchSpell(town, spell) || !scriptoriumSource(town, spell))
		return std::nullopt;
	ProjectQuote quote;
	quote.targetLevel = town.cb->getSpellLevel(spell);
	quote.requiredWork = WORK_SCALE * (balance(*town.cb, "scriptoriumBaseWork", 200)
		+ static_cast<int64_t>(balance(*town.cb, "scriptoriumLevelWork", 100)) * (quote.targetLevel - 1));
	const int64_t gold = static_cast<int64_t>(balance(*town.cb, "scriptoriumGoldPerLevel", 500)) * quote.targetLevel;
	if(gold > std::numeric_limits<TResource>::max())
		return std::nullopt;
	quote.cost[GameResID::GOLD] = static_cast<TResource>(gold);
	quote.effectDescription = "The Mage Guild copies this spell from another of your guilds that researched it."
		" At completion it joins this town's learning list; eligible visiting and garrisoned heroes learn it at once.";
	return quote;
}
}
