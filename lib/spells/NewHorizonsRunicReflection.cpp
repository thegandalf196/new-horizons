/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "NewHorizonsRunicReflection.h"
#include "../battle/Unit.h"
#include "../bonuses/Bonus.h"
#include "../bonuses/Limiters.h"
#include "../CCreatureHandler.h"
#include "../entities/hero/CHero.h"
#include "../entities/hero/NewHorizonsOrdinaryCreatureSpecialties.h"
#include "../entities/hero/NewHorizonsRevisedSpecialties.h"
#include "../mapObjects/CGHeroInstance.h"
#include <algorithm>
#include <stdexcept>

namespace newHorizonsRunicReflection
{
int nativeChance(const battle::Unit & unit)
{
	return std::clamp(unit.valOfBonuses(BonusType::NATIVE_RESISTANCE_REFLECTION), 0, 100);
}
std::vector<std::shared_ptr<Bonus>> preparedBonuses(const CGHeroInstance & hero)
{
	if(!hero.getHeroType() || hero.getHeroType()->getJsonKey() != "core:ufretin"
		|| !newHorizonsHeroes::hasOrdinaryCreatureSpecialty(&hero))
		return {};
	if(!hero.compiledDevelopment()->hasOrdinaryField(POLICY_KEY))
		return {};
	std::vector<std::shared_ptr<Bonus>> result;
	for(const auto & [key, percent] : {std::pair{"core:dwarf", 20}, std::pair{"core:battleDwarf", 40}})
	{
		const auto creature = CreatureID(CreatureID::decode(key));
		if(!creature.hasValue())
			throw std::runtime_error("Native resistance reflection family is not registered");
		auto bonus = std::make_shared<Bonus>(BonusDuration::PERMANENT, BonusType::NATIVE_RESISTANCE_REFLECTION,
			BonusSource::HERO_SPECIAL, newHorizonsHeroes::levelScaledOrdinaryValue(hero, "runicReflectionChancePercent", percent),
			BonusSourceID(hero.getHeroTypeID()));
		bonus->limiter = std::make_shared<CCreatureTypeLimiter>(*creature.toCreature(), true);
		// The upgraded creature matches both family limiters. These markers
		// describe one native source, so only the strongest applicable one counts.
		bonus->stacking = "nativeResistanceReflection";
		result.push_back(std::move(bonus));
	}
	return result;
}
}
