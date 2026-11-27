/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "../../lib/constants/EntityIdentifiers.h"
#include <utility>
#include <vector>
class BattleInfo;
class CGameHandler;
namespace battleDungeonSpecialties
{
using CrystalRewards = std::vector<std::pair<PlayerColor, int>>;
CrystalRewards captureCrystallizedMana(const BattleInfo &);
void awardCrystallizedMana(CGameHandler &, const CrystalRewards &);
}
