/* Part of VCMI engine; GNU General Public License v2.0 or later. */
#include "StdInc.h"
#include "CMap.h"
#include "GovernorRules.h"
#include "../IGameSettings.h"
#include "../mapObjects/CGTownInstance.h"
#include "../mapObjects/GovernorsMatchOption.h"
#include "../json/JsonNode.h"

namespace
{
bool governorClaimWithin(const governors::JurisdictionTown & town, const int3 & tile)
{
	const int64_t dx = static_cast<int64_t>(tile.x) - town.anchor.x;
	const int64_t dy = static_cast<int64_t>(tile.y) - town.anchor.y;
	const int64_t radius = town.initialRadius + town.expansions;
	return tile.z == town.anchor.z && dx * dx + dy * dy <= radius * radius;
}

void claimReach(const CMap & map, governors::Jurisdiction & state, ObjectInstanceID id)
{
	const auto & town = state.towns.at(id);
	const int radius = town.initialRadius + town.expansions;
	for(int y = std::max(0, town.anchor.y - radius); y <= std::min(map.height - 1, town.anchor.y + radius); ++y)
		for(int x = std::max(0, town.anchor.x - radius); x <= std::min(map.width - 1, town.anchor.x + radius); ++x)
		{
			const int3 tile(x, y, town.anchor.z);
			if(governorClaimWithin(town, tile))
				state.claims.try_emplace(tile, id);
		}
}
}

void CMap::initializeGovernorJurisdiction()
{
	const auto setting = EGameSettings::TOWNS_GOVERNORS;
	const bool enabled = getSettings().getBoolean(setting);
	overrideGameSetting(setting, JsonNode(enabled));
	JsonNode rules = getSettings().getValue(EGameSettings::TOWNS_GOVERNOR_RULES);
	if(!enabled)
	{
		// Without Governors only the Hall rules could still apply; the named
		// policy keeps vanilla Halls unless the owner chooses otherwise.
		JsonNode hallRules;
		hallRules.Struct();
		if(newHorizonsGovernors::GOVERNORS_OFF_KEEPS_REDUCED_HALLS)
			for(const auto key : {"hallIncomePercent", "hallCostPercent"})
				if(!rules[key].isNull())
					hallRules[key] = rules[key];
		rules = std::move(hallRules);
	}
	governors::validateRules(rules, true);
	overrideGameSetting(EGameSettings::TOWNS_GOVERNOR_RULES, rules);
	if(!enabled || governorJurisdiction.initialized)
		return;

	governors::Jurisdiction candidate;
	candidate.initialized = true;
	candidate.maximumExpansions = rules["projectTrackVersion"].isNull() ? 3 : 5;
	if(!rules["maximumExpansions"].isNull())
		candidate.maximumExpansions = static_cast<int>(rules["maximumExpansions"].Integer());
	for(const auto * town : getObjects<CGTownInstance>())
	{
		const auto anchor = town->visitablePos();
		if(!isInTheMap(anchor))
			throw std::runtime_error("Governor town entrance lies outside the map");
		const auto fort = static_cast<size_t>(town->fortLevel());
		const int radius = rules["initialRadii"].isNull() ? 5 + 2 * static_cast<int>(fort)
			: static_cast<int>(rules["initialRadii"].Vector().at(fort).Integer());
		candidate.towns.emplace(town->id, governors::JurisdictionTown{anchor, radius, 0});
	}
	// Reserve all entrances before any disk is allocated. Map iteration uses stable IDs.
	for(const auto & [id, town] : candidate.towns)
		if(!candidate.claims.emplace(town.anchor, id).second)
			throw std::runtime_error("Governor towns share an administrative entrance");
	for(const auto & [id, town] : candidate.towns)
		claimReach(*this, candidate, id);
	governorJurisdiction = std::move(candidate);
}

ObjectInstanceID CMap::governorJurisdictionTown(const int3 & tile) const
{
	const auto found = governorJurisdiction.claims.find(tile);
	return found == governorJurisdiction.claims.end() ? ObjectInstanceID::NONE : found->second;
}

std::vector<int3> CMap::governorJurisdictionTiles(ObjectInstanceID town) const
{
	std::vector<int3> result;
	const auto found = governorJurisdiction.towns.find(town);
	if(found == governorJurisdiction.towns.end())
		return result;
	const auto & reach = found->second;
	const int radius = reach.initialRadius + reach.expansions;
	for(int y = std::max(0, reach.anchor.y - radius); y <= std::min(height - 1, reach.anchor.y + radius); ++y)
		for(int x = std::max(0, reach.anchor.x - radius); x <= std::min(width - 1, reach.anchor.x + radius); ++x)
		{
			const int3 tile(x, y, reach.anchor.z);
			if(governorJurisdictionTown(tile) == town)
				result.push_back(tile);
		}
	std::ranges::sort(result);
	return result;
}

