/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "../../lib/CStack.h"
#include "../../lib/bonuses/BonusSelector.h"
#include "../../lib/entities/hero/NewHorizonsCapabilityRules.h"
#include "../../lib/mapObjects/CGHeroInstance.h"

namespace machineDamagePresentation
{
/// How many times its own damage a unit's Damage row shows. In the original rules a war machine
/// deals its damage once more for each point of its hero's Attack. Where the Siege Rating sets
/// the damage, the hero's Attack counts in the machine's Attack only, as for every creature.
inline int multiplier(const CStack & stack)
{
	if(!stack.hasBonusOfType(BonusType::SIEGE_WEAPON))
		return 1;
	if(const auto * hero = stack.getMyHero(); hero && hero->getSiegeCapabilities())
		return 1;
	const auto heroAttack = Selector::sourceTypeSel(BonusSource::ARTIFACT)
		.Or(Selector::sourceTypeSel(BonusSource::HERO_BASE_SKILL))
		.And(Selector::typeSubtype(BonusType::PRIMARY_SKILL, BonusSubtypeID(PrimarySkill::ATTACK)));
	return 1 + stack.valOfBonuses(heroAttack);
}
}
