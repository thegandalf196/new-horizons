/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "ConfluxAdventureRewards.h"
#include "../../../lib/GameLibrary.h"
#include "../../../lib/entities/hero/NewHorizonsConfluxAdventureSpecialties.h"
#include "../../../lib/entities/hero/NewHorizonsConfluxSpecialties.h"
#include "../../../lib/mapObjects/CGHeroInstance.h"
#include "../../../lib/rewardable/Interface.h"
#include "../../../lib/spells/CSpellHandler.h"
#include <limits>
namespace NK2AI
{
namespace
{
struct TeachingForecast
{
	TResource gold;
	std::set<SpellID> learned;
};

int32_t advanceTeachingForecast(const CGHeroInstance & hero, const Rewardable::Reward & reward,
	Obj source, TeachingForecast & forecast)
{
	// Native rewards grant resources before teaching. Track just the projected
	// wallet and learned IDs, leaving the live hero and game state unchanged.
	forecast.gold = static_cast<TResource>(std::clamp<int64_t>(int64_t{forecast.gold}
		+ reward.visitResources(&hero, source)[EGameResID::GOLD], 0, GameConstants::PLAYER_RESOURCES_CAP));
	std::set<SpellID> teachable;
	for(const auto spell : reward.spells)
		if(spell.hasValue() && static_cast<size_t>(spell.getNum()) < LIBRARY->spellh->objects.size()
			&& !forecast.learned.contains(spell) && hero.canLearnSpell(spell.toSpell(), true))
			teachable.insert(spell);
	const auto gold = newHorizonsHeroes::wiseBenefactorReward(&hero, teachable, forecast.gold);
	forecast.gold += gold;
	forecast.learned.insert(teachable.begin(), teachable.end());
	return gold;
}
}

int32_t wiseBenefactorTeachingReward(const CGHeroInstance * hero, const CGObjectInstance & object, TResource gold)
{
	const auto * rules = newHorizonsHeroes::confluxRules(hero, "core:gelare");
	const auto * rewardable = dynamic_cast<const Rewardable::Interface *>(&object);
	if(!rules || !rules->wiseBenefactor || !rewardable)
		return 0;
	const auto available = rewardable->getAvailableRewards(hero, Rewardable::EEventType::EVENT_FIRST_VISIT);
	TeachingForecast allRewards{gold, {}};
	int64_t result = 0;
	for(const auto index : available)
	{
		TeachingForecast choice{gold, {}};
		auto & forecast = rewardable->configuration.selectMode == Rewardable::SELECT_ALL ? allRewards : choice;
		const auto bonus = advanceTeachingForecast(*hero, rewardable->configuration.info.at(index).reward, object.ID, forecast);
		if(rewardable->configuration.selectMode == Rewardable::SELECT_PLAYER)
			result = std::max<int64_t>(result, bonus);
		else
			result += bonus;
		if(rewardable->configuration.selectMode == Rewardable::SELECT_FIRST)
			break;
	}
	// Native random selection is uniform over the currently available rewards.
	if(rewardable->configuration.selectMode == Rewardable::SELECT_RANDOM && !available.empty())
		result /= available.size();
	return static_cast<int32_t>(std::min<int64_t>(result, std::numeric_limits<int32_t>::max()));
}
}
