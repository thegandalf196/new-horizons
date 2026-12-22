/* Part of New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "../../lib/constants/EntityIdentifiers.h"
#include <map>

class CGHeroInstance;
class CGObjectInstance;
class JsonNode;

namespace horizons
{
/// Expected worth of visiting an object, read from config/ai/horizons/adventure.json.
struct RewardRow
{
	enum class Once { NEVER, HERO, PLAYER };
	double value = 0;
	Once once = Once::NEVER;
};

struct GoalSettings
{
	double horizonDays = 0;
	double townDailyGold = 0;
	double townWeeklyTroops = 0;
	double beyondShare = 0;
	double unexploredTile = 0;
	double unexploredLimit = 0;
	double powerMargin = 1;
};

struct DLL_LINKAGE AdventureSettings
{
	std::map<MapObjectID,RewardRow> rewards;
	GoalSettings goals;
	std::map<CreatureID,double> guardStrength; ///< multiple of the AI value; 1 for a creature without an entry
	double experiencePoint = 0; ///< worth of one point of experience from a beaten guard

	explicit AdventureSettings(const JsonNode & node);
	/// The row's value for a player whose heroes have not used the object up; 0 without a row.
	double rewardFor(const CGObjectInstance & object, PlayerColor player, const CGHeroInstance * hero = nullptr) const;
	double value(MapObjectID type) const;
	double strengthOf(CreatureID creature) const;
};
/// The shipped settings, validated against their schema when first used.
DLL_LINKAGE const AdventureSettings & adventureSettings();
}
