/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
class CGameHandler;
class CGHeroInstance;
class CGObjectInstance;
class CGTownInstance;

/// What the items of a hero give when the hero arrives somewhere on the map.
namespace itemVisits
{
void townPays(CGameHandler & handler, const CGTownInstance & town, const CGHeroInstance & hero);
void refreshOnTheRoad(CGameHandler & handler, const CGObjectInstance & place, const CGHeroInstance & hero);
}
