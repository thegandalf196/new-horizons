/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "MagicHitForCast.h"

#include "CSpell.h"
#include "ObstacleCasterProxy.h"
#include "../battle/CBattleInfoCallback.h"
#include "../battle/IBattleState.h"
#include "../battle/Unit.h"
#include "../battle/resistance/ResistanceAttack.h"
#include "../battle/resistance/ResistanceMagicPenetration.h"
#include "../battle/resistance/ResistanceMagicSources.h"
#include "../bonuses/BonusCustomTypes.h"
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
	// The Orb's battle-wide row: nothing natural protects anybody.
	hit.bypassesResistance = target.hasBonusOfType(BonusType::NEGATE_ALL_NATURAL_IMMUNITIES, BonusCustomSubtype::immunityBattleWide);
	hit.situationalBasisPoints = magicSituationalBasisPoints(battle, target);
	hit.penetrationOfTheHitBasisPoints = storedPenetrationBasisPoints(target);
	return hit;
}
}

std::optional<MagicHitRecord> magicHitFor(const CBattleInfoCallback & battle, const CSpell & spell,
	const spells::Caster * caster, spells::Mode mode, const battle::Unit & target)
{
	auto hit = magicHitBasisOf(battle, spell, target);
	if(!hit)
		return std::nullopt;
	const auto & magicRules = battle.getBattle()->getMagicRules();
	hit->origin = magicHitOriginOf(spell, caster, mode);
	// Only the hero's own cast carries the hero's perks, and only against the
	// other side; a mirrored spell carries none.
	if(mode == spells::Mode::HERO && caster && caster->getHeroCaster()
		&& battle.battleGetOwner(&target) != caster->getCasterOwner())
	{
		hit->dealer = caster->getHeroCaster();
		hit->penetrationOfTheHitBasisPoints += heroCastPenetrationBasisPoints(caster->getHeroCaster(), magicRules, spell.getId());
	}
	return resolveMagicHit(magicRules, *hit);
}

std::optional<MagicHitRecord> magicHitForDelayed(const CBattleInfoCallback & battle, const CSpell & spell,
	bool leftByHeroCast, const battle::Unit & target)
{
	auto hit = magicHitBasisOf(battle, spell, target);
	if(!hit)
		return std::nullopt;
	hit->origin = leftByHeroCast ? MagicOrigin::HERO_SPELL
		: spell.isCreatureAbility() ? MagicOrigin::CREATURE_ABILITY : MagicOrigin::CREATURE_SPELL;
	return resolveMagicHit(battle.getBattle()->getMagicRules(), *hit);
}
}

VCMI_LIB_NAMESPACE_END
