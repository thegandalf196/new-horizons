/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "EngagementEvents.h"
#include "EngagementWalkParts.h"

#include "../CBattleInfoCallback.h"
#include "../CUnitState.h"
#include "../../GameLibrary.h"
#include "../../bonuses/BonusList.h"
#include "../../bonuses/BonusParameters.h"
#include "../../combatScripts/ICombatEventScript.h"
#include "../../combatScripts/NativeAttackEventRules.h"
#include "../../entities/hero/NewHorizonsFortressSpecialties.h"
#include "../../json/JsonNode.h"
#include "../../scripting/ScriptService.h"
#include "../../scripting/ScriptTypeDescription.h"
#include "../../spells/CSpell.h"

#include <vcmi/spells/Service.h>

VCMI_LIB_NAMESPACE_BEGIN

namespace battle::engagement::events
{
namespace
{
constexpr std::array<CombatEventType, 4> eventsOfAnAttack{CombatEventType::BEFORE_ATTACK, CombatEventType::AFTER_ATTACK,
	CombatEventType::BEFORE_ATTACKED, CombatEventType::AFTER_ATTACKED};

/// The reaction a script certifies it runs, as its walked counterpart.
std::optional<Kind> eventKind(CombatEventForecastImplementation implementation)
{
	switch(implementation)
	{
		case CombatEventForecastImplementation::CANONICAL_LIFE_DRAIN:
			return Kind::LIFE_DRAIN;
		case CombatEventForecastImplementation::CANONICAL_FIRE_SHIELD:
			return Kind::FIRE_SHIELD;
		case CombatEventForecastImplementation::CANONICAL_DEATH_STARE:
			return Kind::DEATH_STARE;
		case CombatEventForecastImplementation::CANONICAL_VAMPIRISM:
			return Kind::VAMPIRISM;
		default:
			return std::nullopt;
	}
}

/// Calls `found` with each script reaction of `unit` to `event` (collectEventTriggers).
template<typename Found>
void eventScripts(const CBattleInfoCallback & battle, const Unit & unit, CombatEventType event, Found && found)
{
	for(const auto triggers = unit.getBonusesOfType(BonusType::COMBAT_EVENT_TRIGGER); const auto & bonus : *triggers)
	{
		const auto id = bonus->subtype.as<ScriptID>();
		if(!id.hasValue())
			continue;
		const auto & script = LIBRARY->scriptTypes()->getById(id);
		if(script.combatEventScript && script.combatEventScript->handlesEvent(battle, event))
			found(bonus, script);
	}
}
}

std::vector<Held> held(const CBattleInfoCallback & battle, const Unit & unit, CombatEventType event)
{
	std::vector<Held> result;
	eventScripts(battle, unit, event, [&](const std::shared_ptr<const Bonus> & bonus, const ScriptTypeDescription & script)
	{
		if(const auto kind = eventKind(script.combatEventScript->forecastImplementation(battle)))
			result.push_back({*kind, script.priority, bonus});
	});
	return result;
}

Survey survey(const CBattleInfoCallback & battle, const Unit & unit)
{
	Survey result;
	if(!unit.hasBonusOfType(BonusType::COMBAT_EVENT_TRIGGER) && !unit.hasBonusOfType(BonusType::ON_COMBAT_EVENT))
		return result;
	for(const auto event : eventsOfAnAttack)
	{
		eventScripts(battle, unit, event, [&](const std::shared_ptr<const Bonus> &, const ScriptTypeDescription & script)
		{
			const auto kind = eventKind(script.combatEventScript->forecastImplementation(battle));
			if(kind && (event == CombatEventType::AFTER_ATTACK || event == CombatEventType::AFTER_ATTACKED))
				result.followed = true;
			else if(result.unfollowed.empty())
				result.unfollowed = "attack-event reaction: " + script.identifier;
		});
		if(result.unfollowed.empty() && !unit.getBonusesOfType(BonusType::ON_COMBAT_EVENT,
			BonusCustomSubtype(static_cast<int>(event)))->empty())
			result.unfollowed = "attack-event reaction";
	}
	return result;
}
}

