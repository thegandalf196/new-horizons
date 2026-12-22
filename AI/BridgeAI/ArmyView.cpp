/* Part of New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "ArmyView.h"
#include "../../lib/CCreatureHandler.h"
#include "../../lib/entities/hero/HardLeadershipAdmission.h"
#include "../../lib/entities/hero/NewHorizonsLeadership.h"
#include "../../lib/gameState/InfoAboutArmy.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/mapObjects/army/CStackInstance.h"

namespace bridge
{
namespace
{
namespace hard = newHorizonsHeroes::hardLeadership;

JsonNode emptyList()
{
	JsonNode node;
	node.setType(JsonNode::JsonType::DATA_VECTOR);
	return node;
}
}

JsonNode armyView(const CCreatureSet & army, const CGHeroInstance * commander)
{
	auto rows = emptyList();
	const bool capped = commander && hard::active(*commander);
	const auto slots = hard::slotsOf(army);
	for(const auto & [slot, stack] : army.Slots())
	{
		JsonNode row;
		row["slot"] = number(int64_t{slot.getNum()});
		row["creature"] = JsonNode(shortKey(stack->getCreatureID().toCreature()->getJsonKey()));
		row["count"] = number(int64_t{stack->getCount()});
		if(capped)
		{
			const auto maximum = hard::maximum(*commander, stack->getCreatureID(), slots);
			row["max"] = number(maximum);
			if(stack->getCount() > maximum)
				row["over_limit"] = JsonNode(true); // Kept, but this stack takes in no more troops.
		}
		else if(commander)
		{
			const auto readout = newHorizonsHeroes::leadershipStackReadout(commander, stack->getCreatureID(), stack->getCount());
			if(readout.penaltyApplies() && readout.efficiency < 1)
			{
				row["full_efficiency_up_to"] = number(readout.capacity);
				row["efficiency_percent"] = number(static_cast<int64_t>(readout.efficiency * 100));
			}
		}
		rows.Vector().push_back(std::move(row));
	}
	return rows;
}

std::string band(int quantityId)
{
	return quantityId > 0 ? CCreature::getQuantityRangeStringForId(static_cast<CCreature::CreatureQuantityId>(quantityId)) : "?";
}

std::pair<int, int> bandLimits(int quantityId)
{
	const auto range = band(quantityId);
	const int low = std::atoi(range.c_str());
	const auto dash = range.find('-');
	return {low, dash == std::string::npos ? 2 * std::max(low, 1) : std::atoi(range.c_str() + dash + 1)};
}

JsonNode foreignArmyView(const ArmyDescriptor & army)
{
	auto rows = emptyList();
	for(const auto & [slot, stack] : army)
	{
		if(!stack.getCreature())
			continue;
		JsonNode row;
		row["creature"] = JsonNode(shortKey(stack.getCreature()->getJsonKey()));
		if(army.isDetailed)
			row["count"] = number(int64_t{stack.getCount()});
		else
			row["band"] = JsonNode(band(stack.getCount()));
		rows.Vector().push_back(std::move(row));
	}
	return rows;
}

JsonNode armyFit(const CArmedInstance & from, const CGHeroInstance & to)
{
	const bool capped = hard::active(to);
	const auto receiving = hard::slotsOf(to);
	JsonNode answer;
	answer["limited"] = JsonNode(capped);
	answer["stacks"] = emptyList();
	for(const auto & [slot, stack] : from.Slots())
	{
		JsonNode row;
		row["slot"] = number(int64_t{slot.getNum()});
		row["creature"] = JsonNode(shortKey(stack->getCreatureID().toCreature()->getJsonKey()));
		row["count"] = number(int64_t{stack->getCount()});
		int64_t fits = 0;
		if(capped)
		{
			// Each stack is judged on its own against the army as it stands now.
			const hard::IntakeRow incoming{stack->getCreatureID(), stack->getCount()};
			fits = hard::planIntake(to, receiving, std::span(&incoming, 1), hard::IntakeMode::PARTIAL,
				hard::Distribution::SPREAD).total();
		}
		else if(to.getSlotFor(stack->getCreatureID()).validSlot())
			fits = stack->getCount();
		row["fits"] = number(fits);
		answer["stacks"].Vector().push_back(std::move(row));
	}
	return answer;
}
}
