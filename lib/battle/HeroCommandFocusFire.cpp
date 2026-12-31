/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "CBattleInfoCallback.h"
#include "IBattleState.h"
#include "Unit.h"
#include "../mapObjects/CGHeroInstance.h"

std::optional<FocusFireState> CBattleInfoCallback::battlePrepareFocusFireState(BattleSide side,
	uint32_t targetUnitId) const
{
	if(!battleCanConfirmHeroCommand(side, HeroCommand::FOCUS_FIRE, targetUnitId)) return {};
	const auto * hero = battleGetFightingHero(side);
	const auto order = battlePrepareHeroOrderState(side, HeroCommand::FOCUS_FIRE, {targetUnitId});
	if(!order) return {};
	FocusFireState result;
	result.targetUnitId = targetUnitId;
	result.issuedRound = battleGetRound();
	result.rangedDamagePercent = heroCommandCoefficient(
		heroCommands::percentFormula(getBattle()->getHeroCommandRules(), HeroCommand::FOCUS_FIRE), *hero,
		order->divineMandateEfficiencyBonusPercent());
	for(const auto * unit : battleAliveUnits())
		if(battleIsFocusFireRecipient(unit, side))
			result.recipientUnitIds.push_back(unit->unitId());
	std::sort(result.recipientUnitIds.begin(), result.recipientUnitIds.end());
	result.validateShape();
	return result;
}
