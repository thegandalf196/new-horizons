/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "EngagementAfterHit.h"
#include "EngagementUnit.h"

#include "../AttackAbilityQueries.h"
#include "../CBattleInfoCallback.h"
#include "../CreatureAbility.h"
#include "../CreatureAbilityChance.h"
#include "../CUnitState.h"
#include "../IBattleState.h"
#include "../NewHorizonsBeasts.h"
#include "../NewHorizonsCartEffects.h"
#include "../NewHorizonsPetrifyingBlood.h"
#include "../NewHorizonsFrozen.h"
#include "../NewHorizonsSpecialtyProcs.h"
#include "../UnitShieldState.h"
#include "../../bonuses/BonusList.h"
#include "../../bonuses/BonusSelector.h"
#include "../../networkPacks/SetStackEffect.h"
#include "../../spells/AbilityCaster.h"
#include "../../spells/CSpell.h"
#include "../../spells/ISpellMechanics.h"
#include "../../spells/NewHorizonsSpellAvailability.h"
#include "../../spells/SpellBonusProvenance.h"
#include "../../spells/effects/NewHorizonsShadowEffects.h"
#include "../../spells/effects/native/Damage.h"
#include "../../spells/effects/native/Dispel.h"
#include "../../spells/effects/native/FrailtyForecast.h"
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
		parameters.setCreatureAbilityDescriptor(creatureAbility::onHitSpell(spell, battle.battleGetOwner(&actor)));
		mechanics = spell.battleMechanics(&parameters);
		target.emplace_back(&victim);
	}
};

/// What one effect of an after-hit spell does, as the walk plays it.
struct AfterHitEffect
{
	const spells::effects::native::Timed * timed = nullptr;
	const spells::effects::native::Damage * damage = nullptr;
	std::optional<Bonus> status; ///< the bonus Curse (under its current rules) or Frailty puts in place of its earlier one
};

