/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "ConfluxAdventureRewards.h"
#include "../../../lib/entities/hero/NewHorizonsConfluxAdventureSpecialties.h"
#include "../../../lib/mapObjects/CGHeroInstance.h"
#include "../../../lib/rewardable/Reward.h"
#include "../../../lib/spells/CSpell.h"
namespace NK2AI
{
int32_t wiseBenefactorTeachingReward(const CGHeroInstance * hero, const Rewardable::Reward & reward, TResource gold)
{
	if(!hero || reward.spells.empty())
		return 0;
	std::set<SpellID> teachable;
	for(const auto spell : reward.spells)
		if(spell.hasValue() && hero->canLearnSpell(spell.toSpell(), true))
			teachable.insert(spell);
	return newHorizonsHeroes::wiseBenefactorReward(hero, teachable, gold);
}
}
