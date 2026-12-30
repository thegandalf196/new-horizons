/* Part of New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "CastFollowUps.h"
#include "RoundOutlook.h"
#include "../../lib/CStack.h"
#include "../../lib/battle/CPlayerBattleCallback.h"
#include "../../lib/battle/IBattleState.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/spells/CSpell.h"
#include "../../lib/spells/HeroSpellDamageFollowUp.h"
#include "../../lib/spells/ISpellMechanics.h"

namespace horizonsCombat
{
bool gainsFromCasting(const CGHeroInstance & hero)
{
	return hero.hasBonusOfType(BonusType::CAST_ROUND_DAMAGE) || hero.hasBonusOfType(BonusType::SPELL_OPENS_WOUNDS)
		|| hero.hasBonusOfType(BonusType::SPELL_DAMAGE_MENDS_UNDEAD);
}

double castFollowUps(const CPlayerBattleCallback & battle, const CGHeroInstance & hero, const RoundOutlook & outlook,
	const spells::Mechanics & mechanics, const battle::Target & aim)
{
	const auto side = battle.battleGetMySide();
	double total = 0;
	if(battle.getBattle()->getWisdomCombatState(side).lastCastRound != battle.battleGetRound())
		for(const auto & stack : outlook.stacks())
			if(stack.mine)
				total += stack.output * outlook.attacks(stack, 1) * stack.unit->valOfBonuses(BonusType::CAST_ROUND_DAMAGE) / 100;
	if(!mechanics.getSpellId().toSpell()->isDamage())
		return total;

	const int wound = hero.valOfBonuses(BonusType::SPELL_OPENS_WOUNDS);
	int64_t dealt = 0;
	for(const auto * struck : mechanics.getAffectedStacks(aim))
	{
		const auto * target = outlook.of(struck);
		if(!target || target->mine)
			continue;
		const auto damage = std::clamp<int64_t>(mechanics.adjustEffectValue(struck), 0, struck->getAvailableHealth());
		dealt += damage;
		if(wound <= 0 || damage == 0 || damage == struck->getAvailableHealth() || struck->hasBonusOfType(BonusType::SPELL_WOUND))
			continue;
		for(const auto & stack : outlook.stacks())
			if(stack.mine && stack.prey == target->unit)
				total += stack.output * outlook.attacks(stack, 1) * wound / 100;
	}
	if(const int share = hero.valOfBonuses(BonusType::SPELL_DAMAGE_MENDS_UNDEAD); share > 0)
	{
		int64_t missing = 0;
		if(heroSpellDamage::mostWoundedUndead(battle, side, missing))
			total += static_cast<double>(std::min(missing, dealt * share / 100)) * outlook.hitPointValue(true);
	}
	return total;
}
}
