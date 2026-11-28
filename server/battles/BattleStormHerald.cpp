/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "BattleActionProcessor.h"
#include "BattleCreatureKillRewards.h"
#include "../../lib/networkPacks/PacksForClientBattle.h"
#include "../CGameHandler.h"
#include "../../lib/CStack.h"
#include "../../lib/battle/BattleInfo.h"
#include "../../lib/battle/AttackBaseDamageRoll.h"
#include "../../lib/battle/NewHorizonsConfluxCombatSpecialties.h"
std::vector<BattleActionProcessor::StormHeraldJump> BattleActionProcessor::prepareStormHeraldHits(
	const CBattleInfoCallback & battle, BattleAttack & packet, std::shared_ptr<battle::CUnitState> source,
	CombatEventPayload & payload, const CStack & primary, int jumps, const AttackDescriptor & original,
	std::array<bool, 2> & lastStandUsed, battleConsecratedArms::AttackContext & consecrated) const
{
	std::vector<StormHeraldJump> result;
	if(!original.sharedBaseRoll || !original.sharedBaseRoll->has_value() || jumps <= 0) return result;
	auto impact = primary.getPosition();
	const auto * liveSource = battle.battleGetStackByID(source->unitId(), false);
	if(!liveSource) return result;
	const auto targets = newHorizonsConfluxCombat::stormHeraldTargets(battle, *liveSource, primary, jumps);
	for(const auto * unit : targets)
	{
		const auto * target = dynamic_cast<const CStack *>(unit);
		if(!target) continue; // Authority admits native stack targets only.
		AttackDescriptor child = original;
		child.rangedChainOrigin = impact;
		child.targetHex = target->getPosition();
		const auto before = packet.bsa.size();
		applyBattleEffects(battle, packet, source, payload, target, child, false, false,
			0, 0, false, 0, original.archeryRangedDamageMultiplierPercent, false, lastStandUsed, 100, consecrated);
		if(packet.bsa.size() != before + 1) throw std::logic_error("Storm Herald must produce one native hit per jump");
		result.push_back({target->unitId(), impact, target->getPosition()});
		impact = target->getPosition();
	}
	return result;
}
void BattleActionProcessor::publishStormHeraldStrike(const CBattleInfoCallback & battle, BattleAttack & packet,
	const std::vector<StormHeraldJump> & jumps, bool harvested)
{
	BattleAttack primary = packet;
	std::erase_if(primary.bsa, [&](const auto & hit)
		{ return std::ranges::any_of(jumps, [&](const auto & jump) { return jump.target == hit.stackAttacked; }); });
	primary.chainGateTriggered = battleCreatureKillRewards::chainGateKillQualifies(battle,
		battle.battleGetStackByID(packet.stackAttacking, false), primary.bsa);
	if(!std::ranges::any_of(primary.bsa, &BattleStackAttacked::armorerLastStandEndsActivation))
		primary.flags &= ~BattleAttack::LAST_STAND_RETALIATION;
	gameHandler->sendAndApply(primary);
	for(const auto & jump : jumps)
	{
		const auto found = std::ranges::find(packet.bsa, jump.target, &BattleStackAttacked::stackAttacked);
		if(found == packet.bsa.end()) throw std::logic_error("Storm Herald lost a prepared hit");
		BattleAttack child;
		child.battleID = packet.battleID;
		child.attackerChanges.battleID = packet.battleID;
		child.stackAttacking = packet.stackAttacking;
		child.flags = packet.flags & ~(BattleAttack::COUNTER | BattleAttack::LAST_STAND_RETALIATION);
		child.focusMagicRanged = packet.focusMagicRanged;
		child.focusMagicConverted = packet.focusMagicConverted;
		child.tile = jump.impact;
		child.rangedChainOrigin = jump.origin;
		child.bsa = {*found};
		child.chainGateTriggered = battleCreatureKillRewards::chainGateKillQualifies(battle,
			battle.battleGetStackByID(packet.stackAttacking, false), child.bsa);
		gameHandler->sendAndApply(child);
	}
	if(harvested) battleCreatureKillRewards::publishHarvest(*gameHandler, battle, packet);
}
