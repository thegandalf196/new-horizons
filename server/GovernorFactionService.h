/* Part of New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

class CGameHandler;
class CGHeroInstance;
class CGTownInstance;

/// Authoritative services of the Governor faction programs that act on heroes rather than on a building's reward.
namespace newHorizonsGovernors
{
/// War Seminars: this week's seminar for one friendly hero who arrives at, or stands in, the town at dawn.
/// A dawn seminar defers any level-up, as governor service Experience does.
void holdWarSeminar(CGameHandler & handler, const CGTownInstance & town, const CGHeroInstance & hero, bool atDawn);
/// Post Horses: a one-day land Movement bonus for the owner's heroes on this town's claimed land outside the town.
/// It shares the Stables' stacking key, so a hero keeps only the larger of the two.
void grantPostHorsesAtDawn(CGameHandler & handler, const CGTownInstance & town);
}
