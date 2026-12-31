/* Part of New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "CastFollowUps.h"
#include "HeroActions.h"
#include "RoundOutlook.h"
#include "../../lib/CStack.h"
#include "../../lib/battle/CPlayerBattleCallback.h"
#include "../../lib/battle/IBattleState.h"
#include "../../lib/battle/RoundMending.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/spells/CSpell.h"
#include "../../lib/spells/HeroSpellDamageFollowUp.h"
#include "../../lib/spells/ISpellMechanics.h"
#include "../../lib/spells/NewHorizonsWisdom.h"

namespace horizonsCombat
{
bool gainsFromCasting(const CGHeroInstance & hero)
{
	return hero.hasBonusOfType(BonusType::CAST_ROUND_DAMAGE) || hero.hasBonusOfType(BonusType::SPELL_OPENS_WOUNDS)
		|| hero.hasBonusOfType(BonusType::SPELL_DAMAGE_MENDS_UNDEAD) || hero.hasBonusOfType(BonusType::WOUNDED_STACKS_MENDING)
		|| hero.hasBonusOfType(BonusType::SPELL_STREAK_EFFECTIVENESS);
}

namespace
{
/// The part of a healing spell that the start of the next round would have brought anyway.
double healedTwice(const CPlayerBattleCallback & battle, const CGHeroInstance & hero, const RoundOutlook & outlook,
	const spells::Mechanics & mechanics, const battle::Target & aim)
{
	const auto spell = mechanics.getSpellId();
	const bool raises = spell == SpellID::RESURRECTION || spell == SpellID::ANIMATE_DEAD;
	if(!raises && spell != SpellID::CURE)
		return 0;
	double total = 0;
	const auto affected = mechanics.getAffectedStacks(aim);
	for(const auto & [unit, health] : roundMending::plan(battle, battle.battleGetMySide(), hero))
	{
		if(std::ranges::none_of(affected, [&unit](const CStack * stack) { return stack->unitId() == unit->unitId(); }))
			continue;
		const auto most = raises ? roundMending::missingHealth(*unit) : unit->getSurvivingMissingHealth();
		const auto healed = std::min(most, mechanics.getTargetAwareEffectValue(unit));
		const auto twice = std::max<int64_t>(0, healed + health - roundMending::missingHealth(*unit));
		total += healthValue(*unit, static_cast<double>(twice)) * outlook.persistence();
	}
	return total;
}

/// One cast makes each later one stronger. One such cast a round is expected, worth as much as this one,
/// for as long as the battle and the Mana last.
double strongerLaterCasts(const CPlayerBattleCallback & battle, const CGHeroInstance & hero, const RoundOutlook & outlook, const CastPrice & price)
{
	if(price.benefit <= 0 || !hero.hasBonusOfType(BonusType::SPELL_STREAK_EFFECTIVENESS))
		return 0;
	constexpr int MOST_ROUNDS = 10;
	const auto casts = battle.getBattle()->getWisdomCombatState(battle.battleGetMySide()).ownActionCasts;
	const int affordable = price.mana > 0 ? (hero.getManaAvailable() - price.mana) / price.mana : MOST_ROUNDS;
	const double plain = price.benefit / (1.0 + newHorizonsWisdom::streakPercent(hero, casts) / 100.0);
	double total = 0;
	double stay = outlook.persistence();
	for(int later = 0; later < std::min(affordable, MOST_ROUNDS); ++later, stay *= outlook.persistence())
		total += plain * stay * (newHorizonsWisdom::streakPercent(hero, casts + later + 1) - newHorizonsWisdom::streakPercent(hero, casts + later)) / 100.0;
	return total;
}
}

double castFollowUps(const CPlayerBattleCallback & battle, const CGHeroInstance & hero, const RoundOutlook & outlook,
	const spells::Mechanics & mechanics, const battle::Target & aim, const CastPrice & price)
{
	const auto side = battle.battleGetMySide();
	double total = strongerLaterCasts(battle, hero, outlook, price);
	if(!battle.getBattle()->getWisdomCombatState(side).castInRound(battle.battleGetRound()))
		for(const auto & stack : outlook.stacks())
			if(stack.mine)
				total += stack.output * outlook.attacks(stack, 1) * stack.unit->valOfBonuses(BonusType::CAST_ROUND_DAMAGE) / 100;
	if(!mechanics.getSpellId().toSpell()->isDamage())
		return total - healedTwice(battle, hero, outlook, mechanics, aim);

	std::vector<heroSpellDamage::Hit> hits;
	for(const auto * struck : mechanics.getAffectedStacks(aim))
	{
		const auto damage = std::clamp<int64_t>(mechanics.adjustEffectValue(struck), 0, struck->getAvailableHealth());
		hits.push_back({struck, damage, damage < struck->getAvailableHealth()});
	}
	const auto after = heroSpellDamage::plan(battle, side, hero, hits);
	if(after.mended)
		total += static_cast<double>(after.mendedHealth) * outlook.hitPointValue(true);
	for(const auto * wounded : after.wounded)
		for(const auto & stack : outlook.stacks())
			if(stack.mine && stack.prey == wounded)
				total += stack.output * outlook.attacks(stack, 1) * after.woundPercent / 100;
	return total;
}
}
