/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "CBattleInfoCallback.h"
#include "IBattleState.h"
#include "NewHorizonsCommandResources.h"
#include "NewHorizonsWarfare.h"
#include "Unit.h"
#include "../mapObjects/CGHeroInstance.h"

bool CBattleInfoCallback::battleOrderBenefitAppliesTo(const HeroOrderState & state, BattleSide side,
	const battle::Unit * unit) const
{
	if(!getBattle() || !unit || !unit->alive() || unit->isGhost()
		|| (side != BattleSide::ATTACKER && side != BattleSide::DEFENDER)
		|| !heroCommands::isCanonicalRules(getBattle()->getHeroCommandRules())
		|| !heroCommands::supportedByRules(getBattle()->getHeroCommandRules(), state.command)
		|| !state.scheduledFor(unit->unitId(), battleGetRound())
		|| battleGetOwner(unit) != sideToPlayer(side)
		|| unit->isTurret() || unit->hasBonusOfType(BonusType::SIEGE_WEAPON)
		|| unit->unitSlot() == SlotID::COMMANDER_SLOT_PLACEHOLDER)
		return false;

	switch(state.command)
	{
	case HeroCommand::FOCUS_FIRE:
	{
		const auto mark = battleGetFocusFireState(side);
		return battleIsFocusFireRecipient(unit, side) && battleIsFocusFireTargetActive(side) && mark
			&& mark->issuedRound == state.issuedRound
			&& mark->targetUnitId == state.primaryTargetUnitId
			&& std::binary_search(mark->recipientUnitIds.begin(), mark->recipientUnitIds.end(), unit->unitId());
	}
	case HeroCommand::HOLD_THE_LINE:
		return battleIsHoldTheLineRecipient(state, unit);
	case HeroCommand::VOLLEY:
		return unit->isShooter() && battleIsHoldTheLineRecipient(state, unit);
	case HeroCommand::SPREAD_OUT:
	case HeroCommand::PRESS_THE_ATTACK:
	case HeroCommand::FEINT:
	case HeroCommand::STAND_READY:
		return true;
	case HeroCommand::SECOND_WIND:
		return state.secondWindActive;
	default:
		return false;
	}
}

bool CBattleInfoCallback::battleHasCommandingPresence(const battle::Unit * unit) const
{
	if(!getBattle() || !unit || !unit->alive() || unit->isGhost()
		|| !heroCommands::isCanonicalRules(getBattle()->getHeroCommandRules()))
		return false;
	const auto side = playerToSide(battleGetOwner(unit));
	if(side != BattleSide::ATTACKER && side != BattleSide::DEFENDER)
		return false;
	const auto * controllerHero = battleGetOwnerHero(unit);
	if(!controllerHero || !controllerHero->hasActivePerk(
		"new-horizons:command", "new-horizons:command.commandingPresence"))
		return false;
	return newHorizonsCommand::beneficiary(*this, unit);
}

namespace newHorizonsCommand
{
bool beneficiary(const CBattleInfoCallback & battle, const battle::Unit * unit)
{
	if(!battle.getBattle() || !unit || !unit->alive() || unit->isGhost()
		|| !heroCommands::isCanonicalRules(battle.getBattle()->getHeroCommandRules())
		|| unit->isTurret() || unit->hasBonusOfType(BonusType::SIEGE_WEAPON)
		|| unit->unitSlot() == SlotID::COMMANDER_SLOT_PLACEHOLDER) return false;
	const auto side = battle.playerToSide(battle.battleGetOwner(unit));
	if(side != BattleSide::ATTACKER && side != BattleSide::DEFENDER) return false;
	const auto lease = battle.preparedHeroOrderStates(side);
	std::vector<HeroOrderState> fallback;
	if(!lease) fallback = battle.battleGetHeroOrderStates(side);
	const auto & orders = lease ? *lease : fallback;
	return std::ranges::any_of(orders, [&battle, side, unit](const HeroOrderState & order)
		{ return !heroCommands::isStance(order.command) && battle.battleOrderBenefitAppliesTo(order, side, unit); });
}
int64_t mitigateIncomingDamage(const CBattleInfoCallback & battle, const battle::Unit * unit, int64_t ordinary)
{
	if(newHorizonsWarfare::enabled(unit ? battle.battleGetOwnerHero(unit) : nullptr))
		return newHorizonsWarfare::reduceDamage(ordinary, newHorizonsWarfare::incomingReduction(battle, unit));
	if(ordinary <= 0 || !unbrokenRanks(battle, unit)) return ordinary;
	return ordinary / 5 * 4 + ordinary % 5 * 4 / 5;
}
bool unbrokenRanks(const CBattleInfoCallback & battle, const battle::Unit * unit)
{
	const auto * hero = unit ? battle.battleGetOwnerHero(unit) : nullptr;
	if(newHorizonsWarfare::enabled(hero)) return newHorizonsWarfare::incomingReduction(battle, unit) > 0;
	return usesPerkRules(hero) && hero->hasActivePerk("new-horizons:command", "new-horizons:command.crisisCommand") && beneficiary(battle, unit);
}
}
