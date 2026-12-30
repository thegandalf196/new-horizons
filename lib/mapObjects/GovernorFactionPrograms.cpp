/* Part of New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "GovernorFactionPrograms.h"
#include "GovernorProjectExpansion.h"
#include "CGHeroInstance.h"
#include "CGTownInstance.h"
#include "../CPlayerState.h"
#include "../callback/IGameInfoCallback.h"

#include <array>

namespace newHorizonsGovernors
{
namespace
{
struct FactionProgram
{
	ProjectType type;
	FactionID faction;
	BuildingID building;
	const char * name;
};

const std::array factionPrograms = {
	FactionProgram{ProjectType::POST_HORSES, FactionID::CASTLE, BuildingID::SPECIAL_2, "Post Horses"},
	FactionProgram{ProjectType::ROYAL_STABLES, FactionID::CASTLE, BuildingID::SPECIAL_2, "Royal Stables"},
	FactionProgram{ProjectType::FOUNTAIN_PILGRIMAGE, FactionID::RAMPART, BuildingID::SPECIAL_2, "Fountain Pilgrimage"},
	FactionProgram{ProjectType::FIRE_ADEPTS, FactionID::INFERNO, BuildingID::SPECIAL_4, "Order of Fire Adepts"},
	FactionProgram{ProjectType::INFERNAL_PACT, FactionID::INFERNO, BuildingID::SPECIAL_3, "Infernal Pact"},
	FactionProgram{ProjectType::AMPLIFIER_ATTUNEMENT, FactionID::NECROPOLIS, BuildingID::SPECIAL_2, "Amplifier Attunement"},
	FactionProgram{ProjectType::PORTAL_ATTUNEMENT, FactionID::DUNGEON, BuildingID::SPECIAL_3, "Portal Attunement"},
	FactionProgram{ProjectType::WAR_SEMINARS, FactionID::DUNGEON, BuildingID::SPECIAL_4, "War Seminars"},
	FactionProgram{ProjectType::BALLISTA_CREWS, FactionID::STRONGHOLD, BuildingID::SPECIAL_3, "Ballista Crews"},
	FactionProgram{ProjectType::BLOOD_RITES, FactionID::FORTRESS, BuildingID::SPECIAL_2, "Blood Rites"},
	FactionProgram{ProjectType::PHOENIX_ROOKERY, FactionID::CONFLUX, BuildingID::DWELL_LVL_7, "Phoenix Rookery"},
};

const FactionProgram * programFor(ProjectType type)
{
	const auto found = std::ranges::find(factionPrograms, type, &FactionProgram::type);
	return found == factionPrograms.end() ? nullptr : &*found;
}

/// Permanent Spell Power that the program adds to the building's own. Its name differs from the
/// town's query: a town converts to a number, so a merged build would call this one for a town.
int fireAdeptsSpellPowerAtRank(int rank)
{
	return rank >= 3 ? 1 : 0;
}

std::string change(const std::string & what, int before, int after, const std::string & unit = "")
{
	return what + " " + std::to_string(before) + unit + " -> " + std::to_string(after) + unit + ".";
}

std::string programEffect(ProjectType type, int rank)
{
	switch(type)
	{
		case ProjectType::POST_HORSES:
			return change("Heroes starting the day on this town's claimed land outside the town: land Movement +",
				4 * (rank - 1), 4 * rank, "%") + " Does not stack with the Stables.";
		case ProjectType::ROYAL_STABLES:
			return change("Heroes receiving the Stables' Movement also gain Morale until the week ends: +", rank - 1, rank);
		case ProjectType::FOUNTAIN_PILGRIMAGE:
			return rank < 3 ? change("The Fountain's blessing lasts combats:", rank, rank + 1)
				: "The Fountain's blessing gives +3 Luck for its three combats.";
		case ProjectType::FIRE_ADEPTS:
			return change("Order of Fire training: extra permanent Spell Power +",
				fireAdeptsSpellPowerAtRank(rank - 1), fireAdeptsSpellPowerAtRank(rank)) + " Rank 3 gives +1.";
		case ProjectType::INFERNAL_PACT:
			return change("Devilish Presence: extra enemy Luck -", rank - 1, rank);
		case ProjectType::AMPLIFIER_ATTUNEMENT:
			return change("Necromancy Amplifier: extra raising +", 2 * (rank - 1), 2 * rank, " pp")
				+ " Attuned Amplifiers do not stack.";
		case ProjectType::PORTAL_ATTUNEMENT:
			return change("After a Portal of Summoning jump from this town, the hero keeps Movement:", 10 * (rank - 1), 10 * rank, "%");
		case ProjectType::WAR_SEMINARS:
			return change("Once a week, one hero here gains Experience toward the next level:", 4 * (rank - 1), 4 * rank, "%");
		case ProjectType::BALLISTA_CREWS:
			return change("Ballista Yard training: Siege +", 20 + 5 * (rank - 1), 20 + 5 * rank);
		case ProjectType::BLOOD_RITES:
			return change("Blood Obelisk blessing: physical damage +", 10 + 2 * (rank - 1), 10 + 2 * rank, "%");
		default:
			return change("Firebird and Phoenix growth +", rank - 1, rank, " per week");
	}
}

int rankOf(const CGTownInstance & town, ProjectType type)
{
	return activeFactionProgramRank(town, type);
}
}

bool factionProgramType(ProjectType type)
{
	return programFor(type) != nullptr;
}

bool retiredProjectType(const IGameInfoCallback & callback, ProjectType type)
{
	switch(type)
	{
		case ProjectType::RELAY_STABLES:
		case ProjectType::GATE_RELAY:
		case ProjectType::DESERT_WAYSTATIONS:
		case ProjectType::SNOW_ROADS:
		case ProjectType::STORMCLOUDS:
		case ProjectType::DEEP_PORTAL:
			return factionProgramsEnabled(callback);
		default:
			return false;
	}
}

bool factionProgramBuildingPresent(const CGTownInstance & town, ProjectType type)
{
	const auto * program = programFor(type);
	return program && town.getFactionID() == program->faction && town.hasBuilt(program->building);
}

int activeFactionProgramRank(const CGTownInstance & town, ProjectType type)
{
	return factionProgramBuildingPresent(town, type) ? activeExpansionRank(town, type) : 0;
}

const std::string & stablesMovementStacking()
{
	static const std::string key = "newHorizonsStablesMovement";
	return key;
}

int postHorsesPercent(const CGTownInstance & town)
{
	return 4 * rankOf(town, ProjectType::POST_HORSES);
}

int royalStablesMorale(const CGTownInstance & town)
{
	return rankOf(town, ProjectType::ROYAL_STABLES);
}

int pilgrimageExtraCombats(const CGTownInstance & town)
{
	return std::min(2, rankOf(town, ProjectType::FOUNTAIN_PILGRIMAGE));
}

int pilgrimageLuck(const CGTownInstance & town, int ordinary)
{
	return rankOf(town, ProjectType::FOUNTAIN_PILGRIMAGE) >= 3 ? std::max(ordinary, 3) : ordinary;
}

int fireAdeptsSpellPower(const CGTownInstance & town)
{
	return fireAdeptsSpellPowerAtRank(rankOf(town, ProjectType::FIRE_ADEPTS));
}

int infernalPactLuck(const CGTownInstance & town)
{
	return rankOf(town, ProjectType::INFERNAL_PACT);
}

int amplifierAttunementPoints(const IGameInfoCallback & callback, PlayerColor player)
{
	const auto * state = callback.getPlayerState(player, false);
	if(!state || !factionProgramsEnabled(callback))
		return 0;
	int best = 0;
	for(const auto * town : state->getTowns())
		best = std::max(best, rankOf(*town, ProjectType::AMPLIFIER_ATTUNEMENT));
	return 2 * best;
}

int portalAttunementPercent(const CGTownInstance & town)
{
	return 10 * rankOf(town, ProjectType::PORTAL_ATTUNEMENT);
}

int portalKeptMovement(const CGTownInstance & source, int remaining)
{
	return static_cast<int>(static_cast<int64_t>(std::max(0, remaining)) * portalAttunementPercent(source) / 100);
}

int portalKeptMovement(const CGHeroInstance & hero)
{
	const auto * source = hero.getVisitedTown();
	return source ? portalKeptMovement(*source, hero.movementPointsRemaining()) : 0;
}

int warSeminarPercent(const CGTownInstance & town)
{
	return 4 * rankOf(town, ProjectType::WAR_SEMINARS);
}

int ballistaCrewSiege(const CGTownInstance & town)
{
	return 5 * rankOf(town, ProjectType::BALLISTA_CREWS);
}

int bloodRitesPercent(const CGTownInstance & town)
{
	return 2 * rankOf(town, ProjectType::BLOOD_RITES);
}

int phoenixRookeryGrowth(const CGTownInstance & town, CreatureID creature)
{
	return creature == CreatureID(CreatureID::decode("core:firebird")) || creature == CreatureID(CreatureID::decode("core:phoenix"))
		? rankOf(town, ProjectType::PHOENIX_ROOKERY) : 0;
}
}

namespace newHorizonsGovernors::detail
{
std::optional<ProjectQuote> factionProgramQuote(const CGTownInstance & town, ProjectType type)
{
	const auto * program = programFor(type);
	if(!program || !factionProgramsEnabled(*town.cb) || !factionProgramBuildingPresent(town, type))
		return std::nullopt;
	auto quote = expansionRankQuote(town, type);
	if(!quote)
		return std::nullopt;
	quote->effectDescription = std::string(program->name) + ": " + programEffect(type, quote->targetLevel);
	if(type == ProjectType::PHOENIX_ROOKERY)
		quote->weeklyGrowthIncrease.emplace_back(CreatureID(CreatureID::decode("core:firebird")), 1);
	return quote;
}
}
