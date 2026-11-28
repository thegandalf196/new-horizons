/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "StrongholdArmyCasualties.h"
#include "BattleInfo.h"
#include "../CStack.h"
#include "../CCreatureHandler.h"
#include "../entities/hero/NewHorizonsStrongholdSpecialties.h"
#include "../networkPacks/PacksForClientBattle.h"
namespace newHorizonsStrongholdCombat
{
std::vector<ArmyCasualtyReceipt> prepareArmyCasualties(BattleInfo & battle,
	std::span<const BattleStackAttacked> hits)
{
	bool active = false;
	for(const auto side : {BattleSide::ATTACKER, BattleSide::DEFENDER})
	{
		const auto * hero = battle.getSideHero(side);
		const auto * saurug = newHorizonsHeroes::strongholdRules(hero, "core:saurug");
		const auto * dessa = newHorizonsHeroes::strongholdRules(hero, "core:dessa");
		active |= (saurug && saurug->spoilsOfRage) || (dessa && dessa->vendetta);
	}
	std::vector<ArmyCasualtyReceipt> result;
	if(!active)
		return result;
	for(const auto & hit : hits)
	{
		const auto * source = battle.getStack(hit.attackerID, false);
		const auto * target = battle.getStack(hit.stackAttacked, false);
		if(!source || !target || hit.killedAmount == 0 || hit.damageAmount <= 0 || !target->unitType()
			|| target->unitType()->warMachine != ArtifactID::NONE)
			continue;
		const auto sourceSide = battle.playerToSide(battle.battleGetActionController(source));
		const auto targetSide = battle.playerToSide(battle.battleGetActionController(target));
		if((sourceSide != BattleSide::ATTACKER && sourceSide != BattleSide::DEFENDER)
			|| (targetSide != BattleSide::ATTACKER && targetSide != BattleSide::DEFENDER) || sourceSide == targetSide)
			continue;
		result.push_back({sourceSide, targetSide, source->unitId(), target->unitId(),
			static_cast<int32_t>(std::min<uint32_t>(hit.killedAmount, std::numeric_limits<int32_t>::max())),
			hit.killed() && !hit.willRebirth(), target->base && !target->acquireState()->summoned && !target->isClone()});
	}
	return result;
}

void recordSpoilsOfRage(BattleInfo & battle, std::span<const ArmyCasualtyReceipt> casualties)
{
	for(const auto & casualty : casualties)
	{
		if(!casualty.destroyed || !casualty.originalTarget)
			continue;
		const auto * rules = newHorizonsHeroes::strongholdRules(battle.getSideHero(casualty.sourceSide), "core:saurug");
		const auto * target = battle.getStack(casualty.targetUnit, false);
		if(rules && rules->spoilsOfRage && target && !target->alive())
			battle.getSide(casualty.sourceSide).spoilsOfRageDestroyedUnits.insert(casualty.targetUnit);
	}
}

int spoilsOfRageDestroyedStacks(const BattleInfo & battle, BattleSide side)
{
	int result = 0;
	for(const auto id : battle.getSide(side).spoilsOfRageDestroyedUnits)
		if(const auto * target = battle.battleGetStackByID(id, false); target && !target->alive())
			++result;
	return result;
}
}
