/* Part of New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "../lib/mapObjects/GovernorProjectState.h"
#include "../lib/mapObjects/SkeletonTransformer.h"

#include <cstdint>

class CArmedInstance;
class CBuilding;
class CGameHandler;
class CGHeroInstance;
class CGTownInstance;
class IMarket;

/// Authoritative uses of the expansion projects' weekly allowances. Every caller first
/// admits its action completely, so a rejected or retried action spends nothing.
namespace newHorizonsGovernors
{
void spendWeeklyAllowance(CGameHandler & handler, const CGTownInstance & town, ProjectType type, int amount);
/// Town arrival services in their fixed order: the Patroness collection, Armory Drills, then War Seminars.
void serveTownArrival(CGameHandler & handler, const CGTownInstance & town, const CGHeroInstance & hero);
/// Public Works: spends this week's extra order when an admitted ordinary build needs it.
/// Call once per admitted build, before its NewStructures pack is applied.
void spendPublicWorksOrder(CGameHandler & handler, const CGTownInstance & town, const CBuilding & building, bool force);
/// Armory Drills for one friendly hero who arrives at, or stands in, the town.
void drillHero(CGameHandler & handler, const CGTownInstance & town, const CGHeroInstance & hero);
/// Dawn services of a serving governor: drills, then a War Seminar for the residents, then Post Horses.
void serveTownAtDawn(CGameHandler & handler, const CGTownInstance & town);
/// Ossuary Rites allowance for a Transformer conversion at this market by this army's owner.
int64_t ossuaryAllowance(const CGameHandler & handler, const IMarket & market, const CArmedInstance & army);
/// The authoritative Transformer plan, including this market's Ossuary Rites allowance.
newHorizonsSkeletonTransformer::Plan transformerPlan(CGameHandler & handler, const IMarket & market,
	const CArmedInstance & army, const std::vector<SlotID> & slots);
void spendOssuaryAllowance(CGameHandler & handler, const IMarket & market, int64_t hitPoints);
}
