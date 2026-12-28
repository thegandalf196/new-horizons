/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "../../lib/constants/EntityIdentifiers.h"

class CGameHandler;
class CGHeroInstance;

/// The Tournament option that a hero beaten by neutral troops is not lost.
namespace tournamentReturn
{
/// To be called for each hero once all consequences of an ordinary battle are applied, before the victory check.
/// Does nothing unless the option is on, the enemy was neutral and the battle took the hero from the map. The hero then
/// reappears in the nearest free town of its side with everything but its army and today's Movement.
void bringHome(CGameHandler & gameHandler, const CGHeroInstance * hero, PlayerColor side, PlayerColor enemy);
}
