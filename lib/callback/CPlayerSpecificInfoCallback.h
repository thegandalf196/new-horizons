/*
 * CPlayerSpecificInfoCallback.h, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#pragma once

#include "CGameInfoCallback.h"
#include "../entities/artifact/ArtifactCollections.h"

struct QuestInfo;
struct ScenarioEventJournalEntry;

class ResourceSet;

/// One item for sale in the Artifact Merchants of a town.
struct ArtifactMerchantOffer
{
	ArtifactID artifact;
	int goldPrice = 0; ///< for the hero who buys, with the discounts of that hero
	bool reserved = false; ///< kept this week for a combination artifact of the kingdom
};

class DLL_LINKAGE CPlayerSpecificInfoCallback : public CGameInfoCallback
{
public:
	using CGameInfoCallback::canGetFullInfo;
	// keep player-specific override in scope
	using CGameInfoCallback::howManyTowns;

	virtual int howManyTowns() const;
	virtual int howManyHeroes(bool includeGarrisoned = true) const;
	virtual int3 getGrailPos(double *outKnownRatio);

	virtual std::vector <const CGTownInstance *> getTownsInfo(bool onlyOur = true) const; //true -> only owned; false -> all visible
	virtual int getHeroSerial(const CGHeroInstance * hero, bool includeGarrisoned=true) const;
	virtual const CGTownInstance* getTownBySerial(int serialId) const; // serial id is [0, number of towns)
	virtual const CGHeroInstance* getHeroBySerial(int serialId, bool includeGarrisoned=true) const; // serial id is [0, number of heroes)
	virtual std::vector <const CGHeroInstance *> getHeroesInfo() const;
	virtual std::vector <const CGObjectInstance * > getMyObjects() const; //returns all objects flagged by belonging player
	virtual std::vector <QuestInfo> getMyQuests() const;
	virtual std::vector<ScenarioEventJournalEntry> getMyScenarioEventJournal() const;

	/// What the Artifact Merchant of a town of this player sells now. Empty for other towns and without a merchant.
	/// Without a buyer the prices are those without a discount.
	std::vector<ArtifactMerchantOffer> getArtifactMerchantOffers(const CGTownInstance * town, const CGHeroInstance * buyer = nullptr) const;
	/// The combination artifacts that the heroes of this player have started, the closest to completion first.
	std::vector<artifactCollections::StartedCollection> getStartedCollections() const;

	virtual int getResourceAmount(GameResID type) const;
	virtual ResourceSet getResourceAmount() const;
};
