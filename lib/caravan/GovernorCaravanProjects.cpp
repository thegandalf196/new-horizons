/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "GovernorCaravanProjects.h"
#include "../CPlayerState.h"
#include "../callback/IGameInfoCallback.h"
#include "../gameState/CGameState.h"
#include "../gameState/RememberedMap.h"
#include "../mapObjects/CGTownInstance.h"
#include "../mapping/CMap.h"

namespace
{
using namespace newHorizonsGovernors;

bool workingGate(const CGTownInstance & town)
{
	return town.getFactionID() == FactionID::INFERNO && town.hasBuilt(BuildingSubID::CASTLE_GATE)
		&& caravans::isTownGarrisonAvailable(town);
}

bool hasProjectBuilding(const CGTownInstance & town, ProjectType type)
{
	if(type == ProjectType::RELAY_STABLES)
		return town.getFactionID() == FactionID::CASTLE && town.hasBuilt(BuildingID::SPECIAL_2);
	return type != ProjectType::GATE_RELAY || workingGate(town);
}

int activeRank(const CGTownInstance & town, ProjectType type)
{
	return projectTracksEnabled(*town.cb) && hasProjectBuilding(town, type) && canWorkOnProject(town)
		? std::clamp(currentLevel(town, type), 0, 5) : 0;
}

int supportRank(const CGTownInstance & town)
{
	int result = 0;
	for(const auto type : {ProjectType::DESERT_WAYSTATIONS, ProjectType::SNOW_ROADS,
		ProjectType::RELAY_STABLES})
		result = std::max(result, activeRank(town, type));
	return result;
}

int absoluteWeek(const CGameState & state)
{
	const auto calendar = state.getCalendar();
	return std::max(0, calendar.getCurrentDay() - 1) / calendar.getDaysInWeek();
}

const CGTownInstance * sponsorFor(const CGameState & state, const caravans::Journey & journey)
{
	const auto * origin = state.getObj(journey.origin, false);
	if(!origin || origin->getOwner() != journey.owner)
		return nullptr;
	if(const auto * town = dynamic_cast<const CGTownInstance *>(origin))
		return town;
	if(!caravans::isExternalDwelling(dynamic_cast<const CGDwelling *>(origin)))
		return nullptr;
	const auto claim = state.getMap().governorJurisdictionTown(origin->visitablePos());
	const auto * town = claim == ObjectInstanceID::NONE ? nullptr : state.getTown(claim);
	return town && town->getOwner() == journey.owner ? town : nullptr;
}

const CGTownInstance * activeSponsor(const CGameState & state, const caravans::Journey & journey)
{
	if(!journey.hasGovernorSupport())
		return nullptr;
	const auto * town = state.getTown(journey.governorSponsor);
	return town && town->getOwner() == journey.owner && projectTracksEnabled(*town->cb)
		&& canWorkOnProject(*town) ? town : nullptr;
}

bool gateLink(const CGameState & state, const CGTownInstance & source, const caravans::Journey & journey)
{
	const auto * target = state.getTown(journey.destination);
	return target && target != &source && target->getOwner() == journey.owner
		&& source.getOwner() == journey.owner && workingGate(source) && workingGate(*target)
		&& state.isVisibleFor(source.visitablePos(), journey.owner)
		&& state.isVisibleFor(target->visitablePos(), journey.owner);
}
}

namespace newHorizonsGovernors
{
bool caravanProjectType(ProjectType type)
{
	return type == ProjectType::DESERT_WAYSTATIONS || type == ProjectType::SNOW_ROADS
		|| type == ProjectType::RELAY_STABLES || type == ProjectType::GATE_RELAY;
}

std::optional<ProjectQuote> caravanProjectQuote(const CGTownInstance & town, ProjectType type)
{
	if(!projectTracksEnabled(*town.cb) || !caravanProjectType(type) || !hasProjectBuilding(town, type))
		return std::nullopt;
	const auto & map = town.cb->gameState().getMap();
	int eligible = 0;
	if(type == ProjectType::DESERT_WAYSTATIONS || type == ProjectType::SNOW_ROADS)
	{
		const TerrainId terrain = type == ProjectType::DESERT_WAYSTATIONS ? ETerrainId::SAND : ETerrainId::SNOW;
		for(const auto & tile : map.governorJurisdictionTiles(town.id))
			eligible += map.getTile(tile).getTerrainID() == terrain && map.getTile(tile).getTerrain()->isPassable();
		if(eligible == 0)
			return std::nullopt;
	}
	const int rank = currentLevel(town, type) + 1;
	if(rank < 1 || rank > 5)
		return std::nullopt;
	ProjectQuote quote;
	quote.targetLevel = rank;
	quote.eligibleTiles = eligible;
	quote.requiredWork = (400 + 200LL * rank) * WORK_SCALE;
	quote.cost[GameResID::GOLD] = 1500 * rank;
	quote.cost[GameResID::WOOD] = 3 * rank;
	quote.cost[GameResID::ORE] = 3 * rank;
	if(type == ProjectType::GATE_RELAY)
	{
		quote.cost[GameResID::MERCURY] = rank;
		quote.effectDescription = "Gate Relay: " + std::to_string(rank)
			+ " Caravan departures per week between owned working Castle Gates. Arrival at the next dawn.";
	}
	else if(type == ProjectType::RELAY_STABLES)
		quote.effectDescription = "Relay Stables: +" + std::to_string(50 * rank)
			+ " daily Caravan Movement for " + std::to_string(2 * rank) + " supported dispatches per week.";
	else
		quote.effectDescription = std::to_string(20 * rank) + "% of the "
			+ (type == ProjectType::DESERT_WAYSTATIONS ? "Sand" : "Snow")
			+ " Caravan penalty removed inside this district, capped at ordinary terrain cost. "
			+ std::to_string(2 * rank) + " supported dispatches per week, shared with local Caravan projects.";
	return quote;
}
}

