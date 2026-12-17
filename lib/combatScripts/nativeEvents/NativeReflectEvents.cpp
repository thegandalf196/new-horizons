/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt and AUTHORS. */
#include "StdInc.h"
#include "NativeEventCommon.h"
#include "../../bonuses/BonusFilter.h"
#include "../../bonuses/BonusList.h"
#include "../../spells/CSpell.h"
#include "../../spells/IncomingMagicalDamage.h"
#include "../../battle/NewHorizonsFrostMantle.h"
#include "../../battle/CUnitState.h"
#include "../../battle/BodyHealthLoss.h"
#include "../../bonuses/BonusParameters.h"
#include "../../networkPacks/SetStackEffect.h"
#include "../../networkPacks/PacksForClientBattle.h"
#include <limits>
#include <cmath>

namespace nativeEvents
{
namespace
{
bool fireImmune(const battle::Unit & actor)
{
	if(spells::immuneToElementDamage(actor, SpellDamageElement::FIRE))
		return true;
	static const auto filters = []
	{
		std::array<std::pair<CSelector, std::string>, 3> values;
		const std::array<std::string, 3> names{"SPELL_SCHOOL_IMMUNITY", "NEGATIVE_EFFECTS_IMMUNITY", "SPELL_DAMAGE_REDUCTION"};
		for(size_t i = 0; i < names.size(); ++i)
		{
			BonusFilter filter;
			filter.type = names[i];
			values[i] = filter.compile();
		}
		return values;
	}();
	for(size_t i = 0; i < filters.size(); ++i)
	{
		const auto records = actor.getBonuses(filters[i].first, filters[i].second);
		if(std::any_of(records->begin(), records->end(), [i](const auto & bonus)
			{ return bonus->subtype.toString() == "fire" && (i != 2 || bonus->val >= 100); }))
			return true;
	}
	return false;
}

/// Rate in basis points of the HP lost, rounded down and saturating.
int64_t fireShieldReturnDamage(int64_t lost, int64_t rate)
{
	if(lost <= 0 || rate <= 0)
		return 0;
	const auto maximum = std::numeric_limits<int64_t>::max();
	const auto whole = lost / 10000;
	if(whole > maximum / rate)
		return maximum;
	const auto residue = lost % 10000;
	const auto remainder = residue * (rate / 10000) + residue * (rate % 10000) / 10000;
	const auto integral = whole * rate;
	return integral > maximum - remainder ? maximum : integral + remainder;
}

void fireShield(const Context & context)
{
	const auto * attacker = context.other;
	const auto & bearer = *context.self;
	if(context.payload.ranged || !attacker || bearer.isClone()) return;
	const auto entry = std::find_if(context.payload.targets.begin(), context.payload.targets.end(), [&](const auto & target)
		{ return target.unit && target.unit->unitId() == bearer.unitId(); });
	if(entry == context.payload.targets.end()) return;
	int64_t ordinaryRate = 0;
	const auto script = ScriptID(ScriptID::decode("core:fireShield"));
	const auto fireShields = bearer.getUnstackedBonuses(Selector::typeSubtype(BonusType::COMBAT_EVENT_TRIGGER,
		BonusSubtypeID(script)));
	for(const auto & bonus : *fireShields)
		ordinaryRate = std::max(ordinaryRate, int64_t{bonus->val} * 100);
	const bool adjacent = context.battle.isMeleeAttackPossible(attacker, &bearer);
	if(!attacker->alive() || fireImmune(*attacker))
		return;
	ordinaryRate = std::max(ordinaryRate, static_cast<int64_t>(number(context.parameters, "val")) * 100);
	const auto * sourceSpell = spell("core:fireShield");
	if(!sourceSpell) throw std::runtime_error("Unknown Fire Shield spell");
	const auto base = adjacent ? fireShieldReturnDamage(
		std::min(entry->healthBeforeAttack, entry->damageBeforeDefense), ordinaryRate) : 0;
	const auto amount = adjustDamage(context, *sourceSpell, bearer, *attacker, base);
	if(amount <= 0) return;
	animation(context, bearer, "C05SPF0", "FIRESHIE", 1.0, true);
	const auto result = damage(context, *attacker, amount, &bearer, true);
	spellDamageLog(context, *sourceSpell, attacker, result.first, result.second);
}

/// Adelaide's Frost Mantle: a melee hit on the cloaked stack returns part of its
/// damage as Frost Ring (Water) damage and chills the attacker's Initiative.
void frostMantle(const Context & context)
{
	const auto * attacker = context.other;
	const auto & bearer = *context.self;
	if(context.payload.ranged || !attacker || !attacker->alive() || bearer.isClone()
		|| attacker->unitSide() == bearer.unitSide() || !context.battle.isMeleeAttackPossible(attacker, &bearer))
		return;
	const auto entry = std::find_if(context.payload.targets.begin(), context.payload.targets.end(), [&](const auto & target)
		{ return target.unit && target.unit->unitId() == bearer.unitId(); });
	if(entry == context.payload.targets.end()) return;
	const auto * sourceSpell = spell("core:frostRing");
	if(!sourceSpell) throw std::runtime_error("Unknown Frost Ring spell");
	const double reflectable = std::min(static_cast<double>(entry->healthBeforeAttack), static_cast<double>(entry->damageBeforeDefense));
	const auto amount = adjustDamage(context, *sourceSpell, bearer, *attacker,
		static_cast<int64_t>(std::floor(reflectable * number(context.parameters, "val") / 100)));
	if(amount > 0)
	{
		animation(context, *attacker, "C07SPW", "FROSTING", 1.0, true);
		const auto result = damage(context, *attacker, amount, &bearer, true);
		spellDamageLog(context, *sourceSpell, attacker, result.first, result.second);
	}
	// The chill comes with the returned hit: an attacker immune to Frost Ring's
	// Water damage is not chilled. Spell Grounding stops the damage, not the chill.
	if(!attacker->alive() || spells::immuneToDamageOf(*sourceSpell, *attacker)) return;
	if(const auto chill = newHorizonsFrostMantle::chillFor(context.battle, context.battle.battleGetFightingHero(bearer.unitSide()), *attacker))
		addBonus(context, *attacker, *chill, false); // Refreshes an existing chill instead of stacking.
}

const battle::Unit * sourceOnSide(const Context & context, bool includeBearer)
{
	if(context.parameters["casterSide"].isNull()) return nullptr;
	const auto side = static_cast<BattleSide>(static_cast<int>(number(context.parameters, "casterSide")));
	if(includeBearer && context.self && context.self->unitSide() == side) return context.self;
	if(context.other && context.other->unitSide() == side) return context.other;
	const auto candidates = context.battle.battleGetUnitsIf([&](const battle::Unit * unit) { return unit->unitSide() == side; });
	return candidates.empty() ? nullptr : candidates.front();
}

double actualDamage(const AttackedTarget & target)
{
	if(!target.unit) return 0;
	return std::min(std::max(0.0, static_cast<double>(target.damage)), std::max(0.0, static_cast<double>(target.healthBeforeAttack)));
}

void hexOfPain(const Context & context)
{
	if(!context.self || !context.self->alive()) return;
	const auto * source = sourceOnSide(context, false);
	if(!source) return;
	const auto * sourceSpell = spell("new-horizons:hexOfPain");
	if(!sourceSpell) throw std::runtime_error("Unknown Hex of Pain spell");
	double inflicted = 0;
	for(const auto & target : context.payload.targets) inflicted += actualDamage(target);
	const double share = std::floor(inflicted * number(context.parameters, "damageSharePercent") / 100);
	const auto amount = adjustDamage(context, *sourceSpell, *source, *context.self,
		static_cast<int64_t>(number(context.parameters, "val") + share));
	if(amount <= 0) return;
	const auto result = damage(context, *context.self, amount, source, true);
	spellDamageLog(context, *sourceSpell, context.self, result.first, result.second);
}

void shadowGift(const Context & context)
{
	if(!context.self || !context.self->alive()) return;
	const auto * source = sourceOnSide(context, true);
	if(!source) return;
	const auto * sourceSpell = spell("new-horizons:shadowGift");
	if(!sourceSpell) throw std::runtime_error("Unknown Shadow Gift spell");
	for(const auto & target : context.payload.targets)
	{
		const double inflicted = actualDamage(target);
		if(!target.unit || target.unit == context.self || inflicted <= 0) continue;
		const double raw = std::floor(inflicted * number(context.parameters, "val") / 10000);
		if(raw <= 0) continue;
		const auto amount = adjustDamage(context, *sourceSpell, *source, *target.unit, static_cast<int64_t>(raw));
		if(amount <= 0) continue;
		const auto result = damage(context, *target.unit, amount, source, true, sourceSpell);
		spellDamageLog(context, *sourceSpell, target.unit, result.first, result.second);
	}
}
}

std::shared_ptr<ICombatEventScript> reflectEvent(const std::string & path)
{
	if(path == "combat/fireShield") return event(fireShield, {CombatEventType::AFTER_ATTACKED});
	if(path == "combat/frostMantle") return event(frostMantle, {CombatEventType::AFTER_ATTACKED});
	if(path == "combat/hexOfPain") return event(hexOfPain, {CombatEventType::AFTER_ATTACK}, CombatEventForecastImplementation::CANONICAL_HEX_OF_PAIN);
	if(path == "combat/shadowGift") return event(shadowGift, {CombatEventType::AFTER_ATTACK});
	return nullptr;
}
}
