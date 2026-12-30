/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "EnchantedAttack.h"

#include "BattleAction.h"
#include "CBattleInfoCallback.h"
#include "Unit.h"
#include "../mapObjects/CGHeroInstance.h"

VCMI_LIB_NAMESPACE_BEGIN

int enchantedAttack::manaCost(const battle::Unit & attacker)
{
	return std::clamp((attacker.creatureLevel() + 1) / 2, 1, 4);
}

const CGHeroInstance * enchantedAttack::payingHero(const CBattleInfoCallback & battle, const battle::Unit * attacker)
{
	if(!attacker || !attacker->alive() || attacker->isTurret() || attacker->hasBonusOfType(BonusType::SIEGE_WEAPON))
		return nullptr;
	const auto side = attacker->unitSide();
	if((side != BattleSide::ATTACKER && side != BattleSide::DEFENDER)
		|| battle.battleGetActionController(attacker) != battle.sideToPlayer(side))
		return nullptr;
	const auto * hero = battle.battleGetFightingHero(side);
	return hero && hero->hasBonusOfType(BonusType::ENCHANTED_ATTACK) ? hero : nullptr;
}

int enchantedAttack::damagePercent(const CBattleInfoCallback & battle, const battle::Unit * attacker)
{
	const auto * hero = payingHero(battle, attacker);
	return hero && hero->getManaAvailable() >= manaCost(*attacker) ? hero->valOfBonuses(BonusType::ENCHANTED_ATTACK) : 0;
}

bool enchantedAttack::permits(const CBattleInfoCallback & battle, const BattleAction & action)
{
	if(!action.enchantedAttack)
		return true;
	return (action.actionType == EActionType::WALK_AND_ATTACK || action.actionType == EActionType::SHOOT)
		&& damagePercent(battle, battle.battleGetUnitByID(action.stackNumber)) > 0;
}

VCMI_LIB_NAMESPACE_END
