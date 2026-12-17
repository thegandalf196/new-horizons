/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "EngagementChecks.h"
#include "EngagementAfterHit.h"

#include "../CBattleInfoCallback.h"
#include "../CUnitState.h"
#include "../NewHorizonsCombatSkills.h"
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
/// The causes a hex cannot change.
std::string pairUnsupported(const Unit & attacker)
{
	if(!newHorizonsCombatSkills::isOrdinaryCreatureAttacker(&attacker))
		return "not an ordinary creature attacker";
	if(attacker.hasBonusOfType(BonusType::SPELL_BEFORE_ATTACK))
		return "spell before attack";
	return {};
}
}

cache::PairFacts pairFacts(const CBattleInfoCallback & battle, const Unit & attacker, const Unit & defender, bool ranged)
{
	return cache::pair(battle, attacker, defender, ranged, [&]
	{
		cache::PairFacts result;
		result.unsupported = pairUnsupported(attacker);
		if(result.unsupported.empty())
		{
			result.afterHit = afterHit::spells(battle, attacker, defender, ranged);
			result.unsupported = afterHit::unsupported(battle, result.afterHit, attacker, defender);
		}
		return result;
	});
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