namespace battle::engagement::walking
{
namespace
{
/// Where a unit stands while the attack resolves: the attacker where it moved to.
BattleHex engagementStands(const Engagement & engagement, const CUnitState & unit)
{
	return unit.unitId() == engagement.attacker && engagement.leg.from.isValid() ? engagement.leg.from : unit.getPosition();
}

/// Counts a change of `unit`'s health that a reaction made, for the side opposite it.
void engagementReacted(const Engagement & engagement, Outcome & outcome, const CUnitState & unit, int64_t healthBefore,
	int64_t countBefore)
{
	walkRecord(engagement, outcome, unit.unitId(), unit.unitId() != engagement.attacker,
		healthBefore - unit.getAvailableHealth(), countBefore - unit.getCount());
}

/// nativeEvents' lifeDrain: the actor heals and raises by a part of the damage its blow dealt to
/// living victims.
void engagementLifeDrain(const Engagement & engagement, EngagementParty & party, CUnitState & actor, int64_t percent,
	const std::vector<EngagementTarget> & targets, Outcome & outcome)
{
	if(actor.getTotalHealth() == actor.getAvailableHealth())
		return;
	double total = 0;
	for(const auto & target : targets)
		if(auto * walked = party.get(target.unit); walked && walked->state().isLiving()
			&& walked->state().getPhantomInitialIntegrity() <= 0)
			total += static_cast<double>(target.damage);
	auto requested = static_cast<int64_t>(std::floor(total * static_cast<double>(percent) / 100));
	if(requested <= 0)
		return;
	const auto healthBefore = actor.getAvailableHealth();
	const auto countBefore = actor.getCount();
	actor.heal(requested, EHealLevel::RESURRECT, EHealPower::PERMANENT);
	engagementReacted(engagement, outcome, actor, healthBefore, countBefore);
}

/// nativeEvents' vampirism: the living actor heals, without raising, by a part in basis points
/// of what its blow took from any victim.
void engagementVampirism(const Engagement & engagement, CUnitState & actor, int64_t basisPoints,
	const std::vector<EngagementTarget> & targets, Outcome & outcome)
{
	if(!actor.alive() || actor.getAvailableHealth() >= actor.getTotalHealth())
		return;
	double total = 0;
	for(const auto & target : targets)
		total += std::min(std::max(0.0, static_cast<double>(target.damage)), std::max(0.0, static_cast<double>(target.healthBefore)));
	auto requested = static_cast<int64_t>(std::floor(total * std::max(0.0, static_cast<double>(basisPoints)) / 10000));
	if(requested <= 0)
		return;
	const auto healthBefore = actor.getAvailableHealth();
	const auto countBefore = actor.getCount();
	actor.heal(requested, EHealLevel::HEAL, EHealPower::PERMANENT);
	engagementReacted(engagement, outcome, actor, healthBefore, countBefore);
}

/// nativeEvents' fireShield: a melee attacker beside the struck bearer takes fire damage.
void engagementFireShield(const CBattleInfoCallback & battle, const Engagement & engagement, const Bonus & bonus,
	const CUnitState & bearer, CUnitState & attacker, bool ranged, const std::vector<EngagementTarget> & targets,
	Outcome & outcome)
{
	if(ranged || bearer.isClone())
		return;
	const auto entry = std::ranges::find(targets, bearer.unitId(), &EngagementTarget::unit);
	if(entry == targets.end() || !attacker.alive() || nativeAttackEventRules::fireImmune(attacker))
		return;
	const auto * spell = SpellID(SpellID::FIRE_SHIELD).toSpell();
	const auto parameters = bonus.parameters ? bonus.parameters->toCustom<JsonNode>() : JsonNode();
	const auto base = nativeAttackEventRules::fireShieldBase(battle, bearer, attacker, entry->healthBefore,
		entry->beforeDefense, bonus.val, engagementStands(engagement, attacker), engagementStands(engagement, bearer));
	auto amount = nativeAttackEventRules::delayedSpellDamage(battle, *spell, bearer, attacker, base, parameters["mdrPenetration"]);
	if(amount <= 0)
		return;
	const auto healthBefore = attacker.getAvailableHealth();
	const auto countBefore = attacker.getCount();
	attacker.damage(amount, false, DamageProvenance::SPELL);
	engagementReacted(engagement, outcome, attacker, healthBefore, countBefore);
}

/// nativeEvents' deathStare: creatures of the target die outright. Its chance is a binomial
/// draw capped at its rounded-up share of the actor's creatures: the walk takes the cap at
/// the actor's high end, none at its low end, and the share rounded down in the middle.
void engagementDeathStare(const CBattleInfoCallback & battle, const Engagement & engagement, const Bonus & bonus,
	CUnitState & actor, CUnitState * target, bool ranged, Roll roll, bool chances, Outcome & outcome)
{
	if(!actor.alive() || !target || !target->alive())
		return;
	const auto parameters = bonus.parameters ? bonus.parameters->toCustom<JsonNode>() : JsonNode();
	const auto situation = parameters["situation"].isString() ? parameters["situation"].String() : std::string("melee");
	int64_t killed = 0;
	if(situation == "commander")
	{
		if(target->unitLevel() <= 0)
			return;
		killed = static_cast<int64_t>(std::floor(static_cast<double>(actor.unitLevel()) * bonus.val / target->unitLevel()));
	}
	else
	{
		if(situation != nativeAttackEventRules::deathStareSituation(battle, actor, *target, ranged))
			return;
		const int chance = newHorizonsHeroes::deathStareChanceBasisPoints(actor, battle.battleGetOwnerHero(&actor), bonus.val);
		if(chance <= 0)
			return;
		const double probability = chance / 10000.0;
		const auto cap = static_cast<int64_t>(std::ceil(actor.getCount() * probability));
		const auto favoured = engagementFavoured(roll, chances, actor.unitId() == engagement.attacker);
		if(chance >= 10000)
			killed = cap;
		else if(favoured)
			killed = *favoured ? cap : 0;
		else if(chances && roll == Roll::MID)
			killed = std::min(cap, static_cast<int64_t>(std::floor(actor.getCount() * probability)));
	}
	const auto * spell = parameters["spell"].isString()
		? dynamic_cast<const CSpell *>(LIBRARY->spells()->getByName(parameters["spell"].String()))
		: SpellID(SpellID::DEATH_STARE).toSpell();
	if(killed <= 0 || !spell || !nativeAttackEventRules::receptive(battle, actor, *spell, *target))
		return;
	auto amount = killed * target->getMaxHealth();
	const auto healthBefore = target->getAvailableHealth();
	const auto countBefore = target->getCount();
	target->damage(amount, false, DamageProvenance::SPELL);
	engagementReacted(engagement, outcome, *target, healthBefore, countBefore);
}
}

void engagementCollect(const CBattleInfoCallback & battle, const CUnitState & unit, CombatEventType event, uint32_t other,
	std::vector<EngagementReaction> & into)
{
	for(auto & reaction : events::held(battle, unit, event))
		into.push_back({std::move(reaction), unit.unitId(), other});
}

void engagementReact(const CBattleInfoCallback & battle, EngagementParty & party, std::vector<EngagementReaction> reactions,
	const std::vector<EngagementTarget> & targets, bool ranged, Roll roll, bool chances, Outcome & outcome)
{
	const auto & engagement = party.engagement;
	std::ranges::stable_sort(reactions, {}, [](const EngagementReaction & reaction) { return reaction.held.priority; });
	for(const auto & reaction : reactions)
	{
		auto * self = party.get(reaction.self);
		auto * other = party.get(reaction.other);
		if(!self)
			continue;
		const auto & bonus = *reaction.held.bonus;
		switch(reaction.held.kind)
		{
			case events::Kind::LIFE_DRAIN:
				engagementLifeDrain(engagement, party, self->state(), bonus.val, targets, outcome);
				break;
			case events::Kind::VAMPIRISM:
				engagementVampirism(engagement, self->state(), bonus.val, targets, outcome);
				break;
			case events::Kind::FIRE_SHIELD:
				if(other)
					engagementFireShield(battle, engagement, bonus, self->state(), other->state(), ranged, targets, outcome);
				break;
			case events::Kind::DEATH_STARE:
				engagementDeathStare(battle, engagement, bonus, self->state(), other ? &other->state() : nullptr, ranged, roll,
					chances, outcome);
				break;
		}
	}
}
}

VCMI_LIB_NAMESPACE_END
