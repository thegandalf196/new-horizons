/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "ObstacleTriggerQueries.h"

#include "CBattleInfoCallback.h"
#include "CObstacleInstance.h"
#include "CUnitState.h"
#include "IBattleState.h"
#include "../mapObjects/CGHeroInstance.h"
#include "../spells/CSpell.h"
#include "../spells/ISpellMechanics.h"
#include "../spells/NewHorizonsFireWall.h"
#include "../spells/NewHorizonsMagic.h"
#include "../spells/ObstacleCasterProxy.h"
#include "../spells/Problem.h"
#include "../spells/SpellDamageContext.h"
#include "../spells/effects/native/Damage.h"

VCMI_LIB_NAMESPACE_BEGIN

namespace obstacleTriggers
{
namespace
{
bool canonicalFireWall(const CBattleInfoCallback & battle, const SpellCreatedObstacle & obstacle)
{
	return newHorizonsMagic::rulesActive(battle.getBattle()->getMagicRules())
		&& newHorizonsMagic::isFireWall(SpellID(obstacle.ID));
}
}

bool exempt(const CBattleInfoCallback & battle, const battle::Unit & unit, const SpellCreatedObstacle & obstacle,
	bool airborneTransit)
{
	// Canonical NH Land Mine is a hidden, hostile-ground-only trap: allied or airborne units
	// neither consume the mine nor learn where it is.
	const auto & rules = battle.getBattle()->getMagicRules();
	const bool flying = unit.hasBonusOfType(BonusType::FLYING);
	if(newHorizonsMagic::rulesActive(rules) && newHorizonsMagic::isLandMine(SpellID(obstacle.ID)))
		return flying || battle.battleGetOwner(&unit) == battle.getBattle()->getSidePlayer(obstacle.casterSide);
	if(!canonicalFireWall(battle, obstacle))
		return false;
	const bool flyingImmune = flying && (airborneTransit || !newHorizonsFireWall::groundedFlyersBurn(rules));
	const bool alreadyTriggered = obstacle.lastTriggerUnit == static_cast<si32>(unit.unitId())
		&& obstacle.lastTriggerActivation == battle.getBattle()->getActivationSerial();
	return flyingImmune || alreadyTriggered || unit.hasBonusOfType(BonusType::FIRE_WALL_PROTECTION);
}

bool reveals(const CBattleInfoCallback & battle, const battle::Unit & unit, const SpellCreatedObstacle & obstacle)
{
	return !obstacle.hidden || !battle.battleIsObstacleVisibleForSide(obstacle, unit.unitSide());
}

bool withCast(const CBattleInfoCallback & battle, const battle::Unit & unit, const SpellCreatedObstacle & obstacle,
	const std::function<void(spells::BattleCast &, const battle::Target &)> & use)
{
	if(!obstacle.triggersEffects() || !obstacle.getTrigger().hasValue())
		return false;
	// A neutral obstacle (casterSide NONE) belongs to no side and impedes units of both: it acts
	// as hostile to whichever unit triggers it.
	const auto side = unit.unitSide();
	const bool neutral = obstacle.casterSide != BattleSide::ATTACKER && obstacle.casterSide != BattleSide::DEFENDER;
	const auto casterSide = neutral ? CBattleInfoEssentials::otherSide(side) : obstacle.casterSide;
	const auto * hero = neutral ? nullptr : battle.battleGetFightingHero(casterSide);
	auto caster = spells::ObstacleCasterProxy(battle.getBattle()->getSidePlayer(casterSide), hero, obstacle);
	const auto * spell = obstacle.getTrigger().toSpell();
	auto cast = spells::BattleCast(&battle, &caster, spells::Mode::PASSIVE, spell);
	if(canonicalFireWall(battle, obstacle))
		cast.setForceNonSmartTargeting(true);
	spells::detail::ProblemImpl ignored;
	const auto target = battle::Target(1, battle::Destination(&unit));
	// An immune unit neither reveals the obstacle nor takes its effect.
	if(!spell->battleMechanics(&cast)->canBeCastAt(target, ignored))
		return false;
	use(cast, target);
	return true;
}

int64_t strike(const CBattleInfoCallback & battle, battle::CUnitState & unit, const SpellCreatedObstacle & obstacle)
{
	int64_t dealt = 0;
	withCast(battle, unit, obstacle, [&](spells::BattleCast & cast, const battle::Target &)
	{
		const auto mechanics = cast.getSpell()->battleMechanics(&cast);
		mechanics->forEachEffect([&](const spells::effects::Effect & effect)
		{
			const auto * damage = dynamic_cast<const spells::effects::native::Damage *>(&effect);
			if(!damage || !unit.alive())
				return false;
			auto amount = damage->damageForTarget(0, mechanics.get(), &unit);
			std::optional<battle::VowCasualtyQuota> quota;
			const auto context = spells::previewSpellDamageContext(*mechanics, unit, quota);
			const auto before = unit.getAvailableHealth();
			unit.damageWithContext(amount, false, battle::DamageProvenance::SPELL, context);
			dealt += before - unit.getAvailableHealth();
			return false;
		});
	});
	return dealt;
}

bool stops(const CObstacleInstance & obstacle, const battle::Unit & unit)
{
	return obstacle.stopsMovement() && !unit.hasBonusOfType(BonusType::FLYING);
}
}

VCMI_LIB_NAMESPACE_END
