/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "EngagementChecks.h"

#include "../CBattleInfoCallback.h"
#include "../CUnitState.h"
#include "../NewHorizonsArmorer.h"
#include "../NewHorizonsBulwark.h"
#include "../NewHorizonsCombatSkills.h"
#include "../NewHorizonsFrozen.h"
#include "../NewHorizonsParalyzingGaze.h"
#include "../NewHorizonsSpecialtyProcs.h"
#include "../IBattleState.h"
#include "../../mapObjects/CGHeroInstance.h"

VCMI_LIB_NAMESPACE_BEGIN

namespace battle::engagement
{
int blowCount(const CBattleInfoCallback & battle, const Unit & attacker, BattleSide side, bool ranged)
{
	int blows = attacker.getTotalAttacks(ranged);
	if(const auto * hero = battle.battleGetFightingHero(side))
		blows += hero->valOfBonuses(BonusType::HERO_GRANTS_ATTACKS, BonusSubtypeID(attacker.creatureId()));
	return blows;
}

int volleyShots(const CBattleInfoCallback & battle, const Unit & shooter)
{
	const int shots = blowCount(battle, shooter, battle.playerToSide(battle.battleGetActionController(&shooter)), true);
	const auto state = shooter.acquireState();
	return std::max(1, state->shots.isLimited() ? std::min(shots, state->shots.available()) : shots);
}

namespace checks
{
namespace
{
/// State that the first hit of either side removes or uses up on the server, so that the
/// blows after it are struck differently; empty when the two units carry none.
std::string engagementConsumedState(const CBattleInfoCallback & battle, const Unit & attacker, const Unit & defender)
{
	static const CSelector untilBeingAttacked(Bonus::UntilBeingAttacked);
	static const CSelector untilAttack = CSelector(Bonus::UntilAttack).Or(CSelector(Bonus::UntilOwnAttack));
	for(const auto * unit : {&attacker, &defender})
	{
		if(unit->hasBonus(untilBeingAttacked))
			return "an effect that ends when the stack is attacked";
		if(unit->hasBonus(untilAttack))
			return "an effect that ends when the stack attacks";
		if(newHorizonsFrozen::isFrozen(*unit))
			return "Frozen";
		if(battle.battleHasBastionProtection(unit))
			return "Bastion";
		const auto side = battle.playerToSide(battle.battleGetOwner(unit));
		if((side == BattleSide::ATTACKER || side == BattleSide::DEFENDER) && !battle.getBattle()->armorerLastStandUsed(side)
			&& newHorizonsArmorer::canTriggerLastStand(battle.battleGetFightingHero(side), unit))
			return "Armorer Last Stand";
	}
	return {};
}

/// A random effect of a hit, in either direction, that can change the blows after it.
std::string engagementChanceEffect(const CBattleInfoCallback & battle, const Unit & attacker, const Unit & defender,
	const BattleAttackInfo & opening)
{
	const auto & rules = battle.getBattle()->getMagicRules();
	BattleAttackInfo answer(&defender, &attacker, 0, opening.shooting);
	answer.retaliation = true;
	for(const auto & [unit, hit] : {std::pair{&attacker, &opening}, std::pair{&defender, static_cast<const BattleAttackInfo *>(&answer)}})
	{
		if(unit->hasBonusOfType(BonusType::SPELL_AFTER_ATTACK)
			|| !newHorizonsSpecialtyProcs::additionalAttackSpells(battle, *unit, hit->shooting).empty())
			return "spell after attack";
		if(newHorizonsFrozen::isFreezingTouchAttacker(*unit, rules))
			return "Freezing Touch";
		if(newHorizonsSpecialtyProcs::stunChance(battle, *hit) > 0)
			return "stun";
	}
	return {};
}
}

std::string sharedUnsupported(const CBattleInfoCallback & battle, const Unit & attacker, const Unit & defender,
	const BattleAttackInfo & opening)
{
	using newHorizonsArmorer::DefiantDenialCause;
	if(!newHorizonsCombatSkills::isOrdinaryCreatureAttacker(&attacker))
		return "not an ordinary creature attacker";
	if(attacker.hasBonusOfType(BonusType::SPELL_BEFORE_ATTACK))
		return "spell before attack";
	if(battle.battleGetRelentlessAssaultDamagePercent(&attacker, &defender) > 0)
		return "Relentless Assault";
	// A defending stack's Bulwark sends part of a hit back at its striker.
	if(defender.defended() && newHorizonsCombatSkills::isOrdinaryCreatureAttacker(&defender))
	{
		const auto * hero = battle.battleGetOwnerHero(&defender);
		if(newHorizonsBulwark::reflectionBasisPoints(newHorizonsBulwark::rank(hero), opening.shooting,
			newHorizonsBulwark::hasThickHide(hero), newHorizonsBulwark::hasVengefulMire(hero)) > 0)
			return "Bulwark reflection";
	}
	// Retaliation that a consuming or random call may still deny.
	if(battle.battleCanUseDefiant(opening, DefiantDenialCause::INNATE_BLOCK)
		|| battle.battleCanUseDefiant(opening, DefiantDenialCause::EXPERT_SHROUD))
		return "Defiant";
	if(newHorizonsParalyzingGaze::canConsume(defender))
		return "Paralyzing Gaze";
	if(auto consumed = engagementConsumedState(battle, attacker, defender); !consumed.empty())
		return consumed;
	return engagementChanceEffect(battle, attacker, defender, opening);
}

bool strikesFirst(const Unit & defender, bool ranged, bool feathered)
{
	static const auto melee = Selector::typeSubtype(BonusType::FIRST_STRIKE, BonusCustomSubtype::damageTypeAll)
		.Or(Selector::typeSubtype(BonusType::FIRST_STRIKE, BonusCustomSubtype::damageTypeMelee));
	static const auto shot = Selector::typeSubtype(BonusType::FIRST_STRIKE, BonusCustomSubtype::damageTypeAll)
		.Or(Selector::typeSubtype(BonusType::FIRST_STRIKE, BonusCustomSubtype::damageTypeRanged));
	return defender.hasBonus(ranged ? shot : melee) && !defender.hasBonusOfType(BonusType::NOT_ACTIVE) && !feathered;
}
}
}

VCMI_LIB_NAMESPACE_END
