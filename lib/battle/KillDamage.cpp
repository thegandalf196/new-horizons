/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "KillDamage.h"
#include "Unit.h"
#include "../bonuses/BonusList.h"
#include "../bonuses/BonusParameters.h"
#include "../bonuses/BonusSelector.h"

namespace killDamage
{
newHorizonsOrdinaryStrike::EffectPlan gain(const battle::Unit & attacker)
{
	static const std::string GAINED = "new-horizons:killDamage";
	newHorizonsOrdinaryStrike::EffectPlan result;
	if(!attacker.hasBonusOfType(BonusType::KILL_DAMAGE))
		return result;
	const auto rules = attacker.getBonusesOfType(BonusType::KILL_DAMAGE);
	const auto rule = rules->front();
	if(!rule->parameters)
		return result;
	int before = 0;
	const auto held = attacker.getBonusesOfType(BonusType::GENERAL_DAMAGE_PREMY);
	for(const auto & bonus : *held)
		if(bonus->stacking == GAINED)
		{
			before = std::max(before, bonus->val);
			result.remove.push_back(*bonus);
		}
	const int after = std::min(before + rule->val, rule->parameters->toNumber());
	if(after <= before)
		return {};
	Bonus gained(BonusDuration::ONE_BATTLE, BonusType::GENERAL_DAMAGE_PREMY, BonusSource::OTHER, after, BonusSourceID());
	gained.stacking = GAINED;
	gained.description.appendTextID("new-horizons.championClass.warlord.gained");
	gained.description.replaceNumber(after);
	result.target = attacker.unitId();
	result.add.push_back(std::move(gained));
	return result;
}
}