int CMap::governorJurisdictionExpansion(ObjectInstanceID town) const
{
	const auto found = governorJurisdiction.towns.find(town);
	return found == governorJurisdiction.towns.end() ? -1 : found->second.expansions;
}

bool CMap::canExpandGovernorJurisdiction(ObjectInstanceID town) const
{
	const int expansions = governorJurisdictionExpansion(town);
	return getSettings().getBoolean(EGameSettings::TOWNS_GOVERNORS)
		&& dynamic_cast<const CGTownInstance *>(getObject(town))
		&& expansions >= 0 && expansions < governorJurisdiction.maximumExpansions;
}

bool CMap::canGovernorJurisdictionClaimNext(ObjectInstanceID town, const int3 & tile) const
{
	if(!canExpandGovernorJurisdiction(town) || !isInTheMap(tile)
		|| governorJurisdictionTown(tile) != ObjectInstanceID::NONE)
		return false;
	auto nextReach = governorJurisdiction.towns.at(town);
	++nextReach.expansions;
	return governorClaimWithin(nextReach, tile);
}

bool CMap::expandGovernorJurisdiction(ObjectInstanceID town)
{
	if(!canExpandGovernorJurisdiction(town))
		return false;
	// Prepare allocations before installing the authoritative transition.
	auto candidate = governorJurisdiction;
	++candidate.towns.at(town).expansions;
	claimReach(*this, candidate, town);
	governorJurisdiction = std::move(candidate);
	return true;
}

void CMap::refreshGovernorJurisdiction(ObjectInstanceID id)
{
	const auto & rules = getSettings().getValue(EGameSettings::TOWNS_GOVERNOR_RULES);
	if(!getSettings().getBoolean(EGameSettings::TOWNS_GOVERNORS) || (rules["projectTrackVersion"].isNull() || rules["projectTrackVersion"].Integer() != 2))
		return;
	const auto found = governorJurisdiction.towns.find(id);
	const auto * town = dynamic_cast<const CGTownInstance *>(getObject(id));
	if(found == governorJurisdiction.towns.end() || !town)
		return;
	const auto fort = static_cast<size_t>(town->fortLevel());
	const int radius = rules["initialRadii"].isNull() ? 5 + 2 * static_cast<int>(fort)
		: static_cast<int>(rules["initialRadii"].Vector().at(fort).Integer());
	if(radius <= found->second.initialRadius)
		return;
	auto candidate = governorJurisdiction;
	candidate.towns.at(id).initialRadius = radius;
	claimReach(*this, candidate, id);
	governorJurisdiction = std::move(candidate);
}

void CMap::validateGovernorJurisdictionSerialization(bool supported) const
{
	const bool enabled = getSettings().getBoolean(EGameSettings::TOWNS_GOVERNORS);
	governors::validateRules(getSettings().getValue(EGameSettings::TOWNS_GOVERNOR_RULES), supported || !enabled);
	if(governorJurisdiction.maximumExpansions < 0 || governorJurisdiction.maximumExpansions > (!getSettings().getValue(EGameSettings::TOWNS_GOVERNOR_RULES)["projectTrackVersion"].isNull() ? 5 : 3))
		throw std::runtime_error("Invalid Governor expansion cap");
	if(!supported && (enabled || !governorJurisdiction.empty()))
		throw std::runtime_error("Governors require save format 1183");
	if(!governorJurisdiction.empty() && (!enabled || !governorJurisdiction.initialized))
		throw std::runtime_error("Governor claims require initialized captured rules");
	for(const auto & [id, town] : governorJurisdiction.towns)
	{
		if(id.getNum() < 0 || static_cast<size_t>(id.getNum()) >= objects.size() || !isInTheMap(town.anchor) || town.initialRadius < 1 || town.initialRadius > 32
			|| town.expansions < 0 || town.expansions > governorJurisdiction.maximumExpansions
			|| governorJurisdictionTown(town.anchor) != id)
			throw std::runtime_error("Invalid captured Governor town jurisdiction");
	}
	for(const auto & [tile, id] : governorJurisdiction.claims)
	{
		const auto town = governorJurisdiction.towns.find(id);
		if(!isInTheMap(tile) || town == governorJurisdiction.towns.end() || !governorClaimWithin(town->second, tile))
			throw std::runtime_error("Invalid Governor tile claim");
	}
}
