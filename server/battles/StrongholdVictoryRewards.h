/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
class CGameHandler;
class CGHeroInstance;
namespace newHorizonsStrongholdCombat
{
void grantVictoryRewards(CGameHandler & handler, const CGHeroInstance * winner, int destroyedEnemyStacks);
}
