/*
 * CArmedInstance.h, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#pragma once

#include "../../bonuses/BonusSerializationContext.h"

#include "CCreatureSet.h"

#include "../CGObjectInstance.h"

#include "../../bonuses/BonusCache.h"
#include "../../bonuses/CBonusSystemNode.h"
#include "../../constants/Enumerations.h"

#include <vcmi/Entity.h>

class CGHeroInstance;
class BattleInfo;
class CGameState;
class JsonSerializeFormat;

namespace caravans { class PreparedCaravanArmy; }

class DLL_LINKAGE CArmedInstance: public CGObjectInstance, public CBonusSystemNode, public CCreatureSet, public IConstBonusProvider
{
private:
	friend class caravans::PreparedCaravanArmy;
	BonusValueCache alignmentMix;

	/// Returns true if creatures of this alignment can be mixed with others without morale penalty
	bool canMixAlignment(EAlignment alignment) const;

	void attachUnitsToArmy();

protected:
	virtual CBonusSystemNode & whereShouldBeAttached(CGameState & gs);
	virtual CBonusSystemNode & whatShouldBeAttached();

public:
	BattleInfo * battle; //set to the current battle, if engaged

	void randomizeArmy(FactionID type);
	virtual void updateMoraleBonusFromArmy();
	virtual const CGHeroInstance * moraleCommander() const;

	void armyChanged() override;
	CArmedInstance * getArmy() final
	{
		return this;
	}
	const CArmedInstance * getArmy() const final
	{
		return this;
	}

	//////////////////////////////////////////////////////////////////////////
	//IConstBonusProvider
	const IBonusBearer * getBonusBearer() const override;

	void attachToBonusSystem(CGameState & gs) override;
	void detachFromBonusSystem(CGameState & gs) override;
	void restoreBonusSystem(CGameState & gs) override;
	//////////////////////////////////////////////////////////////////////////

	CArmedInstance(IGameInfoCallback * cb);
	CArmedInstance(IGameInfoCallback * cb, BonusNodeType nodeType, bool isHypothetic);

	PlayerColor getOwner() const override
	{
		return this->tempOwner;
	}

	TerrainId getCurrentTerrain() const;

	void serializeJsonOptions(JsonSerializeFormat & handler) override;

	void validateArmyBonusSerialization(BonusSerializationContext context) const
	{
		if(context.adjacencyFiltersSupported && context.ordinaryRangedSpecialtiesSupported
		&& context.ordinaryMaintenanceSpecialtiesSupported && context.ordinaryCombatSpecialtiesSupported
		&& context.extendedOrdinarySpecialtiesSupported && context.passiveFactionSkillsSupported) return;
		validateExportedBonusSerialization(context);
		validateStackBonusSerialization(context);
	}

	template<typename Handler>
	void serialize(Handler & h)
	{
		if(h.saving)
			validateTrainingSerialization(h.hasFeature(Handler::Version::NEW_HORIZONS_RECRUITMENT_TRAINING), h.hasFeature(Handler::Version::NEW_HORIZONS_DIPLOMACY_COHORTS));
		if(h.saving)
			validateArmyBonusSerialization(BonusSerializationContext::fromHandler(h));
		h & static_cast<CGObjectInstance &>(*this);
		h & static_cast<CBonusSystemNode &>(*this);
		h & static_cast<CCreatureSet &>(*this);

		if(!h.saving && h.loadingGamestate)
			attachUnitsToArmy();
	}
};