/// The part of `effect` that acts on `victim`, Curse's hand-over to its legacy effect followed.
AfterHitEffect afterHitEffect(const spells::effects::Effect & effect, const spells::Mechanics & mechanics, const Unit & victim)
{
	if(auto frailty = spells::effects::native::frailtyForecast(effect, &mechanics, &victim))
		return {nullptr, nullptr, std::move(frailty)};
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

/// Every effect of the spell is one the walk can play: a timed bonus, Curse, Frailty, plain damage or a dispel.
bool afterHitFollowable(const spells::Mechanics & mechanics, const Unit & victim)
{
	bool followable = true;
	mechanics.forEachEffect([&](const spells::effects::Effect & effect)
	{
		if(effect.indirect)
			return false;
		const auto acting = afterHitEffect(effect, mechanics, victim);
		if(acting.timed)
			followable = acting.timed->landedBonuses(&mechanics, &victim).has_value();
		else if(acting.damage)
			followable = acting.damage->supportsFiniteForecast();
		else
			followable = acting.status.has_value() || spells::effects::native::dispelled(effect, &mechanics, &victim).has_value();
		return !followable;
	});
	return followable;
}

/// Stamps the cast's on-hit descriptor on its own effects, as the server's packet recorder does.
void stampDescriptor(const spells::Mechanics & mechanics, std::vector<Bonus> & bonuses)
{
	const auto descriptor = mechanics.getCreatureAbilityDescriptor();
	const auto cast = BonusSourceID(mechanics.getSpellId());
	const auto effect = BonusSourceID(newHorizonsMagic::effectSpellForCast(mechanics)->getId());
	for(auto & bonus : bonuses)
		if(descriptor && bonus.source == BonusSource::SPELL_EFFECT && (bonus.sid == cast || bonus.sid == effect))
			bonus.abilityDescriptor = descriptor;
}

/// A status as the server's packet recorder finishes it: who cast it, the descriptor,
/// and what the recipient's Magic Resistance leaves of it.
std::vector<Bonus> finishedStatus(const CBattleInfoCallback & battle, const spells::Mechanics & mechanics,
	const Bonus & status, const Unit & victim)
{
	SetStackEffect packet;
	packet.toAdd.emplace_back(victim.unitId(), std::vector<Bonus>{status});
	const auto side = mechanics.getEffectCasterSide();
	spells::stampSpellEffectOrigins(mechanics, battle, battle.sideToPlayer(side), mechanics.getSpellId(),
		newHorizonsMagic::effectSpellForCast(mechanics)->getId(), packet);
	return std::move(packet.toAdd.front().second);
}

/// Adds a timed effect as Timed::apply does: Poison refreshes its family, an effect that is
/// not cumulative refreshes its own earlier one, a cumulative one adds to it.
/// Whether anything landed.
bool landTimed(const spells::effects::native::Timed & timed, const spells::Mechanics & mechanics, SpellID spell,
	WalkedUnit & victim)
{
	auto bonuses = timed.landedBonuses(&mechanics, &victim.state());
	if(!bonuses || bonuses->empty())
		return false;
	stampDescriptor(mechanics, *bonuses);
	if(spell == SpellID::POISON)
	{
		const auto plan = newHorizonsSpecialtyProcs::poisonRefreshPlan(victim.state(), std::move(*bonuses));
		victim.remove(Selector::source(BonusSource::SPELL_EFFECT, BonusSourceID(spell))
			.And(Selector::type()(BonusType::POISON).Or(Selector::type()(BonusType::STACK_HEALTH))));
		for(const auto & bonus : plan.add)
			victim.add(bonus);
		return true;
	}
	for(const auto & bonus : *bonuses)
		victim.add(bonus, !timed.cumulative());
	return true;
}

/// Lands an after-hit spell's own damage as nativeEvents::damage does, and ends what it ends.
void landDamage(const spells::Mechanics & mechanics, int64_t amount, WalkedUnit & victim, bool clearsFrozen)
{
	static const CSelector untilIndirect(Bonus::UntilTakingIndirectDamage);
	static const CSelector untilBeingAttacked(Bonus::UntilBeingAttacked);
	static const CSelector frozenMarker(newHorizonsFrozen::isMarker);
	auto & state = victim.state();
	const auto before = state.getAvailableHealth();
	state.damageWithContext(amount, false, DamageProvenance::SPELL, mechanics.spellDamageContext(state));
	victim.end(untilIndirect);
	if(state.getAvailableHealth() < before)
		victim.end(untilBeingAttacked);
	if(clearsFrozen)
		victim.end(frozenMarker);
}

/// Removes what a dispel removes; the walk's copy holds copies of the unit's effects, so they
/// are matched by what they are.
void landDispel(const BonusList & removed, WalkedUnit & victim)
{
	if(removed.empty())
		return;
	victim.remove(CSelector([removed](const Bonus * bonus)
	{
		return std::ranges::any_of(removed, [bonus](const auto & gone)
		{
			return gone->source == bonus->source && gone->sid == bonus->sid && gone->type == bonus->type
				&& gone->subtype == bonus->subtype && gone->val == bonus->val && gone->duration == bonus->duration
				&& gone->turnsRemain == bonus->turnsRemain && gone->valType == bonus->valType;
		});
	}));
}

/// The spells the server may cast after `actor` hits `victim` (attackCasting), with their levels.
/// A blow that is no specialty strike (a pre-emptive strike) casts no specialty spell but Poison.
std::vector<AfterHitSpell> afterHitSpells(const CBattleInfoCallback & battle, const Unit & actor, const Unit & victim, bool ranged,
	bool specialtyStrike = true)
{
	std::vector<AfterHitSpell> result;
	auto additional = newHorizonsSpecialtyProcs::additionalAttackSpells(battle, actor, ranged);
	if(!specialtyStrike)
		std::erase_if(additional, [](SpellID spell) { return spell != SpellID::POISON; });
	if(!actor.hasBonusOfType(BonusType::SPELL_AFTER_ATTACK) && additional.empty())
		return result;
	const auto spells = actor.getBonuses(Selector::type()(BonusType::SPELL_AFTER_ATTACK));
	auto toCast = attackAbilityQueries::spellsForAttackCasting(spells, victim);
	toCast.insert(additional.begin(), additional.end());
	// The battle knows no unit on the hex a walked one moved to: whether a spell can be cast is
	// asked about the live unit then.
	const auto * live = battle.battleGetUnitByID(victim.unitId());
	const auto & aimedAt = live && live->getPosition() != victim.getPosition() ? *live : victim;
	for(const auto spellID : toCast)
	{
		const auto ability = attackAbilityQueries::parameters(actor, BonusType::SPELL_AFTER_ATTACK, spellID, ranged);
		const auto specialty = specialtyStrike || spellID == SpellID::POISON
			? newHorizonsSpecialtyProcs::attackSpellChance(battle, actor, spellID, ranged) : std::nullopt;
		const bool obeliskGaze = ranged && spellID == SpellID::STONE_GAZE && newHorizonsCartEffects::obeliskRangedGaze(battle, &actor);
		if(!ability.castMe && !specialty && !obeliskGaze)
			continue;
		const auto * spell = spellID.toSpell();
		if(!spell)
			continue;
		AfterHitCast cast(battle, *spell, ability.spellLevel, actor, aimedAt);
		if(!cast.mechanics || !cast.mechanics->canBeCastAt(cast.target))
			continue;
		// rollSpellAfterAttack: a whole chance draws a roll that cannot fail.
		const bool certain = obeliskGaze
			? actor.raisedAbilityChance(newHorizonsCartEffects::obeliskGazeChanceBasisPoints(newHorizonsCartEffects::cartScaling(
				newHorizonsCartEffects::commander(battle, &actor)))) >= 10000
			: creatureAbilityChance::rounding(actor, specialty.value_or(ability.chance)).wholePercent >= 100;
		result.push_back({spellID, ability.spellLevel, certain});
	}
	return result;
}
}

