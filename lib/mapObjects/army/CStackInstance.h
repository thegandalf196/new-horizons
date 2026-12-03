/*
 * CStackInstance.h, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#pragma once

#include "CStackBasicDescriptor.h"
#include "../../entities/creature/NewHorizonsRecruitmentTraining.h"

#include "CCreatureHandler.h"
#include "bonuses/BonusCache.h"
#include "bonuses/CBonusSystemNode.h"
#include "callback/GameCallbackHolder.h"
#include "entities/artifact/CArtifactSet.h"
#include "mapObjects/CGObjectInstance.h"

#include <vcmi/scripting/ApiTags.h>

#include <utility>

class JsonNode;
class CCreature;
class CGHeroInstance;
class CArmedInstance;
class CCreatureArtifactSet;
class JsonSerializeFormat;

namespace caravans { class PreparedCaravanArmy; }

class DLL_LINKAGE CStackInstance : public CBonusSystemNode, public CStackBasicDescriptor, public CArtifactSet, public ACreature, public GameCallbackHolder, public scripting::ApiRawPointer<CStackInstance>
{
	friend class caravans::PreparedCaravanArmy;
	std::pair<int32_t, int32_t> getMoraleLimits() const override;
	TConstBonusListPtr getMoraleBonuses() const override;
	BonusValueCache nativeTerrain;
	BonusValueCache initiative;
	BonusValueCache initiativePresence;

	CArmedInstance * armyInstance = nullptr;

	IGameInfoCallback * getCallback() const final
	{
		return cb;
	}

	newHorizonsTraining::Receipt trainingReceipt;
	TExpType totalExperience; //commander needs same amount of exp as hero
	/// Day's March: the day it belongs to and that day's share of the march left,
	/// in parts of 10000 (newHorizonsMarchLeft::FULL); any other day is a full day.
	int32_t marchLeftDay = -1;
	uint16_t marchLeft = 10000;
public:
	struct RandomStackInfo
	{
		uint8_t level;
		uint8_t upgrade;
	};
	// helper variable used during loading map, when object (hero or town) have creatures that must have same alignment.
	std::optional<RandomStackInfo> randomStack;

	const newHorizonsTraining::Receipt & getTrainingReceipt() const { return trainingReceipt; }
	void setTrainingReceipt(const newHorizonsTraining::Receipt & receipt);
	void validateTrainingSerialization(bool supported, bool cohortsSupported = true) const
	{
		trainingReceipt.validate();
		if(!cohortsSupported && !trainingReceipt.mercenaryOrigins.empty())
			throw std::runtime_error("Cannot discard strategic Diplomacy cohorts");
		if(!cohortsSupported)
			for(const auto & bonus : getExportedBonusList())
				if(newHorizonsTraining::isMercenaryBonus(bonus.get()))
					throw std::runtime_error("Cannot discard strategic Mercenary Captain bonus");
		if(!supported && !trainingReceipt.empty())
			throw std::runtime_error("Cannot discard strategic stack training");
		if(!supported)
			for(const auto & bonus : getExportedBonusList())
				if(bonus->stacking == "new-horizons:fieldInstructor"
					|| bonus->stacking == "new-horizons:drillSergeant"
					|| bonus->stacking == "new-horizons:reinforcementDrill")
					throw std::runtime_error("Cannot discard strategic training bonus");
	}
	/// Today's share of the march left in parts of newHorizonsMarchLeft::FULL; a full day on any other day.
	int getMarchLeft(int day) const { return day == marchLeftDay ? marchLeft : 10000; }
	/// March left never rises during a day; a new day starts full.
	void lowerMarchLeft(int day, int left);
	/// Merging keeps the lower march left of the current day; splitting copies it.
	void mergeMarchLeft(const CStackInstance & other);
	void copyMarchLeft(const CStackInstance & other);
	CArmedInstance * getArmy();
	const CArmedInstance * getArmy() const; //stack must be part of some army, army must be part of some object
	void setArmy(CArmedInstance * ArmyObj);

	TExpType getTotalExperience() const;
	TExpType getAverageExperience() const;
	virtual bool canGainExperience() const;

	template<typename Handler>
	void serialize(Handler & h)
	{
		if(h.saving)
		{
			validateTrainingSerialization(h.hasFeature(Handler::Version::NEW_HORIZONS_RECRUITMENT_TRAINING), h.hasFeature(Handler::Version::NEW_HORIZONS_DIPLOMACY_COHORTS));
			for(const auto & bonus : getExportedBonusList())
				bonus->validateTrainingSerialization(h);
		}
		h & static_cast<CBonusSystemNode &>(*this);
		h & static_cast<CStackBasicDescriptor &>(*this);
		h & static_cast<CArtifactSet &>(*this);

		ObjectInstanceID dummyID;
		h & dummyID;

		h & totalExperience;
		h & trainingReceipt;
		if(!h.saving)
			setTrainingReceipt(trainingReceipt);
		// Daily state: an older format forgets only today's march, so it is not refused.
		if(h.hasFeature(Handler::Version::NEW_HORIZONS_MARCH_LEFT))
		{
			h & marchLeftDay;
			h & marchLeft;
		}
		else if(!h.saving)
		{
			marchLeftDay = -1;
			marchLeft = 10000;
		}
	}

	void serializeJson(JsonSerializeFormat & handler);

	//overrides CBonusSystemNode
	std::string bonusToString(const std::shared_ptr<Bonus> & bonus) const override; // how would bonus description look for this particular type of node
	ImagePath bonusToGraphics(const std::shared_ptr<Bonus> & bonus) const; //file name of graphics from StackSkills , in future possibly others

	//IConstBonusProvider
	const IBonusBearer * getBonusBearer() const override;
	//INativeTerrainProvider
	FactionID getFactionID() const override;

	virtual ui64 getPower() const;
	/// Returns total market value of resources needed to recruit this unit
	virtual ui64 getMarketValue() const;
	CCreature::CreatureQuantityId getQuantityID() const;
	std::string getQuantityTXT(bool capitalized = true) const;
	virtual int getExpRank() const;
	virtual int getLevel() const; //different for regular stack and commander
	CreatureID getCreatureID() const; //-1 if not available
	std::string getName() const; //plural or singular
	CStackInstance(IGameInfoCallback * cb);
	CStackInstance(IGameInfoCallback * cb, BonusNodeType nodeType, bool isHypothetic = false);
	CStackInstance(IGameInfoCallback * cb, const CreatureID & id, TQuantity count, bool isHypothetic = false);
	virtual ~CStackInstance() = default;

	void setType(const CreatureID & creID);
	void setType(const CCreature * c) final;
	void setCount(TQuantity amount) final;

	/// Gives specified amount of stack experience that will not be scaled by unit size
	void giveAverageStackExperience(TExpType exp);
	void giveTotalStackExperience(TExpType exp);

	bool valid(bool allowUnrandomized) const;
	ArtPlacementMap putArtifact(const ArtifactPosition & pos, const CArtifactInstance * art) override; //from CArtifactSet
	void removeArtifact(const ArtifactPosition & pos) override;
	ArtBearer bearerType() const override; //from CArtifactSet
	std::string nodeName() const override; //from CBonusSystemnode
	PlayerColor getOwner() const override;

	int32_t getInitiative(int turn = 0) const final;
	bool isNativeTerrain(TerrainId terrain) const override;
	TerrainId getCurrentTerrain() const;
};
