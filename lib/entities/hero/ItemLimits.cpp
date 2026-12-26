/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "ItemLimits.h"

#include "../../bonuses/BonusList.h"
#include "../../bonuses/BonusSelector.h"
#include "../../bonuses/IBonusBearer.h"

namespace newHorizonsItemLimits
{
namespace
{
/// Also what an artifact has left on the hero for the rest of a battle.
bool fromArtifact(const Bonus & bonus)
{
	return bonus.source == BonusSource::ARTIFACT || bonus.source == BonusSource::ARTIFACT_INSTANCE
		|| (bonus.source == BonusSource::OTHER && bonus.sid == BonusSourceID(BonusCustomSource::changedElement));
}

int limited(int total, const TConstBonusListPtr & bonuses, int limit)
{
	if(total <= limit)
		return total;
	int64_t items = 0;
	for(const auto & bonus : *bonuses)
		if(fromArtifact(*bonus))
			items += bonus->val;
	return static_cast<int>(total - std::max<int64_t>(0, items - limit));
}
}

int machineRating(const IBonusBearer & bearer, BonusType type)
{
	return limited(bearer.valOfBonuses(type), bearer.getBonusesOfType(type), MACHINE_RATING);
}

int elementDamage(const IBonusBearer & bearer, const BonusSubtypeID & element)
{
	const int total = bearer.valOfBonuses(BonusType::ELEMENTAL_SPELL_DAMAGE, element);
	return total <= ELEMENT_DAMAGE_PERCENT ? total
		: limited(total, bearer.getBonusesOfType(BonusType::ELEMENTAL_SPELL_DAMAGE, element), ELEMENT_DAMAGE_PERCENT);
}
}