std::array<std::vector<AfterHitSpell>, 2> spells(const CBattleInfoCallback & battle, const Unit & attacker,
	const Unit & defender, bool ranged)
{
	return {afterHitSpells(battle, attacker, defender, ranged), afterHitSpells(battle, defender, attacker, ranged)};
}

std::vector<Roll> rolls(const CBattleInfoCallback & battle, const Engagement & engagement, const Blow & blow,
	const BattleAttackInfo & info, const CUnitState & actor, const CUnitState & victim, bool frozenBeforeHit)
{
	// handleAfterAttackCasting: both units still alive after the blow.
	if(blow.secondary || !actor.alive() || !victim.alive())
		return {};
	std::vector<Roll> result;
	// resolveFrozenAttack, published with the blow: one roll per melee blow that resolved
	// physical damage, before the spells after the attack.
	const auto round = battle.battleGetRound();
	const auto & rules = battle.getBattle()->getMagicRules();
	if(!blow.ranged && info.physicalDamage && !frozenBeforeHit
		&& newHorizonsFrozen::isFreezingTouchAttacker(actor, rules) && newHorizonsFrozen::canApply(victim, round))
		result.push_back({Roll::Kind::FREEZING_TOUCH, SpellID(), 0, newHorizonsFrozen::chancePercent(rules, actor) >= 100});
	// The description read the spells of its two units' ordinary blows of one kind; any other blow
	// reads its own, and a pre-emptive strike is no specialty strike (specialtySpellStrike).
	const bool attackersBlow = blow.actor == engagement.attacker;
	const bool specialtyStrike = blow.preempt == Preempt::NONE;
	const bool described = specialtyStrike && blow.ranged == engagement.afterHitRanged
		&& (attackersBlow || blow.actor == engagement.defender)
		&& victim.unitId() == (attackersBlow ? engagement.defender : engagement.attacker);
	const auto spells = described ? engagement.afterHit[attackersBlow ? 0 : 1]
		: afterHitSpells(battle, actor, victim, blow.ranged, specialtyStrike);
	for(const auto & spell : spells)
		result.push_back({Roll::Kind::SPELL, spell.spell, spell.level, spell.certain});
	return result;
}

