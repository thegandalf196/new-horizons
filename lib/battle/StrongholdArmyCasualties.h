/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "BattleSide.h"
#include <cstdint>
#include <span>
#include <vector>
class BattleInfo;
struct BattleStackAttacked;
namespace newHorizonsStrongholdCombat
{
struct ArmyCasualtyReceipt
{
	BattleSide sourceSide = BattleSide::NONE;
	BattleSide targetSide = BattleSide::NONE;
	uint32_t sourceUnit = 0;
	uint32_t targetUnit = 0;
	int32_t killedAmount = 0;
	bool destroyed = false;
	bool originalTarget = false;
};
DLL_LINKAGE std::vector<ArmyCasualtyReceipt> prepareArmyCasualties(BattleInfo & battle,
	std::span<const BattleStackAttacked> hits);
DLL_LINKAGE void recordSpoilsOfRage(BattleInfo & battle, std::span<const ArmyCasualtyReceipt> casualties);
DLL_LINKAGE int spoilsOfRageDestroyedStacks(const BattleInfo & battle, BattleSide side);
}