namespace caravans
{
void reserveGovernorDispatch(const CGameState & state, Journey & journey, GovernorDispatchState & reservations)
{
	journey.governorSponsor = ObjectInstanceID::NONE;
	journey.governorSupportWeek = -1;
	journey.governorGateRelay = false;
	const auto * sponsor = sponsorFor(state, journey);
	if(!sponsor || !projectTracksEnabled(*sponsor->cb))
		return;
	const int week = absoluteWeek(state);
	auto previous = reservations.find(sponsor->id);
	GovernorDispatchReceipt receipt{journey.owner, week, 0, 0};
	if(previous != reservations.end() && previous->second.week == week)
		receipt = previous->second;
	receipt.owner = journey.owner;
	const int gateRank = activeRank(*sponsor, ProjectType::GATE_RELAY);
	const bool gateRelay = journey.origin == sponsor->id && receipt.gates < gateRank
		&& gateLink(state, *sponsor, journey);
	const int rank = std::max(supportRank(*sponsor), gateRelay ? gateRank : 0);
	if(rank == 0 || receipt.supported >= 2 * rank)
		return;
	journey.governorSponsor = sponsor->id;
	journey.governorSupportWeek = week;
	journey.governorGateRelay = gateRelay;
	++receipt.supported;
	receipt.gates += journey.governorGateRelay;
	reservations.insert_or_assign(sponsor->id, receipt);
}

int governorDailyMovement(const CGameState & state, const Journey & journey)
{
	const auto * sponsor = activeSponsor(state, journey);
	const int bonus = sponsor ? 50 * activeRank(*sponsor, ProjectType::RELAY_STABLES) : 0;
	return static_cast<int>(std::min<int64_t>(std::numeric_limits<int>::max(),
		static_cast<int64_t>(state.getCaravanSettings().dailyMovement) + bonus));
}

std::optional<std::vector<CaravanRouteStep>> governorRoute(
	const CGameState & state, const Journey & journey, const IGameInfoCallback & known)
{
	const int movement = governorDailyMovement(state, journey);
	const auto * sponsor = activeSponsor(state, journey);
	const auto * destination = state.getTown(journey.destination);
	if(!destination)
		return std::nullopt;
	if(journey.governorGateRelay && sponsor && journey.origin == sponsor->id
		&& journey.position == sponsor->visitablePos() && activeRank(*sponsor, ProjectType::GATE_RELAY) > 0
		&& gateLink(state, *sponsor, journey))
		return std::vector<CaravanRouteStep>{{destination->visitablePos(), movement}};
	return findCaravanRoute(state, journey.owner, journey.position, destination->visitablePos(), movement,
		sponsor ? sponsor->id : ObjectInstanceID::NONE, &known);
}

std::optional<std::vector<CaravanRouteStep>> plannedRoute(const CGameState & state, const Journey & journey)
{
	const auto * team = state.rememberedObjects.answers() && journey.owner.isValidPlayer() ? state.getPlayerTeam(journey.owner) : nullptr;
	if(!team)
		return governorRoute(state, journey, state);
	return governorRoute(state, journey, state.rememberedObjects.mapOf(team->id));
}

int governorTerrainCost(const CGameState & state, ObjectInstanceID sponsorID, PlayerColor owner,
	int3 position, int original, int ordinary)
{
	if(sponsorID == ObjectInstanceID::NONE || original <= ordinary
		|| state.getMap().governorJurisdictionTown(position) != sponsorID)
		return original;
	const auto * sponsor = state.getTown(sponsorID);
	if(!sponsor || sponsor->getOwner() != owner)
		return original;
	const auto terrain = state.getMap().getTile(position).getTerrainID();
	const auto type = terrain == ETerrainId::SAND ? ProjectType::DESERT_WAYSTATIONS : ProjectType::SNOW_ROADS;
	if(terrain != ETerrainId::SAND && terrain != ETerrainId::SNOW)
		return original;
	const int rank = activeRank(*sponsor, type);
	return original - (original - ordinary) * rank / 5;
}

bool validGovernorJourney(const Journey & journey)
{
	return journey.hasGovernorSupport() ? journey.governorSponsor.getNum() >= 0 && journey.governorSupportWeek >= 0
		: journey.governorSupportWeek == -1 && !journey.governorGateRelay;
}

void validateGovernorDispatchState(const CGameState & state)
{
	for(const auto & [id, journey] : state.caravans)
		if(journey.hasGovernorSupport() && (!state.getTown(journey.governorSponsor)
			|| journey.governorSupportWeek > absoluteWeek(state)))
			throw std::runtime_error("Invalid saved Governor Caravan sponsor or dispatch week");
	for(const auto & [townID, receipt] : state.caravanGovernorDispatches)
		if(!state.getTown(townID) || !receipt.owner.isValidPlayer() || !state.getPlayerState(receipt.owner, false)
			|| receipt.week < 0 || receipt.week > absoluteWeek(state)
			|| receipt.supported < 0 || receipt.supported > 10 || receipt.gates < 0
			|| receipt.gates > 5 || receipt.gates > receipt.supported)
			throw std::runtime_error("Invalid Governor Caravan dispatch receipt");
}
}