void land(const CBattleInfoCallback & battle, const Roll & roll, const CUnitState & actor, WalkedUnit & victim)
{
	if(roll.kind == Roll::Kind::FREEZING_TOUCH)
	{
		const auto round = battle.battleGetRound();
		auto marker = newHorizonsFrozen::makeFrozenMarker(BonusSourceID(actor.creatureId()), round);
		marker.abilityDescriptor = creatureAbility::nativeAffliction(creatureAbility::Native::FROZEN,
			creatureAbility::Family::CREATURE_ABILITY, battle.battleGetOwner(&actor));
		victim.add(marker);
		victim.state().restoreFrozenApplicationRound(round);
		return;
	}
	const auto * spell = roll.spell.toSpell();
	if(!spell)
		return;
	AfterHitCast cast(battle, *spell, roll.level, actor, victim.state());
	if(!cast.mechanics)
		return;
	const bool wasPetrified = roll.spell == SpellID::STONE_GAZE && newHorizonsPetrifyingBlood::isPetrified(victim.state());
	bool timedLanded = false;
	cast.mechanics->forEachEffect([&](const spells::effects::Effect & effect)
	{
		if(effect.indirect || !victim.state().alive())
			return false;
		const auto acting = afterHitEffect(effect, *cast.mechanics, victim.state());
		if(acting.timed)
			timedLanded = landTimed(*acting.timed, *cast.mechanics, roll.spell, victim) || timedLanded;
		else if(acting.damage)
			landDamage(*cast.mechanics, acting.damage->damageForTarget(0, cast.mechanics.get(), &victim.state()),
				victim, spell->isMagical());
		else if(auto removed = spells::effects::native::dispelled(effect, cast.mechanics.get(), &victim.state()))
			landDispel(*removed, victim);
		else if(acting.status)
		{
			// The server removes the earlier one, then adds the new one.
			victim.remove(Selector::source(BonusSource::SPELL_EFFECT, acting.status->sid)
				.And(Selector::type()(acting.status->type)));
			for(const auto & bonus : finishedStatus(battle, *cast.mechanics, *acting.status, victim.state()))
				victim.add(bonus);
		}
		return false;
	});
	// Living Stone, as battleLivingStone::afterPetrify lands it on the server.
	if(roll.spell == SpellID::STONE_GAZE && !wasPetrified && timedLanded)
		if(const auto kills = hazardousBeasts::livingStoneKills(actor, victim.state()); kills > 0)
		{
			const battle::DamageContext context{DamageClass::UNCLASSIFIED, DamageOrigin::CREATURE_ABILITY};
			int64_t amount = hazardousBeasts::livingStoneHealth(victim.state(), kills);
			victim.state().damageWithContext(amount, true, DamageProvenance::OTHER, context);
		}
}

std::string name(const Roll & roll)
{
	if(roll.kind == Roll::Kind::FREEZING_TOUCH)
		return "Freezing Touch";
	const auto * spell = roll.spell.toSpell();
	return spell ? spell->getNameTranslated() : "a spell after attack";
}

std::string unsupported(const CBattleInfoCallback & battle, const std::array<std::vector<AfterHitSpell>, 2> & spells,
	const Unit & attacker, const Unit & defender)
{
	for(const bool attackers : {true, false})
		for(const auto & spell : spells[attackers ? 0 : 1])
		{
			const auto & actor = attackers ? attacker : defender;
			const auto & victim = attackers ? defender : attacker;
			AfterHitCast cast(battle, *spell.spell.toSpell(), spell.level, actor, victim);
			if(!afterHitFollowable(*cast.mechanics, victim))
				return "spell after attack: " + spell.spell.toSpell()->getJsonKey();
		}
	return {};
}

std::string tooMany(const CBattleInfoCallback & battle, const Engagement & engagement, const Unit & attacker,
	const Unit & defender)
{
	const auto & rules = battle.getBattle()->getMagicRules();
	// Rolls that can fail, per blow of each side; a whole chance is no roll.
	std::array<int, 2> perBlow{};
	for(const int side : {0, 1})
	{
		const auto & actor = side == 0 ? attacker : defender;
		perBlow[side] = static_cast<int>(std::ranges::count_if(engagement.afterHit[side],
			[](const AfterHitSpell & spell) { return !spell.certain; }))
			+ (!engagement.afterHitRanged && newHorizonsFrozen::isFreezingTouchAttacker(actor, rules)
				&& newHorizonsFrozen::chancePercent(rules, actor) < 100 ? 1 : 0);
	}
	// Fearless Advance rolls once for each answer it may prevent.
	int total = 0;
	for(const auto & blow : engagement.blows)
		if(blow.role != BlowRole::OVERWATCH)
			total += perBlow[blow.actor == engagement.attacker ? 0 : 1] + (blow.fearless ? 1 : 0);
	return total > MAX_ROLLS ? TOO_MANY : "";
}
}

VCMI_LIB_NAMESPACE_END
