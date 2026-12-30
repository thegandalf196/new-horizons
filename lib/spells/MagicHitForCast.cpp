/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "MagicHitForCast.h"

#include "CSpell.h"
#include "ISpellMechanics.h"
#include "ObstacleCasterProxy.h"
#include "MagicalDamageReduction.h"
#include "../battle/CBattleInfoCallback.h"
#include "../battle/IBattleState.h"
#include "../battle/Unit.h"
#include "../battle/resistance/ResistanceAttack.h"
#include "../battle/resistance/ResistanceMagicPenetration.h"
#include "../battle/resistance/ResistanceMagicSources.h"
#include "../bonuses/BonusCustomTypes.h"
#include "../json/JsonNode.h"
#include "../mapObjects/CGHeroInstance.h"

#include <vcmi/spells/Caster.h>

VCMI_LIB_NAMESPACE_BEGIN

namespace resistance
{
namespace
{
MagicOrigin magicHitOriginOf(const CSpell & spell, const spells::Caster * caster, spells::Mode mode)
{
	const bool hero = caster && caster->getHeroCaster();
	// A hero's cast, the same spell after a mirror turned it, and what the
	// cast left on the field. An automatic cast of an artifact is none of these.
	if(hero && (mode == spells::Mode::HERO || mode == spells::Mode::MAGIC_MIRROR))
		return MagicOrigin::HERO_SPELL;
	if(mode == spells::Mode::PASSIVE && dynamic_cast<const spells::ObstacleCasterProxy *>(caster))
		return MagicOrigin::HERO_SPELL;
	return spell.isCreatureAbility() ? MagicOrigin::CREATURE_ABILITY : MagicOrigin::CREATURE_SPELL;
}

/// Immunities negated for the whole battle. The value of the bonus is the percentage of Magic Resistance
/// that creatures keep: with 0 nothing natural protects anybody, with more an immunity counts as pierced.
void applyNegatedImmunities(MagicHit & hit, const battle::Unit & target)
{
	static const BonusSubtypeID battleWide(BonusCustomSubtype::immunityBattleWide);
	if(!target.hasBonusOfType(BonusType::NEGATE_ALL_NATURAL_IMMUNITIES, battleWide))
		return;
	hit.keptPercent = std::clamp(target.valOfBonuses(BonusType::NEGATE_ALL_NATURAL_IMMUNITIES, battleWide), 0, 100);
	hit.bypassesResistance = hit.keptPercent == 0;
	if(!hit.bypassesResistance)
	{
		hit.piercesImmunities = true;
		hit.passesGrounding = true;
	}
}

/// Everything but the origin and the points of the cast.
std::optional<MagicHit> magicHitBasisOf(const CBattleInfoCallback & battle, const CSpell & spell, const battle::Unit & target)
{
	const auto * state = battle.getBattle();
	if(!state || !spell.isMagical() || !rulesActive(state->getMagicRules()))
		return std::nullopt;
	MagicHit hit;
	hit.target = &target;
	hit.spell = spell.getId();
	hit.spellLevel = battle.battleGetSpellLevel(spell.getId());
	applyNegatedImmunities(hit, target);
	hit.situationalBasisPoints = magicSituationalBasisPoints(battle, target);
	hit.penetrationOfTheHitBasisPoints = storedPenetrationBasisPoints(target);
	// Only damage has an element; the other effects of the spell meet the plain Magic Resistance.
	if(spell.isDamage())
		hit.element = spell.getDamageElement();
	hit.spellPenetrationBasisPoints = int64_t{spell.getMagicPenetration()} * 100;
	if(spell.piercesImmunities())
	{
		hit.piercesImmunities = true;
		hit.passesGrounding = true;
	}
	return hit;
}
}

namespace
{
std::optional<MagicHitRecord> magicHitWithCasterPerks(const CBattleInfoCallback & battle, const CSpell & spell,
	const spells::Caster * caster, spells::Mode mode, const battle::Unit & target, int64_t castPenetrationBasisPoints,
	bool ownHitOfTheSpell = true)
{
	auto hit = magicHitBasisOf(battle, spell, target);
	if(!hit)
		return std::nullopt;
	const auto & magicRules = battle.getBattle()->getMagicRules();
	hit->origin = magicHitOriginOf(spell, caster, mode);
	if(ownHitOfTheSpell && spell.ignoresMagicResistance())
		hit->bypassesResistance = true;
	// Only the hero's own cast carries the hero's perks, and only against the
	// other side; a mirrored spell carries none.
	if(mode == spells::Mode::HERO && caster && caster->getHeroCaster()
		&& battle.battleGetOwner(&target) != caster->getCasterOwner())
	{
		hit->dealer = caster->getHeroCaster();
		hit->penetrationOfTheHitBasisPoints += heroCastPenetrationBasisPoints(caster->getHeroCaster(), magicRules, spell.getId())
			+ castPenetrationBasisPoints;
	}
	return resolveMagicHit(magicRules, *hit);
}

}

std::optional<MagicHitRecord> magicHitFor(const CBattleInfoCallback & battle, const CSpell & spell,
	const spells::Caster * caster, spells::Mode mode, const battle::Unit & target)
{
	return magicHitWithCasterPerks(battle, spell, caster, mode, target, 0);
}

namespace
{
std::optional<MagicHitRecord> magicHitOfMechanics(const CBattleInfoCallback & battle, const CSpell & spell,
	const spells::Mechanics & mechanics, const battle::Unit & target, bool ownHitOfTheSpell)
{
	const auto * caster = mechanics.caster;
	const auto mode = mechanics.isGenuineHeroCast() ? spells::Mode::HERO
		: mechanics.isMagicMirror() ? spells::Mode::MAGIC_MIRROR
		: dynamic_cast<const spells::ObstacleCasterProxy *>(caster) ? spells::Mode::PASSIVE : spells::Mode::CREATURE_ACTIVE;
	const auto formula = mechanics.carriesOverwhelmingFormula() ? OVERWHELMING_FORMULA_PENETRATION_BASIS_POINTS : 0;
	return magicHitWithCasterPerks(battle, spell, caster, mode, target, formula, ownHitOfTheSpell);
}
}

std::optional<MagicHitRecord> magicHitFor(const CBattleInfoCallback & battle, const CSpell & spell,
	const spells::Mechanics & mechanics, const battle::Unit & target)
{
	return magicHitOfMechanics(battle, spell, mechanics, target, true);
}

std::optional<MagicHitRecord> magicHitForSpill(const CBattleInfoCallback & battle, const CSpell & spell,
	const spells::Mechanics & mechanics, const battle::Unit & target)
{
	return magicHitOfMechanics(battle, spell, mechanics, target, false);
}

bool leftByHeroCast(const JsonNode * capturedByCast)
{
	// Written by the cast of a hero and by nothing else; a number either way,
	// because a script hands integers back as floating point.
	return capturedByCast && capturedByCast->isStruct() && (*capturedByCast)["sourceHeroCasterId"].isNumber();
}

std::optional<MagicHitRecord> magicHitForDelayed(const CBattleInfoCallback & battle, const CSpell & spell,
	const JsonNode * capturedByCast, const battle::Unit & target)
{
	auto hit = magicHitBasisOf(battle, spell, target);
	if(!hit)
		return std::nullopt;
	hit->origin = leftByHeroCast(capturedByCast) ? MagicOrigin::HERO_SPELL
		: spell.isCreatureAbility() ? MagicOrigin::CREATURE_ABILITY : MagicOrigin::CREATURE_SPELL;
	return resolveMagicHit(battle.getBattle()->getMagicRules(), *hit);
}

std::optional<MagicHitRecord> magicHitForCastRemainder(const CBattleInfoCallback & battle, const CSpell & spell,
	const battle::Unit & target)
{
	auto hit = magicHitBasisOf(battle, spell, target);
	if(!hit)
		return std::nullopt;
	hit->origin = MagicOrigin::HERO_SPELL;
	return resolveMagicHit(battle.getBattle()->getMagicRules(), *hit);
}

std::optional<MagicHitRecord> magicHitForShare(const CBattleInfoCallback & battle, const CSpell & spell,
	const battle::Unit & target)
{
	auto hit = magicHitBasisOf(battle, spell, target);
	if(!hit)
		return std::nullopt;
	hit->origin = MagicOrigin::TRANSFERRED;
	hit->bypassesResistance = true;
	return resolveMagicHit(battle.getBattle()->getMagicRules(), *hit);
}

std::optional<MagicHitRecord> magicHitForReturn(const CBattleInfoCallback & battle, const CSpell & spell,
	const battle::Unit & target)
{
	auto hit = magicHitBasisOf(battle, spell, target);
	if(!hit)
		return std::nullopt;
	hit->origin = MagicOrigin::REFLECTED;
	// A return carries no penetration, not even the spell's own.
	hit->penetrationOfTheHitBasisPoints = 0;
	hit->spellPenetrationBasisPoints = 0;
	hit->passesGrounding = true;
	return resolveMagicHit(battle.getBattle()->getMagicRules(), *hit);
}

std::optional<MagicHitRecord> magicHitForFullBypass(const CBattleInfoCallback & battle, const CSpell & spell,
	const battle::Unit & target)
{
	auto hit = magicHitBasisOf(battle, spell, target);
	if(!hit)
		return std::nullopt;
	hit->origin = MagicOrigin::HERO_SPELL;
	hit->bypassesResistance = true;
	hit->passesGrounding = true;
	return resolveMagicHit(battle.getBattle()->getMagicRules(), *hit);
}

std::optional<int32_t> magicResistanceForAbility(const CBattleInfoCallback & battle, const battle::Unit & target,
	SpellDamageElement element)
{
	const auto * state = battle.getBattle();
	if(!state || !rulesActive(state->getMagicRules()))
		return std::nullopt;
	MagicHit hit;
	hit.target = &target;
	hit.origin = MagicOrigin::CREATURE_ABILITY;
	hit.element = element;
	applyNegatedImmunities(hit, target);
	hit.situationalBasisPoints = magicSituationalBasisPoints(battle, target);
	hit.penetrationOfTheHitBasisPoints = storedPenetrationBasisPoints(target);
	return usedForMagicHit(state->getMagicRules(), hit);
}

namespace
{
MagicHit magicHitOfAttack(const CBattleInfoCallback & battle, const battle::Unit * attacker, const battle::Unit & defender,
	int64_t penetrationOfTheAttackBasisPoints, bool magicShot)
{
	MagicHit hit;
	hit.target = &defender;
	hit.dealer = attacker;
	hit.origin = magicShot ? MagicOrigin::MAGIC_SHOT : MagicOrigin::CREATURE_ABILITY;
	applyNegatedImmunities(hit, defender);
	hit.situationalBasisPoints = magicSituationalBasisPoints(battle, defender);
	hit.penetrationOfTheHitBasisPoints = storedPenetrationBasisPoints(defender) + std::max<int64_t>(0, penetrationOfTheAttackBasisPoints);
	return hit;
}
}

std::optional<int32_t> magicResistanceForAttack(const CBattleInfoCallback & battle, const battle::Unit * attacker,
	const battle::Unit & defender, int64_t penetrationOfTheAttackBasisPoints, bool magicShot)
{
	const auto * state = battle.getBattle();
	if(!state || !rulesActive(state->getMagicRules()))
		return std::nullopt;
	return usedForMagicHit(state->getMagicRules(), magicHitOfAttack(battle, attacker, defender, penetrationOfTheAttackBasisPoints, magicShot));
}

std::optional<Breakdown> magicBreakdownForAttack(const CBattleInfoCallback & battle, const battle::Unit * attacker,
	const battle::Unit & defender, int64_t penetrationOfTheAttackBasisPoints, bool magicShot)
{
	const auto * state = battle.getBattle();
	if(!state || !rulesActive(state->getMagicRules()))
		return std::nullopt;
	return forMagicHit(state->getMagicRules(), magicHitOfAttack(battle, attacker, defender, penetrationOfTheAttackBasisPoints, magicShot));
}

std::optional<int32_t> shownMagicResistance(const CBattleInfoCallback & battle, const battle::Unit & target)
{
	const auto * state = battle.getBattle();
	if(!state || !rulesActive(state->getMagicRules()))
		return std::nullopt;
	MagicHit hit;
	hit.target = &target;
	applyNegatedImmunities(hit, target);
	hit.situationalBasisPoints = magicSituationalBasisPoints(battle, target);
	return usedForMagicHit(state->getMagicRules(), hit);
}

std::optional<int32_t> shownMagicResistance(const JsonNode & magicRules, const IBonusBearer & bearer, int64_t situationalBasisPoints)
{
	MagicHit hit;
	hit.target = &bearer;
	hit.situationalBasisPoints = situationalBasisPoints;
	return usedForMagicHit(magicRules, hit);
}
}

VCMI_LIB_NAMESPACE_END
