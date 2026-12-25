/*
 * Part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 */
#include "StdInc.h"
#include "CGDwelling.h"
#include "CGHeroInstance.h"
#include "CGTownInstance.h"
#include "NewHorizonsEstates.h"
#include "EstatesRecruitmentQuote.h"
#include "EstatesArtifactQuote.h"
#include "NewHorizonsEstatesPolicy.h"
#include "TownSpecialization.h"
#include "../CCreatureHandler.h"

namespace
{
int townRecruitGoldDiscountPercent(const CGDwelling & dwelling, const CCreature * definition)
{
	if(definition && definition->warMachine != ArtifactID::NONE)
		return 0;
	const auto * town = dynamic_cast<const CGTownInstance *>(&dwelling);
	if(!town)
		return 0;
	if(const auto specialty = newHorizonsTowns::specializationRule(*town);
		specialty && specialty->recruitDiscountPercent > 0)
		return std::min(100, specialty->recruitDiscountPercent);
	return 0;
}

TResources applyRecruitGoldDiscount(TResources cost, int percent)
{
	if(percent <= 0 || cost[EGameResID::GOLD] <= 0)
		return cost;
	const int remaining = 100 - percent;
	const int64_t base = cost[EGameResID::GOLD];
	cost[EGameResID::GOLD] = static_cast<TResource>(base / 100 * remaining + (base % 100 * remaining + 99) / 100);
	return cost;
}
}

TResources CGDwelling::getRecruitmentCost(CreatureID creatureId) const
{
	const auto * creature = creatureId.toCreature();
	if(!creature)
		return {};

	if((ID == Obj::CREATURE_GENERATOR1 || ID == Obj::CREATURE_GENERATOR4) && creature->getLevel() == 1)
		return {};

	return creature->getFullRecruitCost();
}

TResources CGDwelling::getTotalRecruitmentCost(CreatureID creature, int32_t amount, const CGHeroInstance * buyer,
	const newHorizonsEstates::ConscriptionLedger * projectedLedger) const
{
	const auto * definition = creature.toCreature();
	if(buyer && definition && definition->warMachine != ArtifactID::NONE
		&& newHorizonsEstates::usesRevisedPolicy(buyer->getPerkState().getRules()))
	{
		if(amount > 1)
			throw std::runtime_error("Only one machine artifact may be purchased at a time");
		const auto base = newHorizonsEstates::recruitmentCost(getRecruitmentCost(creature), amount, false);
		return newHorizonsEstates::artifactPurchaseQuote(base, buyer).cost;
	}
	const int townDiscount = townRecruitGoldDiscountPercent(*this, definition);
	const auto specialty = newHorizonsEstates::recruitmentSpecialtyDiscount(buyer, creature);
	TResources cost;
	if(newHorizonsEstates::usesRecruitmentLedger(buyer, creature))
		cost = newHorizonsEstates::quoteFor(getRecruitmentCost(creature), amount,
			projectedLedger ? *projectedLedger : newHorizonsEstates::recruitmentLedger(buyer), buyer, creature).cost;
	else if(specialty.permille > 0 || specialty.goldPercent > 0)
		cost = newHorizonsEstates::quoteRecruitment(getRecruitmentCost(creature), amount, {}, false, specialty).cost;
	else
	{
		const bool discount = buyer && buyer->getOwner().isValidPlayer()
			&& buyer->hasActivePerk("new-horizons:estates", "new-horizons:estates.conscription");
		cost = newHorizonsEstates::recruitmentCost(getRecruitmentCost(creature), amount, discount);
	}
	return applyRecruitGoldDiscount(std::move(cost), townDiscount);
}

int32_t CGDwelling::getRecruitmentAmount(CreatureID creature, const ResourceSet & resources,
	int32_t available, const CGHeroInstance * buyer,
	const newHorizonsEstates::ConscriptionLedger * projectedLedger) const
{
	const auto * definition = creature.toCreature();
	if(buyer && definition && definition->warMachine != ArtifactID::NONE
		&& newHorizonsEstates::usesRevisedPolicy(buyer->getPerkState().getRules()))
		return available > 0 && !buyer->hasArt(definition->warMachine)
			&& resources.canAfford(getTotalRecruitmentCost(creature, 1, buyer)) ? 1 : 0;
	if(available > 0 && townRecruitGoldDiscountPercent(*this, definition) > 0)
	{
		int32_t low = 0;
		int32_t high = available;
		while(low < high)
		{
			const int32_t mid = low + (high - low + 1) / 2;
			if(resources.canAfford(getTotalRecruitmentCost(creature, mid, buyer, projectedLedger)))
				low = mid;
			else
				high = mid - 1;
		}
		return low;
	}
	const auto specialty = newHorizonsEstates::recruitmentSpecialtyDiscount(buyer, creature);
	if(newHorizonsEstates::usesRecruitmentLedger(buyer, creature))
		return newHorizonsEstates::affordableRecruitment(getRecruitmentCost(creature), resources, available,
			projectedLedger ? *projectedLedger : newHorizonsEstates::recruitmentLedger(buyer),
			newHorizonsEstates::usesConscriptionLedger(buyer, creature), specialty);
	if(specialty.permille > 0 || specialty.goldPercent > 0)
		return newHorizonsEstates::affordableRecruitment(getRecruitmentCost(creature), resources, available, {}, false,
			specialty);
	const bool discount = buyer && buyer->getOwner().isValidPlayer()
		&& buyer->hasActivePerk("new-horizons:estates", "new-horizons:estates.conscription");
	return newHorizonsEstates::affordableRecruitment(getRecruitmentCost(creature), resources, available, discount);
}
