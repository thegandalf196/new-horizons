/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

class CGameHandler;
class CGHeroInstance;
class CGTownInstance;

namespace newHorizonsTowns
{
void applyCoachingInnVisit(CGameHandler & handler, const CGTownInstance & town, const CGHeroInstance & hero);
void applyVeteransHallArrival(CGameHandler & handler, const CGTownInstance & town, const CGHeroInstance & hero);
}
