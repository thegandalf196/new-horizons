/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "../../lib/battle/BattleSide.h"
#include "../../lib/constants/EntityIdentifiers.h"

class CBattleInfoCallback;
class CGameHandler;
class CGHeroInstance;

/// What the items of a hero do before the first round.
namespace itemOpenings
{
/// One spell of the enemy hero that this hero lacks, for this battle.
void borrowEnemySpell(CGameHandler & handler, const CBattleInfoCallback & battle, BattleSide side, const CGHeroInstance & hero);
/// The weekly spell of an item and the spell kept from the last victory.
void castWaitingSpells(CGameHandler & handler, const CBattleInfoCallback & battle, const CGHeroInstance & hero);
/// One shot of the Catapult of a hero who attacks a town with walls.
void fireCatapult(CGameHandler & handler, const CBattleInfoCallback & battle, BattleSide side, const CGHeroInstance & hero);
/// After a victory: keeps the last helpful spell that the hero has cast.
void keepLastSpell(CGameHandler & handler, const CGHeroInstance & winner, const std::vector<SpellID> & cast);
}
