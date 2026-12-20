#pragma once
#include "../../lib/battle/BattleAction.h"

class CPlayerBattleCallback;
class CStack;
struct BattleAttackInfo;

namespace horizonsCombat
{
BattleAction tentAction(const CPlayerBattleCallback & battle, const CStack & healer);
double venomShotValue(const CPlayerBattleCallback & battle, const BattleAttackInfo & shot, int64_t expectedDamage);
}
