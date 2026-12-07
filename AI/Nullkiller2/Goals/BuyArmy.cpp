/*
* BuyArmy.cpp, part of VCMI engine
*
* Authors: listed in file AUTHORS in main folder
*
* License: GNU General Public License v2.0 or later
* Full text of license available in license.txt file, in main folder
*
*/
#include "../StdInc.h"
#include "BuyArmy.h"
#include "../Helpers/LeadershipEvaluation.h"
#include "../GovernorRecruitmentAI.h"
#include "../../../lib/entities/hero/NewHorizonsLeadership.h"
#include "../../../lib/entities/hero/HardLeadershipAdmission.h"
#include "../../../lib/mapObjects/CGHeroInstance.h"
#include "../../../lib/mapObjects/CGTownInstance.h"
#include "../../../lib/spells/NewHorizonsMagic.h"
#include "../AIGateway.h"
#include "../Engine/Nullkiller.h"


namespace NK2AI
{

using namespace Goals;

namespace
{
struct RecruitmentCandidate
{
	const CGDwelling * source = nullptr;
	ObjectInstanceID portalTownId = ObjectInstanceID::NONE;
	creInfo creature;
	bool selectsPortal = false;
};

std::vector<RecruitmentCandidate> buildRecruitmentCandidates(
	AIGateway * aiGw, const CGTownInstance * town, int objid)
{
	auto armyToBuy = aiGw->nullkiller->armyManager->getArmyAvailableToBuy(town->getUpperArmy(), town);
	std::vector<RecruitmentCandidate> candidates;
	candidates.reserve(armyToBuy.size());
	for(const auto & creature : armyToBuy)
	{
		// The legacy extra town row is not Portal stock. Portal candidates below
		// are scored directly from the real selected external dwelling.
		if(newHorizonsMagic::rulesActive(aiGw->cc->getMagicRules()) && creature.level >= 0
			&& static_cast<size_t>(creature.level) >= town->getTown()->creatures.size())
			continue;
		candidates.push_back({town, ObjectInstanceID::NONE, creature});
	}
	const auto governed = governedRecruitmentDwellings(*aiGw, *town);
	for(const auto * source : governed)
		for(const auto & creature : aiGw->nullkiller->armyManager->getArmyAvailableToBuy(town->getUpperArmy(), source))
			candidates.push_back({source, town->id, creature});

	const auto * portalDwelling = aiGw->getBestPortalRecruitmentDwelling(town, town->getUpperArmy());
	if(portalDwelling && !vstd::contains(governed, portalDwelling))
	{
		auto portalArmy = aiGw->nullkiller->armyManager->getArmyAvailableToBuy(
			town->getUpperArmy(), portalDwelling);
		for(const auto & creature : portalArmy)
		{
			if(objid != CreatureID::NONE && creature.creID.getNum() != objid)
				continue;
			candidates.push_back({portalDwelling, town->id, creature, true});
		}
	}
	return candidates;
}
}

bool BuyArmy::operator==(const BuyArmy & other) const
{
	return town == other.town && objid == other.objid;
}

std::string BuyArmy::toString() const
{
	return "Buy army at " + town->getNameTextID();
}

void BuyArmy::accept(AIGateway * aiGw)
{
	// Muster consumes the town's weekly recruitment action.  Wait for the
	// authoritative stock/marker packets before planning ordinary purchases;
	// otherwise this same goal can buy the pre-Muster pool in the same turn.
	if(aiGw->hasPendingMuster(town))
	{
		logAi->debug("Deferring BuyArmy at town %s until its Muster result is replicated", town->getNameTextID());
		return;
	}

	ui64 valueBought = 0;
	//buy the stacks with largest AI value

	auto upgradeSuccessful = aiGw->makePossibleUpgrades(town);

	auto candidates = buildRecruitmentCandidates(aiGw, town, objid);
	bool portalSourceSelectionSubmitted = false;

	if(candidates.empty())
	{
		if(upgradeSuccessful)
			return;

		throw cannotFulfillGoalException("No creatures to buy.");
	}

	std::stable_sort(candidates.begin(), candidates.end(), [](const RecruitmentCandidate & left, const RecruitmentCandidate & right)
	{
		return left.creature.creID.toCreature()->getAIValue() > right.creature.creID.toCreature()->getAIValue();
	});

	for(auto & candidate : candidates)
	{
		if(valueBought >= value)
			break;

		auto res = aiGw->cc->getResourceAmount();
		auto & ci = candidate.creature;

		if(objid != CreatureID::NONE && ci.creID.getNum() != objid)
			continue;

		const auto * hero = dynamic_cast<const CGHeroInstance *>(town->getUpperArmy());
		ci.count = candidate.source->getRecruitmentAmount(ci.creID, res, ci.count, hero);
		if(hero && hero->getArmyCommand())
		{
			if(!newHorizonsHeroes::planCommandRecruitment(*hero,
				newHorizonsHeroes::commandArmySlots(*hero), ci.creID, ci.count)) continue;
			if(candidate.selectsPortal && !portalSourceSelectionSubmitted)
			{
				aiGw->selectPortalRecruitmentDwelling(town, candidate.source);
				portalSourceSelectionSubmitted = true;
			}
			aiGw->cc->recruitCreatures(candidate.source, hero, ci.creID, ci.count, ci.level, candidate.portalTownId);
			valueBought = leadershipAI::addPower(valueBought,
				static_cast<uint64_t>(ci.count) * ci.creID.toCreature()->getAIValue());
			continue;
		}
		const auto capacity = hero ? hero->getLeadershipSlotCapacity(ci.creID) : std::nullopt;
		SlotID recruitmentDestination = newHorizonsHeroes::recruitmentSlot(
			town->getUpperArmy(), ci.creID, ci.count);
		auto capToRecruitmentDestination = [&]()
		{
			if(hero && newHorizonsHeroes::hardLeadership::active(*hero))
			{
				// The exact single-destination amount the server's planner admits.
				ci.count = static_cast<int>(newHorizonsHeroes::hardLeadership::admissibleRecruitment(*hero,
					newHorizonsHeroes::hardLeadership::slotsOf(*hero), ci.creID, ci.count));
				return;
			}
			if(!capacity)
				return;
			if(!recruitmentDestination.validSlot())
			{
				const int64_t emptySlotHeadroom = std::max<int64_t>(0, capacity->maximum);
				ci.count = static_cast<int>(std::min<int64_t>(ci.count, emptySlotHeadroom));
				return;
			}

			const int64_t alreadyPresent = town->getUpperArmy()->hasStackAtSlot(recruitmentDestination)
				? town->getUpperArmy()->getStackCount(recruitmentDestination)
				: 0;
			const int64_t headroom = std::max<int64_t>(0,
				static_cast<int64_t>(capacity->maximum) - alreadyPresent);
			ci.count = static_cast<int>(std::min<int64_t>(
				ci.count, std::min<int64_t>(headroom, std::numeric_limits<int>::max())));
		};
		capToRecruitmentDestination();

		if(ci.count)
		{
			if (needsFreeSlotToRecruit(town->getUpperArmy(), ci.creID))
			{
				SlotID lowestValueSlot;
				int lowestValue = std::numeric_limits<int>::max();
				for (const auto & slot : town->getUpperArmy()->Slots())
				{
					if (slot.second->getCreatureID() != CreatureID::NONE)
					{
						int currentStackMarketValue =
							slot.second->getCreatureID().toCreature()->getFullRecruitCost().marketValue() * slot.second->getCount();

						if (slot.second->getCreatureID().toCreature()->getFactionID() == town->getFactionID())
							continue;

						if (currentStackMarketValue < lowestValue)
						{
							lowestValue = currentStackMarketValue;
							lowestValueSlot = slot.first;
						}
					}
				}
				if (lowestValueSlot.validSlot())
				{
					aiGw->cc->dismissCreature(town->getUpperArmy(), lowestValueSlot);
				}
			}
			recruitmentDestination = newHorizonsHeroes::recruitmentSlot(
				town->getUpperArmy(), ci.creID, ci.count);
			capToRecruitmentDestination();
			if (ci.count > 0 && (town->getUpperArmy()->stacksCount() < GameConstants::ARMY_SIZE
				|| recruitmentDestination.validSlot())) //It is possible we don't scrap despite we wanted to due to not scrapping stacks that fit our faction
			{
				if(candidate.selectsPortal && !portalSourceSelectionSubmitted)
				{
					aiGw->selectPortalRecruitmentDwelling(town, candidate.source);
					portalSourceSelectionSubmitted = true;
				}
				aiGw->cc->recruitCreatures(candidate.source, town->getUpperArmy(), ci.creID, ci.count, ci.level,
					candidate.portalTownId);
				valueBought = leadershipAI::addPower(valueBought,
					static_cast<uint64_t>(ci.count) * ci.creID.toCreature()->getAIValue());
			}
		}
	}

	if(!valueBought)
	{
		throw cannotFulfillGoalException("No creatures to buy.");
	}

	if(town->getVisitingHero() && !town->getGarrisonHero())
	{
		aiGw->moveHeroToTile(town->visitablePos(), HeroPtr(town->getVisitingHero(), aiGw->cc.get()));
	}
}

}
