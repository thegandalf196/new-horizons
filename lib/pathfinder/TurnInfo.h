/*
 * TurnInfo.h, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#pragma once

#include "../bonuses/Bonus.h"
#include "../bonuses/BonusSelector.h"
#include "../bonuses/BonusCache.h"

class CGHeroInstance;
class CCreatureSet;

class TurnInfoBonusList
{
	TConstBonusListPtr bonusList;
	std::mutex bonusListMutex;
	std::atomic<int64_t> bonusListVersion = 0;
public:
	TConstBonusListPtr getBonusList(const CGHeroInstance * target, const CSelector & bonusSelector);
};

struct TurnInfoCache
{
	TurnInfoBonusList waterWalking;
	TurnInfoBonusList flyingMovement;
	TurnInfoBonusList noTerrainPenalty;
	TurnInfoBonusList freeShipBoarding;
	TurnInfoBonusList roughTerrainDiscount;
	TurnInfoBonusList baseTileMovementCost;
	TurnInfoBonusList movementPointsLimitLand;
	TurnInfoBonusList movementPointsLimitWater;

	const CGHeroInstance * target;

	mutable std::atomic<int64_t> heroLowestSpeedVersion = 0;
	mutable std::atomic<int64_t> heroLowestSpeedValue = 0;

	explicit TurnInfoCache(const CGHeroInstance * target):
		target(target)
	{}
};

class DLL_LINKAGE TurnInfo
{
private:
	const CGHeroInstance * target;

	// stores cached values per each terrain
	std::vector<bool> noterrainPenalty;

	int flyingMovementValue;
	int waterWalkingValue;
	int roughTerrainDiscountValue;
	int moveCostBaseValue;
	int movePointsLimitLand;
	int movePointsLimitWater;
	int lighthouseSeaMovePoints = 0;
	int movePointsLimitAir;

	bool waterWalkingTest;
	bool flyingMovementTest;
	bool freeShipBoardingTest;
	bool newHorizonsMovement;
	bool newHorizonsPathfinding;
	bool newHorizonsNavigation;
	bool newHorizonsRapidEmbarkation;
	bool newHorizonsRoadmaster;
	bool newHorizonsWayfarer;
	void initializeMovementLimits(TurnInfoCache * sharedCache, int turn, const CSelector & daySelector);

public:
	int hasWaterWalking() const;
	int hasFlyingMovement() const;
	int hasNoTerrainPenalty(const TerrainId & terrain) const;
	int hasFreeShipBoarding() const;

	int getFlyingMovementValue() const;
	int getWaterWalkingValue() const;
	int getRoughTerrainDiscountValue() const;
	int getMovementCostBase() const;
	int getMovePointsLimitLand() const;
	int getMovePointsLimitWater() const;
	int getLighthouseSeaMovePoints() const { return lighthouseSeaMovePoints; }
	int getMovePointsLimitAir() const;
	bool usesNewHorizonsMovement() const { return newHorizonsMovement; }
	bool hasNewHorizonsPathfinding() const { return newHorizonsPathfinding; }
	bool hasNewHorizonsNavigation() const { return newHorizonsNavigation; }
	bool hasNewHorizonsRapidEmbarkation() const { return newHorizonsRapidEmbarkation; }
	bool hasNewHorizonsRoadmaster() const { return newHorizonsRoadmaster; }
	bool hasNewHorizonsWayfarer() const { return newHorizonsWayfarer; }

	TurnInfo(TurnInfoCache * sharedCache, const CGHeroInstance * target, int Turn,
		const CCreatureSet * projectedArmy = nullptr);
	bool isLayerAvailable(const EPathfindingLayer & layer) const;
	int getMaxMovePoints(const EPathfindingLayer & layer) const;
};
