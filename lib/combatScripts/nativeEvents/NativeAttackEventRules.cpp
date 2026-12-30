/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt and AUTHORS. */
#include "StdInc.h"
#include "../../spells/SpellDamageBonuses.h"
#include "../NativeAttackEventRules.h"
#include "../../battle/CBattleInfoCallback.h"
#include "../../battle/IBattleState.h"
#include "../../bonuses/BonusFilter.h"
#include "../../bonuses/BonusList.h"
#include "../../json/JsonNode.h"
#include "../../mapObjects/CGHeroInstance.h"
#include "../../scripting/ScriptService.h"
#include "../../spells/AbilityCaster.h"
#include "../../spells/CSpell.h"
#include "../../spells/IncomingMagicalDamage.h"
#include "../../spells/ISpellMechanics.h"
#include "../../spells/MagicHitForCast.h"
#include "../../spells/NewHorizonsMagic.h"
#include "../../spells/NewHorizonsMetamagicEffects.h"
#include <limits>

namespace nativeAttackEventRules
{
namespace
{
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
}

bool fireImmune(const battle::Unit & unit)
{
	if(spells::immuneToElementDamage(unit, SpellDamageElement::FIRE))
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
		const auto records = unit.getBonuses(filters[i].first, filters[i].second);
		if(std::any_of(records->begin(), records->end(), [i](const auto & bonus)
			{ return bonus->subtype.toString() == "fire" && (i != 2 || bonus->val >= 100); }))
			return true;
	}
	return false;
}

int64_t fireShieldBase(const CBattleInfoCallback & battle, const battle::Unit & bearer, const battle::Unit & attacker,
	int64_t healthBefore, int64_t beforeDefense, int64_t parameterPercent, BattleHex attackerPos, BattleHex bearerPos)
{
	int64_t rate = 0;
	const auto script = ScriptID(ScriptID::decode("core:fireShield"));
	const auto fireShields = bearer.getUnstackedBonuses(Selector::typeSubtype(BonusType::COMBAT_EVENT_TRIGGER,
		BonusSubtypeID(script)));
	for(const auto & bonus : *fireShields)
		rate = std::max(rate, int64_t{bonus->val} * 100);
	rate = std::max(rate, parameterPercent * 100);
	if(!battle.isMeleeAttackPossible(&attacker, &bearer, attackerPos, bearerPos))
		return 0;
	return fireShieldReturnDamage(std::min(healthBefore, beforeDefense), rate);
}

int64_t delayedSpellDamage(const CBattleInfoCallback & battle, const CSpell & spell, const battle::Unit & source,
	const battle::Unit & target, int64_t rawDamage, const JsonNode & penetration)
{
	const spells::Caster * caster = battle.battleGetFightingHero(source.unitSide());
	if(!caster) caster = &source;
	const auto * state = battle.getBattle();
	const bool fractional = state && newHorizonsMagic::rulesActive(state->getMagicRules())
		&& state->getMagicRules()["rulesetVersion"].Integer() == newHorizonsMagic::SCHOOL_RANK_POWER_COEFFICIENT_RULESET_VERSION;
	const int perkReduction = spell.isMagical() ? battle.battleGetPerkMagicalReductionBasisPoints(&target) : 0;
	// Damage of a stored effect: a hero spell when a hero's cast left the effect,
	// a creature's cast otherwise, whoever lends it Spell Power now.
	auto hit = resistance::magicHitForDelayed(battle, spell, &penetration, target);
	const auto added = state ? newHorizonsSpellDamage::storedHitBonuses(state->getMagicRules(), caster, &penetration) : std::nullopt;
	const auto ordinary = spell.adjustRawDamage(caster, &target, rawDamage, 0,
		battle.battleGetHoldTheLineMagicalReductionBasisPoints(&target), 100,
		battle.battleUsesNewHorizonsMultiplicativeMDR(), fractional, true, perkReduction, {}, hit ? &*hit : nullptr, added ? &*added : nullptr);
	return newHorizonsMetamagic::deferredSpellDamage(ordinary, &penetration,
		newHorizonsMetamagic::storedDamageAuthor(&penetration), battle, &target, caster->getCasterOwner(), hit.has_value(), added.has_value());
}

std::string deathStareSituation(const CBattleInfoCallback & battle, const battle::Unit & self, const battle::Unit & other,
	bool ranged)
{
	if(!ranged) return "melee";
	const bool distance = battle.battleHasDistancePenalty(&self, self.getPosition(), other.getPosition());
	const bool wall = battle.battleHasWallPenalty(&self, self.getPosition(), other.getPosition());
	if(distance && wall) return "rangedDistanceAndWallPenalty";
	if(distance) return "rangedDistancePenalty";
	if(wall) return "rangedWallPenalty";
	return "ranged";
}

bool receptive(const CBattleInfoCallback & battle, const battle::Unit & caster, const CSpell & spell,
	const battle::Unit & recipient)
{
	spells::AbilityCaster ability(&caster, 0);
	spells::BattleCast cast(&battle, &ability, spells::Mode::PASSIVE, &spell);
	auto mechanics = spell.battleMechanics(&cast);
	return recipient.isValidTarget(false) && !recipient.isInvincible() && mechanics && mechanics->isReceptive(&recipient);
}
}
