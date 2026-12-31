/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "BattleCartIgnition.h"
#include "BattleProcessor.h"
#include "../CGameHandler.h"
#include "../../lib/CStack.h"
#include "../../lib/battle/BattleDisplacementCause.h"
#include "../../lib/battle/CBattleInfoCallback.h"
#include "../../lib/battle/CUnitState.h"
#include "../../lib/battle/ForceArrowPush.h"
#include "../../lib/battle/IBattleState.h"
#include "../../lib/battle/NewHorizonsCartEffects.h"
#include "../../lib/battle/NewHorizonsCombatSkills.h"
#include "../../lib/battle/NewHorizonsStun.h"
#include "../../lib/callback/GameRandomizer.h"
#include "../../lib/mapObjects/army/CArmedInstance.h"
#include "../../lib/networkPacks/PacksForClientBattle.h"
#include "../../lib/networkPacks/SetStackEffect.h"
#include "../../lib/battle/resistance/DamageClassification.h"

namespace newHorizonsCartEffects
{
namespace
{
void publishUnitState(CGameHandler & handler, const CBattleInfoCallback & battle, battle::CUnitState & state)
{
	BattleUnitsChanged change;
	change.battleID = battle.getBattle()->getBattleID();
	UnitChanges update(state.unitId(), UnitChanges::EOperation::UPDATE);
	update.data = state.save();
	change.changedStacks.push_back(std::move(update));
	handler.sendAndApply(change);
}

bool rollBasisPoints(CGameHandler & handler, BattleProcessor & processor, const CBattleInfoCallback & battle,
	const battle::Unit & attacker, const battle::Unit & defender, int basisPoints)
{
	if(basisPoints <= 0)
		return false;
	const auto defenderSide = battle.playerToSide(battle.battleGetOwner(&defender));
	const bool hostile = defenderSide == BattleSide::ATTACKER || defenderSide == BattleSide::DEFENDER;
	const auto * army = battle.getBattle()->getSideArmy(attacker.unitSide());
	const ObjectInstanceID armyId = army ? army->id : ObjectInstanceID::NONE;
	const auto draw = [&]()
	{
		if(basisPoints >= 10000)
			return true;
		const int percent = basisPoints / 100;
		const int remainder = basisPoints % 100;
		if(remainder == 0)
			return handler.randomizer->rollCombatAbility(armyId,
				handler.randomizer->prepareFavorableCreatureAbilityChance(attacker, percent));
		return handler.getRandomGenerator().nextInt(0, 9999) < attacker.raisedAbilityChance(basisPoints);
	};
	if(hostile)
		return processor.resolveAdverseCombatRoll(battle.getBattle()->getBattleID(), defenderSide,
			basisPoints > 0 && attacker.raisedAbilityChance(basisPoints) < 10000, true, draw);
	return draw();
}
}

void beginIgnitionActivation(CGameHandler & handler, const CBattleInfoCallback & battle,
	const battle::Unit & unit, BattleUnitTurnReason)
{
	const auto * stateView = dynamic_cast<const battle::CUnitState *>(&unit);
	if(!stateView || stateView->cartIgnition.empty())
		return;
	auto changed = unit.acquireState();
	const auto before = changed->cartIgnition;
	if(!changed->alive() || changed->isGhost())
		changed->cartIgnition.clear();
	else
		changed->cartIgnition.beginActivation(changed->waiting);
	if(changed->cartIgnition != before)
		publishUnitState(handler, battle, *changed);
}

void completeIgnitionActivation(CGameHandler & handler, const CBattleInfoCallback & battle,
	const battle::Unit & unit, bool waiting)
{
	if(waiting)
		return;
	const auto * stateView = dynamic_cast<const battle::CUnitState *>(&unit);
	if(!stateView || stateView->cartIgnition.empty() || !stateView->cartIgnition.armed)
		return;

	const auto ignition = stateView->cartIgnition;
	auto changed = unit.acquireState();
	changed->cartIgnition.clear();
	const bool stillOnHex = changed->alive() && !changed->isGhost() && changed->coversPos(ignition.hex);
	publishUnitState(handler, battle, *changed);
	if(!stillOnHex)
		return;

	const auto * current = battle.battleGetUnitByID(unit.unitId());
	if(!current || !current->alive() || current->isGhost())
		return;
	const int64_t fireDamage = hellforgeDamage(battle, *current, ignition.damage);
	if(fireDamage <= 0)
		return;
	auto hitState = current->acquireState();
	BattleStackAttacked hit;
	hit.attackerID = ignition.source;
	hit.stackAttacked = current->unitId();
	hit.flags = BattleStackAttacked::SPELL_EFFECT;
	hit.damageAmount = fireDamage;
	const battle::DamageContext context{battle::DamageClass::MAGICAL, battle::DamageOrigin::PERIODIC};
	CStack::prepareAttacked(hit, handler.getRandomGenerator(), hitState, battle::damageKind(context), false, false,
		battle::DamageProvenance::MAGICAL_CREATURE, nullptr, &context);
	StacksInjured injury;
	injury.battleID = battle.getBattle()->getBattleID();
	injury.stacks.push_back(std::move(hit));
	handler.sendAndApply(injury);
}

void expireIgnitionAtRoundEnd(CGameHandler & handler, const CBattleInfoCallback & battle)
{
	for(const auto * unit : battle.battleGetAllUnits(false))
	{
		const auto * stateView = dynamic_cast<const battle::CUnitState *>(unit);
		if(!stateView || !stateView->cartIgnition.armed)
			continue;
		auto changed = unit->acquireState();
		changed->cartIgnition.clear();
		publishUnitState(handler, battle, *changed);
	}
}

void resolveForceArrow(CGameHandler & handler, BattleProcessor & processor,
	const CBattleInfoCallback & battle, const CStack * shooter, const CStack * target)
{
	if(!shooter || !target || !target->alive() || target->isGhost())
		return;
	if(!quiverShooter(*shooter) || !newHorizonsCombatSkills::isOrdinaryCreatureAttacker(shooter))
		return;
	if(battle.battleGetOwner(shooter) == battle.battleGetOwner(target))
		return;
	const auto * hero = commander(battle, shooter);
	if(!equipped(battle, hero, FactionID::RAMPART))
		return;
	const int chanceBP = forceArrowChanceBasisPoints(cartScaling(hero));
	if(!rollBasisPoints(handler, processor, battle, *shooter, *target, chanceBP))
		return;

	const auto battleId = battle.getBattle()->getBattleID();
	if(const auto dest = forceArrowPushDestination(battle, *shooter, *target))
		processor.resolveForcedDisplacementSteps(battleId, target->unitId(), *dest, BattleDisplacementCause::NON_MAGICAL);

	const auto * currentTarget = battle.battleGetUnitByID(target->unitId());
	if(!currentTarget || !currentTarget->alive() || currentTarget->isGhost()
		|| !newHorizonsCombatSkills::isOrdinaryCreatureAttacker(currentTarget))
		return;
	if(newHorizonsStun::isStunned(*currentTarget))
		return;
	BattleLogMessage feedback;
	feedback.battleID = battleId;
	MetaString line;
	line.appendTextID("new-horizons.combat.forceArrow.stun");
	shooter->addNameReplacement(line, shooter->getCount());
	currentTarget->addNameReplacement(line, currentTarget->getCount());
	feedback.lines.push_back(std::move(line));
	SetStackEffect effect;
	effect.battleID = battleId;
	effect.toAdd.emplace_back(currentTarget->unitId(), std::vector<Bonus>{newHorizonsStun::marker()});
	handler.sendAndApply(effect);
	handler.sendAndApply(feedback);
}
}
