/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "GovernorProjectRanks.h"
#include "GovernorProjectBalance.h"
#include "GovernorProjectExpansion.h"
#include "CGTownInstance.h"
#include "MiscObjects.h"
#include "../IGameSettings.h"
#include "../json/JsonNode.h"
#include "../callback/IGameInfoCallback.h"
#include "../gameState/CGameState.h"
#include "../mapping/CMap.h"

namespace newHorizonsGovernors
{
bool projectTracksEnabled(const IGameInfoCallback & callback)
{
	const auto & marker = callback.getSettings().getValue(EGameSettings::TOWNS_GOVERNOR_RULES)["projectTrackVersion"];
	return projectsEnabled(callback) && marker.getType() == JsonNode::JsonType::DATA_INTEGER && marker.Integer() == 2;
}

bool independentProjectTrack(ProjectType type)
{
	return type == ProjectType::FOUNDRY || expansionTrackType(type) || (type >= ProjectType::RESEARCH_PROGRAM && type <= ProjectType::RECLAMATION_PROGRAM
		&& type != ProjectType::SALT_THE_EARTH && type != ProjectType::LAND_RECLAMATION);
}

int currentLevel(const CGTownInstance & town, ProjectType type, ObjectInstanceID target)
{
	if(target == ObjectInstanceID::NONE)
		target = town.id;
	const auto & map = town.cb->gameState().getMap();
	if(type == ProjectType::JURISDICTION)
		return std::max(0, map.governorJurisdictionExpansion(town.id));
	if(type == ProjectType::MINE || type == ProjectType::DWELLING || type == ProjectType::FORTIFICATIONS)
		return map.governorDevelopmentLevel(target);
	return map.governorProjectRank(type, target);
}

int maximumLevel(const CGTownInstance & town, ProjectType type)
{
	if(type == ProjectType::JURISDICTION)
		return projectTracksEnabled(*town.cb) ? 5 : 3;
	if(type == ProjectType::MINE || type == ProjectType::DWELLING || type == ProjectType::FORTIFICATIONS)
		return projectTracksEnabled(*town.cb) ? 4 : 2;
	if(expansionTrackType(type))
		return expansionMaximumRank(*town.cb, type);
	return projectTracksEnabled(*town.cb) && independentProjectTrack(type) ? 5 : 0;
}

int guardProgramCapacity(const CGTownInstance & town, ObjectInstanceID mine)
{
	const int rank = currentLevel(town, ProjectType::GUARD_PROGRAM, mine);
	return rank > 0 ? detail::balanceAt(*town.cb, "guardProgramCapacity", rank - 1, 5 * rank) : 5;
}

int researchProgramWorkBonusPercent(const CGTownInstance & town)
{
	const int rank = currentLevel(town, ProjectType::RESEARCH_PROGRAM);
	return rank > 0 ? detail::balanceAt(*town.cb, "researchProgramBonusPercent", rank - 1, 5 * rank) : 0;
}

std::optional<ProjectQuote> programProjectQuote(const CGTownInstance & town, ProjectType type, ObjectInstanceID target)
{
	if(!projectTracksEnabled(*town.cb) || (type != ProjectType::RESEARCH_PROGRAM && type != ProjectType::GUARD_PROGRAM))
		return std::nullopt;
	const bool research = type == ProjectType::RESEARCH_PROGRAM;
	if(research && (target != town.id || town.mageGuildLevel() < 1))
		return std::nullopt;
	const auto * mine = research ? nullptr : dynamic_cast<const CGMine *>(town.cb->getObj(target, false));
	if(!research && (!mine || mine->isAbandoned() || mine->getOwner() != town.getOwner()
		|| town.cb->gameState().getMap().governorJurisdictionTown(mine->visitablePos()) != town.id))
		return std::nullopt;
	const int rank = currentLevel(town, type, target) + 1;
	if(rank > 5)
		return std::nullopt;
	static constexpr int work[] = {400, 700, 1100, 1600, 2200};
	ProjectQuote quote;
	quote.targetLevel = rank;
	quote.requiredWork = WORK_SCALE * detail::balanceAt(*town.cb,
		research ? "researchProgramWork" : "guardProgramWork", rank - 1, work[rank - 1]);
	quote.cost[GameResID::GOLD] = detail::balanceAt(*town.cb,
		research ? "researchProgramGold" : "guardProgramGold", rank - 1, 1000 << (rank - 1));
	if(research)
		quote.effectDescription = "Research work bonus " + std::to_string(researchProgramWorkBonusPercent(town))
			+ "% -> " + std::to_string(detail::balanceAt(*town.cb, "researchProgramBonusPercent", rank - 1, 5 * rank))
			+ "% of baseline";
	else
	{
		const int ceiling = detail::balanceAt(*town.cb, "guardProgramCapacity", rank - 1, 5 * rank);
		quote.mineGuardsIncrease = std::max(0, ceiling - mine->companyDefenderCount());
		quote.nextCapacity = ceiling;
		quote.effectDescription = "Protected Rogue capacity " + std::to_string(guardProgramCapacity(town, target)) + " -> " + std::to_string(ceiling);
	}
	return quote;
}
}
