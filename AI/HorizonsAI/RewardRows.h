/* Part of New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "GuardStrength.h"
#include "../../lib/constants/EntityIdentifiers.h"
#include "../../lib/ResourceSet.h"
#include "../../lib/networkPacks/Component.h"
#include <algorithm>
#include <array>
#include <map>
#include <set>
#include <vector>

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
	ResourceSet price; ///< what the visit may cost; the object is passed by without it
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
	double expectedMargin = 1;
	int patienceDays = 0;       ///< days of refusal after which the expected guard alone decides
	double shortHallShare = 1;
	double hallDays = 0;
	int leadSteps = 0;
	double leadShare = 0;
};

/// How a hero weighs a fight against a guard.
struct FightSettings
{
	double acceptRatio = 0;     ///< the guard's expected strength over the hero's power, at most
	double lossExponent = 2;    ///< how the projected loss grows with the guard's share of the hero's power
	double lossShare = 1;       ///< scales the projected loss to the loss measured in headless games
	double heroFactor = 1;      ///< strength of an enemy hero's army over its troops, at level one
	double heroLevelFactor = 0; ///< more of it for each further level
	double heroFactorLimit = 1;
	std::array<double,4> walls{1, 1, 1, 1};    ///< strength of a town's defenders over their troops: no Fort, Fort, Citadel, Castle
	std::array<double,4> wallLoss{1, 1, 1, 1}; ///< and the loss of whoever storms it, over that of a fight in the open
	double experienceMargin = 1; ///< power over the guard's strength from which its experience counts
	double ruinFrom = 1;        ///< from this share of the hero's power on, a guard may destroy the whole army
	double ruinAtParity = 0;    ///< the chance of that when both are equal; it grows evenly up to there

	double ruinChance(double ratio) const { return ratio <= ruinFrom || ruinFrom >= 1 ? 0 : std::min(1.0, ruinAtParity * (ratio - ruinFrom) / (1 - ruinFrom)); }
};

struct HeroSettings
{
	std::map<int,int> targets; ///< from this day on, so many heroes for a player with one town
	int perTown = 0;           ///< and so many more for each further town
	double dayWorth = 0;       ///< of one more hero's day of walking, shared by the heroes there are
	double seatWorth = 0;      ///< of a governor for a town without one
	double commandWorth = 0;   ///< of each point of Leadership above the best hero's
	double goldWorth = 0;      ///< what a gold coin buys in the tavern's competition, the dwellings
	double escortArmy = 1;     ///< share of the strongest army another hero may carry about
	double escortTroops = 0;   ///< it may always carry this much
	double secondArmy = 1;     ///< of the strongest army, in the towns, for another hero to lead an army too
	double stationShare = 0;   ///< worth of leaving troops above that in a town, as a share of their strength
	double artifactShare = 0;  ///< of its price, for an artifact handed to the hero it helps more
	int target(int day, int towns) const;
};

/// Goals out of sight that a hero looks at again before it goes in.
enum class SecondLook
{
	NONE,
	HOLDS, ///< places of others an army may stand in: their towns and garrisons
	ALL
};

struct SafetySettings
{
	double reachMargin = 1;      ///< an enemy is taken to reach so many times the way its assumed movement covers
	double escortReach = 1;      ///< the same for heroes other than the leading and the strongest one
	double townReach = 0;        ///< the strongest army of an enemy may come out of its towns and get so many days far
	double boldScore = 0;        ///< an errand that ends two days from an enemy must be worth so much a day
	int memoryDays = 0;          ///< an enemy that went out of sight counts for so many days, further away each day
	double fleeRatio = 0;        ///< a hero flees once its side has less than this share of the enemy's strength
	int fleeLevel = 0;           ///< from this level on; a new hero costs as much as one hired again
	double unseenShare = 0;      ///< of our strongest army, for a rival none of whose armies was seen yet
	double homeDays = 0;         ///< a hero with nothing to do goes home when an own town is so near
	SecondLook secondLook = SecondLook::NONE; ///< what may have changed since it was seen
	double hireDays = 0;         ///< no hire while an enemy the town cannot stop is so many days away, except in the last town
};

struct AttackSettings
{
	double reachDays = 0;      ///< an enemy town or hero further away is left alone
	double weakOwnerBonus = 0; ///< added to a town's worth, as a share of it, when its owner has no army to speak of
	double threatShare = 0;    ///< of a town's worth for beating a hero that could take it
};

struct BoatSettings
{
	int fleet = 0;          ///< heroes at sea at the same time on one water
	int nearby = 0;         ///< a boat within so many tiles of the yard serves instead of a new one
	int reserved = 0;       ///< within so many tiles of the yard the strongest army takes the boat itself
	double escortShare = 0; ///< of the voyage's worth for a hero other than the leading and the strongest one
};

struct CaravanSettings
{
	double minimumStrength = 0; ///< a caravan with less is not worth sending
	int maximumDays = 0;        ///< on the road; 0 sends none
	double detour = 0;          ///< days the leading hero needs more to the origin than to the destination, at least
};

/// Worth of what an own town's buildings give a hero that enters it.
struct VisitSettings
{
	double primaryPoint = 0;
	double training = 0;   ///< another bonus that lasts
	double blessing = 0;   ///< one that ends
	double spellPoint = 0; ///< a missing one restored, or one beyond the limit
	double spellLevel = 0; ///< a new spell, for each level of it
};

struct ExplorationSettings
{
	double sample = 0;       ///< worth of one hidden point on the circle a hero would see
	double townlessFactor = 1; ///< for a player who knows no town to take
	double tile = 0;         ///< worth of a hidden tile an observatory shows
	double armyRisk = 0;     ///< share of an escort's army that a look into the fog must be worth
};

/// Tournament mode, see MatchPlan.
struct TournamentSettings
{
	struct Limits
	{
		double guardRatio = 1;  ///< a guard may have this share of the hero's power at most
		double rivalRatio = 1;  ///< and the rival's hero this one
		double reachMargin = 1; ///< takes the place of the safety setting of that name
	};
	Limits even, ahead;        ///< `ahead` while this side has won more fights
	double returnRatio = 1;    ///< limits a guard where a beaten hero returns without its army
	double returnRatioBeforeFight = 1;
	int returnDays = 0;        ///< before a fight the second one counts
	double smallArmy = 0;      ///< where the hero is lost, an army below this
	double smallArmyRatio = 1; ///< takes on a guard of this share of its power at most
	double rivalStrength = 1;  ///< an enemy army counts for so many times its estimate when the hero keeps out of its way
	double rivalHero = 0;      ///< worth of beating the rival's hero outside a scheduled fight
	double huntDays = 0;       ///< when it is no further away than this
	double rivalTown = 0;      ///< added to the worth of a town of the rival
	double lastTown = 0;       ///< added to the urgency of holding the last own town
	double growthWeight = 1;   ///< for what makes the hero or its army stronger
	std::set<MapObjectID> growth, income; ///< object types that do so, and those that pay over the usual horizon
	double troopLimit = 0;     ///< troops waiting for the hero are worth so much at most
	double troopShare = 0;     ///< of the hero's army, for which it goes to a town before a fight
	double spellPointShare = 0; ///< of the limit, missing on the fight's morning, for which it spends the night at a Mage Guild
	double spareDays = 0;      ///< left over when it sets out to gather the troops
	int troopDays = 0;         ///< before a fight the towns spend on troops first
	int hallDays = 0;          ///< before the last fight no hall is built any more
	double urgentShare = 0;    ///< troops worth this share of the hero's army are fetched at once
	double authorityWorth = 0; ///< added to a rank of Authority at a level-up under Hard Leadership
};

struct DLL_LINKAGE AdventureSettings
{
	std::map<MapObjectID,RewardRow> rewards;
	GoalSettings goals;
	FightSettings fights;
	HeroSettings heroes;
	ExplorationSettings exploration;
	SafetySettings safety;
	BoatSettings boats;
	AttackSettings attacks;
	CaravanSettings caravans;
	VisitSettings visits;
	TournamentSettings tournament;
	std::map<std::string, double> projects; ///< weekly worth of a governor project's effect that its quote does not price
	GuardStrength guardStrength;
	double experiencePoint = 0; ///< worth of one point of experience from a beaten guard
	double escortExperience = 1; ///< share of it for a hero other than the strongest, when a reward offers a choice

	explicit AdventureSettings(const JsonNode & node);
	/// The row's value for a player whose heroes have not used the object up; 0 without a row.
	double rewardFor(const CGObjectInstance & object, PlayerColor player, const CGHeroInstance * hero = nullptr) const;
	/// The row's price, or nullptr when a visit is free.
	const ResourceSet * priceOf(MapObjectID type) const;
	double value(MapObjectID type) const;
	double strengthOf(CreatureID creature) const;
};
/// The most valuable of the rewards a dialog offers, counted from one as the answer expects.
DLL_LINKAGE int chooseReward(const std::vector<Component> & offered, double experiencePoint, double goldWorth);
/// The shipped settings, validated against their schema when first used.
DLL_LINKAGE const AdventureSettings & adventureSettings();
}
