/*
 * IBonusBearer.h, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#pragma once

#include "Bonus.h"

class DLL_LINKAGE IBonusBearer
{
public:
	//new bonusing node interface
	// * selector is predicate that tests if Bonus matches our criteria
	IBonusBearer() = default;
	virtual ~IBonusBearer() = default;
	virtual TConstBonusListPtr getAllBonuses(const CSelector &selector, const std::string &cachingStr = {}) const = 0;
	/// Returns every selected, updated and limited bonus before identical bonuses are stacked.
	virtual TConstBonusListPtr getUnstackedBonuses(const CSelector & selector) const = 0;
	int valOfBonuses(const CSelector &selector, const std::string &cachingStr = {}, int baseValue = 0) const;
	bool hasBonus(const CSelector &selector, const std::string &cachingStr = {}) const;
	TConstBonusListPtr getBonuses(const CSelector &selector, const std::string &cachingStr = {}) const;

	std::shared_ptr<const Bonus> getBonus(const CSelector &selector) const; //returns any bonus visible on node that matches (or nullptr if none matches)

	//Optimized interface (with auto-caching)
	int applyBonuses(BonusType type, int baseValue) const; //subtype -> subtype of bonus;
	int valOfBonuses(BonusType type) const; //subtype -> subtype of bonus;
	bool hasBonusOfType(BonusType type) const;//determines if hero has a bonus of given type (and optionally subtype)
	int valOfBonuses(BonusType type, BonusSubtypeID subtype) const; //subtype -> subtype of bonus;
	bool hasBonusOfType(BonusType type, BonusSubtypeID subtype) const;//determines if hero has a bonus of given type (and optionally subtype)
	bool hasBonusFrom(BonusSource source) const;
	bool hasBonusFrom(BonusSource source, BonusSourceID sourceID) const;
	// A deterministic (100% or greater) ability is not converted into a random one.
	int favorableCreatureAbilityChanceBasisPoints(int basePercentage) const;
	/// The chance of an ability on a hit, in hundredths of a percent, with what the unit adds to such chances.
	int raisedAbilityChance(int basisPoints) const;

	TConstBonusListPtr getBonusesFrom(BonusSource source) const;
	TConstBonusListPtr getBonusesOfType(BonusType type) const;
	TConstBonusListPtr getBonusesOfType(BonusType type, BonusSubtypeID subtype) const;

	/// Explicit projected views bypass versioned caches; live default unchanged.
	virtual bool isBonusCacheable() const { return true; }
	/// False proves the complete raw source domain cannot supply this type,
	/// including currently rejected limiters and alternate supported forms.
	/// Unknown/custom providers must keep true; never use effective-list absence.
	virtual bool mayHaveBonusType(BonusType type) const { return true; }
	virtual int32_t getTreeVersion() const = 0;
};
