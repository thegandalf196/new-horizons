/* Part of New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "../../lib/constants/EntityIdentifiers.h"
#include <set>

class CCallback;
class CGHeroInstance;
class CGTownInstance;

namespace horizons
{
class Strategy;

/// What entering this own town gives the hero itself: the lasting training and the weekly blessings of its
/// buildings it has not had, and the spells of its guild it can learn. Nothing for the troops.
DLL_LINKAGE double visitWorth(const CGTownInstance & town, const CGHeroInstance & hero, const Strategy & strategy);
/// Most buildings serve whoever enters the town. Sends the visiting hero into one that waits to be asked.
bool useBuilding(CCallback & cb, const CGTownInstance & town, std::set<std::pair<ObjectInstanceID,int>> & attempts);
}
