/* Part of New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "GovernorFactionVisits.h"
#include "GovernorFactionPrograms.h"
#include "GovernorFactionProjects.h"
#include "GovernorProjectExpansion.h"
#include "CGHeroInstance.h"
#include "CGTownInstance.h"
#include "TownBuildingInstance.h"
#include "../bonuses/Bonus.h"
#include "../entities/building/CBuilding.h"
#include "../entities/faction/CTown.h"
#include "../json/JsonNode.h"

#include <functional>

namespace newHorizonsGovernors
{
namespace
{
const JsonNode & authoredReward(const TownRewardableBuildingInstance & building, size_t index)
{
	const auto & parameters = building.town->getTown()->buildings.at(building.getBuildingType())->rewardableObjectInfo.getParameters();
	return parameters["rewards"][index];
}

/// Rewrites each bonus of one type to the value computed from its authored value; bonuses are copied first
/// because configurations share them.
bool setBonuses(Rewardable::VisitInfo & info, const JsonNode & authored, BonusType type, const std::function<int(int)> & value,
	std::optional<int> turns = std::nullopt)
{
	bool changed = false;
	const auto & authoredBonuses = authored["bonuses"].Vector();
	for(size_t index = 0; index < info.reward.heroBonuses.size() && index < authoredBonuses.size(); ++index)
	{
		auto & bonus = info.reward.heroBonuses[index];
		const int target = value(static_cast<int>(authoredBonuses[index]["val"].Integer()));
		if(!bonus || bonus->type != type || (bonus->val == target && (!turns || bonus->turnsRemain == *turns)))
			continue;
		bonus = std::make_shared<Bonus>(*bonus);
		bonus->val = target;
		if(turns)
			bonus->turnsRemain = *turns;
		changed = true;
	}
	return changed;
}

bool reservoir(const TownRewardableBuildingInstance & building, Rewardable::Configuration & configuration)
{
	bool changed = false;
	for(auto & info : configuration.info)
	{
		const int grant = factionBufferReward(&building, info.reward.manaBuffer);
		if(grant == info.reward.manaBuffer)
			continue;
		info.reward.manaBuffer = grant;
		info.message = MetaString::createFromRawString("The Arcane Reservoir grants " + std::to_string(grant) + " Buffer Spell Points.");
		configuration.notVisitedTooltip = MetaString::createFromRawString("Available this week: +" + std::to_string(grant)
			+ " Buffer Spell Points for one visiting hero.");
		changed = true;
	}
	return changed;
}

bool orderOfFire(const TownRewardableBuildingInstance & building, Rewardable::Configuration & configuration)
{
	bool changed = false;
	const auto skill = PrimarySkill::SPELL_POWER.getNum();
	for(size_t index = 0; index < configuration.info.size(); ++index)
	{
		auto & reward = configuration.info[index].reward;
		const int authored = static_cast<int>(authoredReward(building, index)["primary"]["spellpower"].Integer());
		const int target = authored + fireAdeptsSpellPower(*building.town);
		if(authored <= 0 || reward.primary.size() <= static_cast<size_t>(skill) || reward.primary[skill] == target)
			continue;
		reward.primary[skill] = target;
		configuration.info[index].message = MetaString::createFromRawString(
			"The Order of Fire permanently increases this hero's Spell Power by " + std::to_string(target) + ".");
		changed = true;
	}
	return changed;
}

bool stables(const TownRewardableBuildingInstance & building, Rewardable::Configuration & configuration)
{
	const int morale = royalStablesMorale(*building.town);
	bool changed = false;
	for(size_t index = 0; index < configuration.info.size(); ++index)
	{
		auto & info = configuration.info[index];
		const size_t authored = authoredReward(building, index)["bonuses"].Vector().size();
		if(authored == 0 || info.reward.heroBonuses.size() < authored)
			continue;
		auto & movement = info.reward.heroBonuses.front();
		const bool extraMatches = morale > 0 ? info.reward.heroBonuses.size() == authored + 1 && info.reward.heroBonuses.back()->val == morale
			: info.reward.heroBonuses.size() == authored;
		if(movement->stacking == stablesMovementStacking() && extraMatches)
			continue;
		movement = std::make_shared<Bonus>(*movement);
		movement->stacking = stablesMovementStacking();
		info.reward.heroBonuses.resize(authored);
		std::string message = "The Stables grant this hero " + std::to_string(movement->val)
			+ "% maximum land Movement on every day until the end of the week.";
		if(morale > 0)
		{
			auto royal = std::make_shared<Bonus>(*movement);
			royal->type = BonusType::MORALE;
			royal->subtype = BonusSubtypeID();
			royal->valType = BonusValueType::ADDITIVE_VALUE;
			royal->val = morale;
			royal->stacking.clear();
			info.reward.heroBonuses.push_back(royal);
			message += " Royal Stables: +" + std::to_string(morale) + " Morale until the end of the week.";
		}
		info.message = MetaString::createFromRawString(message);
		changed = true;
	}
	return changed;
}

/// Ordinary bonus-value programs: the building's authored bonus of one type plus the program's increase.
bool scaledBonus(const TownRewardableBuildingInstance & building, Rewardable::Configuration & configuration, BonusType type,
	const std::function<int(int)> & value, const std::function<std::string(int)> & message,
	const std::function<std::optional<int>()> & turns = [] { return std::nullopt; })
{
	bool changed = false;
	for(size_t index = 0; index < configuration.info.size(); ++index)
	{
		auto & info = configuration.info[index];
		const auto & authored = authoredReward(building, index);
		if(!setBonuses(info, authored, type, value, turns()))
			continue;
		const auto & bonuses = authored["bonuses"].Vector();
		const auto found = std::ranges::find_if(info.reward.heroBonuses, [type](const auto & bonus) { return bonus && bonus->type == type; });
		if(found != info.reward.heroBonuses.end() && !bonuses.empty())
			info.message = MetaString::createFromRawString(message((*found)->val));
		changed = true;
	}
	return changed;
}

bool programBuilding(const TownRewardableBuildingInstance & building, Rewardable::Configuration & configuration)
{
	const auto & town = *building.town;
	const auto faction = town.getFactionID();
	const auto type = building.getBuildingType();
	if(faction == FactionID::INFERNO && type == BuildingID::SPECIAL_4)
		return orderOfFire(building, configuration);
	if(faction == FactionID::CASTLE && type == BuildingID::SPECIAL_2)
		return stables(building, configuration);
	if(faction == FactionID::FORTRESS && type == BuildingID::SPECIAL_2)
		return scaledBonus(building, configuration, BonusType::PERCENTAGE_DAMAGE_BOOST,
			[&town](int authored) { return authored + bloodRitesPercent(town); },
			[](int value) { return "The Blood Obelisk grants friendly creatures " + std::to_string(value)
				+ "% more physical damage for this hero's next combat."; });
	if(faction == FactionID::RAMPART && type == BuildingID::SPECIAL_2)
		return scaledBonus(building, configuration, BonusType::LUCK,
			[&town](int authored) { return pilgrimageLuck(town, authored); },
			[&town](int value)
			{
				const int combats = 1 + pilgrimageExtraCombats(town);
				return "The Fountain of Fortune grants this hero " + std::to_string(value) + " Luck for the next "
					+ (combats == 1 ? std::string("combat.") : std::to_string(combats) + " combats.");
			},
			[&town] { return std::optional<int>(pilgrimageExtraCombats(town)); });
	if(faction == FactionID::INFERNO && type == BuildingID::SPECIAL_3)
		return scaledBonus(building, configuration, BonusType::LUCK,
			[&town](int authored) { return authored - infernalPactLuck(town); },
			[](int value) { return "The Gates of Hell grant this hero Devilish Presence: until the end of the week, enemy creatures "
				"fighting this hero have " + std::to_string(value) + " Luck."; });
	if(faction == FactionID::STRONGHOLD && type == BuildingID::SPECIAL_3)
		return scaledBonus(building, configuration, BonusType::SIEGE_RATING,
			[&town](int authored) { return authored + ballistaCrewSiege(town); },
			[](int value) { return "The Ballista Yard permanently increases this hero's Siege by " + std::to_string(value) + "."; });
	return false;
}
}

std::optional<Rewardable::Configuration> factionVisitConfiguration(const TownRewardableBuildingInstance & building,
	const Rewardable::Configuration & current)
{
	auto updated = current;
	bool changed = reservoir(building, updated);
	if(building.town && building.town->cb && factionProgramsEnabled(*building.town->cb))
		changed = programBuilding(building, updated) || changed;
	return changed ? std::optional(updated) : std::nullopt;
}

void carryPilgrimageBlessing(CGHeroInstance & hero)
{
	std::vector<std::shared_ptr<Bonus>> carried;
	for(const auto & bonus : hero.getExportedBonusList())
		if(bonus && bonus->duration == BonusDuration::ONE_BATTLE && bonus->turnsRemain > 0 && bonus->type == BonusType::LUCK
			&& bonus->source == BonusSource::TOWN_STRUCTURE)
		{
			auto next = std::make_shared<Bonus>(*bonus);
			--next->turnsRemain;
			carried.push_back(next);
		}
	hero.removeBonusesRecursive(Bonus::OneBattle);
	for(const auto & bonus : carried)
		hero.addNewBonus(bonus);
}
}
