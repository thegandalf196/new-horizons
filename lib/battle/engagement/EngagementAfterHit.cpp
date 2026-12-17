/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "EngagementAfterHit.h"
#include "EngagementUnit.h"

#include "../AttackAbilityQueries.h"
#include "../CBattleInfoCallback.h"
#include "../CUnitState.h"
#include "../IBattleState.h"
#include "../NewHorizonsCartEffects.h"
#include "../NewHorizonsFrozen.h"
#include "../NewHorizonsSpecialtyProcs.h"
#include "../../bonuses/BonusList.h"
#include "../../bonuses/BonusSelector.h"
#include "../../spells/AbilityCaster.h"
#include "../../spells/CSpell.h"
#include "../../spells/ISpellMechanics.h"
#include "../../spells/effects/Effects.h"
#include "../../spells/effects/native/Damage.h"
#include "../../spells/effects/native/Timed.h"

VCMI_LIB_NAMESPACE_BEGIN

namespace battle::engagement::afterHit
{
namespace
{
/// The cast the server makes for one spell after an attack, aimed at `victim`.
struct AfterHitCast
{
	spells::AbilityCaster caster;
	spells::BattleCast parameters;
	std::unique_ptr<spells::Mechanics> mechanics;
	spells::Target target;

	AfterHitCast(const CBattleInfoCallback & battle, const CSpell & spell, int32_t level, const Unit & actor, const Unit & victim)
		: caster(&actor, level), parameters(&battle, &caster, spells::Mode::PASSIVE, &spell)
	{
		mechanics = spell.battleMechanics(&parameters);
		target.emplace_back(&victim);
	}
};

/// What one effect of an after-hit spell does, as the walk plays it.
struct AfterHitEffect
{
	const spells::effects::native::Timed * timed = nullptr;
	const spells::effects::native::Damage * damage = nullptr;
	std::optional<Bonus> curse; ///< Curse's own bonus, under the current Curse rules
};

/// The part of `effect` that acts, Curse's hand-over to its legacy effect followed.
AfterHitEffect afterHitEffect(const spells::effects::Effect & effect, const spells::Mechanics & mechanics)
{
	const auto * acting = &effect;
	if(const auto curse = spells::effects::curseForecast(effect, &mechanics))
	{
		if(curse->bonus)
			return {nullptr, nullptr, curse->bonus};
		acting = curse->legacy;
	}
	return {dynamic_cast<const spells::effects::native::Timed *>(acting),
		dynamic_cast<const spells::effects::native::Damage *>(acting), std::nullopt};
}

/// Every effect of the spell is one the walk can play: a timed bonus or plain damage.
bool afterHitFollowable(const spells::Mechanics & mechanics, const Unit & victim)
{
	bool followable = true;
	mechanics.forEachEffect([&](const spells::effects::Effect & effect)
	{
		if(effect.indirect)
			return false;
		const auto acting = afterHitEffect(effect, mechanics);
		if(acting.timed)
			followable = acting.timed->preparedRecipientBonuses(&mechanics, &victim, true).has_value();
		else if(acting.damage)
			followable = acting.damage->supportsFiniteForecast();
		else
			followable = acting.curse.has_value();
		return !followable;
	});
	return followable;
}

/// Adds a timed effect as Timed::apply does: Poison refreshes its family, an effect that is
/// not cumulative replaces its own earlier one, a cumulative one adds to it.
void landTimed(const spells::effects::native::Timed & timed, const spells::Mechanics & mechanics, SpellID spell,
	WalkedUnit & victim)
{
	auto bonuses = timed.preparedRecipientBonuses(&mechanics, &victim.state(), true);
	if(!bonuses)
		return;
	if(spell == SpellID::POISON)
	{
		const auto plan = newHorizonsSpecialtyProcs::poisonRefreshPlan(victim.state(), std::move(*bonuses));
		victim.remove(Selector::source(BonusSource::SPELL_EFFECT, BonusSourceID(spell))
			.And(Selector::type()(BonusType::POISON).Or(Selector::type()(BonusType::STACK_HEALTH))));
		for(const auto & bonus : plan.add)
			victim.add(bonus);
		return;
	}
	for(const auto & bonus : *bonuses)
		victim.add(bonus, !timed.cumulative());
}

/// The spells the server may cast after `actor` hits `victim` (attackCasting), with their levels.
std::vector<Roll> afterHitSpells(const CBattleInfoCallback & battle, const Unit & actor, const Unit & victim, bool ranged)
{
	std::vector<Roll> result;
	const auto additional = newHorizonsSpecialtyProcs::additionalAttackSpells(battle, actor, ranged);
	if(!actor.hasBonusOfType(BonusType::SPELL_AFTER_ATTACK) && additional.empty())
		return result;
	const auto spells = actor.getBonuses(Selector::type()(BonusType::SPELL_AFTER_ATTACK));
	auto toCast = attackAbilityQueries::spellsForAttackCasting(spells, victim);
	toCast.insert(additional.begin(), additional.end());
	for(const auto spellID : toCast)
	{
		const auto ability = attackAbilityQueries::parameters(actor, BonusType::SPELL_AFTER_ATTACK, spellID, ranged);
		const bool obeliskGaze = ranged && spellID == SpellID::STONE_GAZE && newHorizonsCartEffects::obeliskRangedGaze(battle, &actor);
		if(!ability.castMe && !newHorizonsSpecialtyProcs::attackSpellChance(battle, actor, spellID, ranged) && !obeliskGaze)
			continue;
		const auto * spell = spellID.toSpell();
		if(!spell)
			continue;
		AfterHitCast cast(battle, *spell, ability.spellLevel, actor, victim);
		if(cast.mechanics && cast.mechanics->canBeCastAt(cast.target))
			result.push_back({Roll::Kind::SPELL, spellID, ability.spellLevel});
	}
	return result;
}
}

std::vector<Roll> rolls(const CBattleInfoCallback & battle, const Blow & blow, const BattleAttackInfo & info,
	const CUnitState & actor, const CUnitState & victim, bool frozenBeforeHit)
{
	// handleAfterAttackCasting: both units still alive after the blow.
	if(blow.secondary || !actor.alive() || !victim.alive())
		return {};
	auto result = afterHitSpells(battle, actor, victim, blow.ranged);
	// resolveFrozenAttack: one roll per melee blow that resolved physical damage.
	const auto round = battle.battleGetRound();
	if(!blow.ranged && info.physicalDamage && !frozenBeforeHit
		&& newHorizonsFrozen::isFreezingTouchAttacker(actor, battle.getBattle()->getMagicRules())
		&& newHorizonsFrozen::canApply(victim, round))
		result.push_back({Roll::Kind::FREEZING_TOUCH, SpellID(), 0});
	return result;
}

void land(const CBattleInfoCallback & battle, const Roll & roll, const CUnitState & actor, WalkedUnit & victim)
{
	if(roll.kind == Roll::Kind::FREEZING_TOUCH)
	{
		const auto round = battle.battleGetRound();
		victim.add(newHorizonsFrozen::makeFrozenMarker(BonusSourceID(actor.creatureId()), round));
		victim.state().restoreFrozenApplicationRound(round);
		return;
	}
	const auto * spell = roll.spell.toSpell();
	if(!spell)
		return;
	AfterHitCast cast(battle, *spell, roll.level, actor, victim.state());
	if(!cast.mechanics)
		return;
	int64_t damage = 0;
	cast.mechanics->forEachEffect([&](const spells::effects::Effect & effect)
	{
		if(effect.indirect)
			return false;
		const auto acting = afterHitEffect(effect, *cast.mechanics);
		if(acting.timed)
			landTimed(*acting.timed, *cast.mechanics, roll.spell, victim);
		else if(acting.damage)
			damage += acting.damage->damageForTarget(0, cast.mechanics.get(), &victim.state());
		else if(acting.curse)
			victim.add(*acting.curse, true);
		return false;
	});
	if(damage > 0)
		victim.state().damage(damage);
}

std::string name(const Roll & roll)
{
	if(roll.kind == Roll::Kind::FREEZING_TOUCH)
		return "Freezing Touch";
	const auto * spell = roll.spell.toSpell();
	return spell ? spell->getNameTranslated() : "a spell after attack";
}

std::string unsupported(const CBattleInfoCallback & battle, const Unit & attacker, const Unit & defender,
	const BattleAttackInfo & opening)
{
	for(const auto & [actor, victim] : {std::pair{&attacker, &defender}, std::pair{&defender, &attacker}})
		for(const auto & roll : afterHitSpells(battle, *actor, *victim, opening.shooting))
		{
			AfterHitCast cast(battle, *roll.spell.toSpell(), roll.level, *actor, *victim);
			if(!afterHitFollowable(*cast.mechanics, *victim))
				return "spell after attack: " + roll.spell.toSpell()->getJsonKey();
		}
	return {};
}

std::string tooMany(const CBattleInfoCallback & battle, const Engagement & engagement, const Unit & attacker,
	const Unit & defender)
{
	const auto & rules = battle.getBattle()->getMagicRules();
	const auto perBlow = [&](const Unit & actor, const Unit & victim, bool ranged)
	{
		return static_cast<int>(afterHitSpells(battle, actor, victim, ranged).size())
			+ (!ranged && newHorizonsFrozen::isFreezingTouchAttacker(actor, rules) ? 1 : 0);
	};
	int total = 0;
	for(const auto & blow : engagement.blows)
	{
		const bool attackersBlow = blow.actor == engagement.attacker;
		total += perBlow(attackersBlow ? attacker : defender, attackersBlow ? defender : attacker, blow.ranged);
	}
	return total > MAX_ROLLS ? "more chances after a hit than a forecast spans" : "";
}
}

VCMI_LIB_NAMESPACE_END
