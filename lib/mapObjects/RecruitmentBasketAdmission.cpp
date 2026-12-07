/* Part of VCMI engine; GNU General Public License v2.0 or later. */
#include "StdInc.h"
#include "RecruitmentBasketAdmission.h"
#include "CGHeroInstance.h"
#include "../CCreatureHandler.h"
#include "../entities/hero/NewHorizonsCommandArmy.h"
#include "../entities/hero/NewHorizonsLeadership.h"
#include "../entities/hero/HardLeadershipAdmission.h"
#include <array>

namespace recruitmentBasket
{
bool fits(const CArmedInstance & destination, std::span<const Row> rows)
{
	auto projected = newHorizonsHeroes::commandArmySlots(destination);
	const auto * hero = dynamic_cast<const CGHeroInstance *>(&destination);
	for(const auto & row : rows)
	{
		if(row.count == 0)
			continue;
		const auto * definition = row.creature.toCreature();
		if(row.count < 0 || !definition || definition->warMachine != ArtifactID::NONE)
			return false; // Quick recruitment is an army basket, not an artifact storefront.
		if(hero && newHorizonsHeroes::hardLeadership::active(*hero))
		{
			// Rows are submitted one by one; each must fit the army the earlier rows produced.
			namespace hard = newHorizonsHeroes::hardLeadership;
			const std::array<hard::IntakeRow, 1> incoming{hard::IntakeRow{row.creature, row.count}};
			const auto plan = hard::planIntake(*hero, projected, incoming, hard::IntakeMode::ATOMIC,
				hard::Distribution::SINGLE_SLOT);
			if(!plan.complete())
				return false;
			projected = plan.finalArmy;
			continue;
		}
		if(hero && hero->getArmyCommand())
		{
			const auto plan = newHorizonsHeroes::planCommandRecruitment(*hero, projected, row.creature, row.count);
			if(!plan)
				return false;
			projected = plan->slots;
			continue;
		}
		const auto capacity = hero ? hero->getLeadershipSlotCapacity(row.creature) : std::nullopt;
		const auto slot = newHorizonsHeroes::recruitmentSlot(projected, row.creature, row.count,
			capacity ? std::optional<int64_t>(capacity->maximum) : std::nullopt);
		if(!slot.validSlot())
			return false;
		const auto existing = std::ranges::find(projected, slot, &newHorizonsHeroes::RecruitmentSlot::slot);
		if(existing == projected.end())
			projected.push_back({slot, row.creature, row.count});
		else
			existing->count += row.count;
	}
	return true;
}
}
