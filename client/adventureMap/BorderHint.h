/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "../../lib/int3.h"

class CGHeroInstance;
class CSpell;

/// Says in the status bar why a hero cannot get past the protected border of the map.
namespace borderHint
{
/// While the player chooses where Dimension Door leads. False when the border is not the reason, or another spell is cast.
bool writeForSpell(const CGHeroInstance * hero, const CSpell & spell, const int3 & target);

/// While a flying hero is selected and the player points at land that no flight reaches.
bool writeForFlight(const CGHeroInstance * hero, const int3 & target);
}
