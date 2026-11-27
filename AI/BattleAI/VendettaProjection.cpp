/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "VendettaProjection.h"
#include "HypotheticBattle.h"
#include "../../lib/battle/NewHorizonsStrongholdCombatSpecialties.h"
#include "../../lib/entities/hero/NewHorizonsStrongholdSpecialties.h"
#include "../../lib/networkPacks/PacksForClientBattle.h"
#include "../../lib/CCreatureHandler.h"
#include "../../lib/bonuses/BonusList.h"
namespace vendettaAI
{
bool configured(const CBattleInfoCallback & battle)
{
	for(const auto side : {BattleSide::ATTACKER, BattleSide::DEFENDER})
		if(const auto * rule = newHorizonsHeroes::strongholdRules(battle.battleGetFightingHero(side), "core:dessa"); rule && rule->vendetta)
			return true;
	return false;
}
std::optional<newHorizonsStrongholdCombat::ArmyCasualtyReceipt> capture(const CBattleInfoCallback & battle,
	const battle::Unit * source, const battle::Unit & target)
{
	if(!source || !target.unitType() || target.unitType()->warMachine != ArtifactID::NONE) return {};
	const auto sourceSide = battle.playerToSide(battle.battleGetActionController(source));
	const auto targetSide = battle.playerToSide(battle.battleGetActionController(&target));
	if((sourceSide != BattleSide::ATTACKER && sourceSide != BattleSide::DEFENDER)
		|| (targetSide != BattleSide::ATTACKER && targetSide != BattleSide::DEFENDER) || sourceSide == targetSide) return {};
	const auto * rules = newHorizonsHeroes::strongholdRules(battle.battleGetFightingHero(targetSide), "core:dessa");
	if(!rules || !rules->vendetta) return {};
	return newHorizonsStrongholdCombat::ArmyCasualtyReceipt{sourceSide, targetSide, source->unitId(), target.unitId()};
}
std::vector<newHorizonsStrongholdCombat::ArmyCasualtyReceipt> capture(const CBattleInfoCallback & battle,
	std::span<const BattleStackAttacked> hits)
{
	std::vector<newHorizonsStrongholdCombat::ArmyCasualtyReceipt> result;
	for(const auto & hit : hits)
	{
		const auto * target = battle.battleGetUnitByID(hit.stackAttacked);
		if(!target || hit.damageAmount <= 0 || hit.killedAmount == 0) continue;
		if(auto receipt = capture(battle, battle.battleGetUnitByID(hit.attackerID), *target))
		{
			receipt->killedAmount = std::min<uint32_t>(hit.killedAmount, std::numeric_limits<int32_t>::max());
			result.push_back(*receipt);
		}
	}
	return result;
}
void apply(HypotheticBattle & battle, std::span<const newHorizonsStrongholdCombat::ArmyCasualtyReceipt> receipts)
{
	for(const auto & [id, bonus] : newHorizonsStrongholdCombat::vendettaMarks(battle, receipts))
	{
		auto killer = battle.getForUpdate(id);
		killer->removeUnitBonus(CSelector([&](const Bonus * previous) { return previous->stacking == bonus.stacking; }));
		killer->addUnitBonus({bonus});
	}
}
}
