/*
 * SetStackEffect.h, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#pragma once

#include "../bonuses/BonusSerializationContext.h"

#include <algorithm>

#include "NetPacksBase.h"

#include "../bonuses/Bonus.h"
#include "../battle/NewHorizonsOffense.h"
#include "../battle/BattleForm.h"
#include "../battle/BattleEffectExchange.h"

class IBattleState;
class IBattleInfo;

struct DLL_LINKAGE SetStackEffect : public CPackForClient
{
	BattleID battleID = BattleID::NONE;
	std::vector<std::pair<ui32, std::vector<Bonus>>> toAdd;
	std::vector<std::pair<ui32, std::vector<Bonus>>> toUpdate;
	std::vector<std::pair<ui32, std::vector<Bonus>>> toRemove;
	std::optional<battle::BattleEffectExchange> exchange;
	void validateExchange() const
	{
		if(exchange)
		{
			if(!toAdd.empty() || !toUpdate.empty() || !toRemove.empty())
				throw std::runtime_error("Atomic spell-effect exchange cannot mix ordinary effect changes");
			exchange->validateShape();
		}
	}

	void visitTyped(ICPackVisitor & visitor) override;
	void validateGazeApplication(const IBattleInfo & battle) const;
	void validateConfusionMarkers() const
	{
		for(const auto * changes : {&toAdd, &toUpdate, &toRemove})
		{
			for(const auto & entry : *changes)
			{
				for(const Bonus & bonus : entry.second)
					bonus.validateConfusionPendingMarker();
			}
		}
	}

	template <typename Handler> void serialize(Handler & h)
	{
		if(h.saving)
		{
			validateExchange();
			for(const auto * changes : {&toAdd, &toUpdate, &toRemove})
				for(const auto & entry : *changes)
					for(const Bonus & bonus : entry.second)
						bonus.validatePlagueSerialization(h);
			for(const auto * changes : {&toAdd, &toUpdate, &toRemove})
				for(const auto & entry : *changes)
					for(const Bonus & bonus : entry.second)
						bonus.validateTrainingSerialization(h);
			for(const auto * changes : {&toAdd, &toUpdate, &toRemove})
				for(const auto & entry : *changes)
					for(const Bonus & bonus : entry.second)
						bonus.validateSwiftRebirthSerialization(h);
			for(const auto * changes : {&toAdd, &toUpdate, &toRemove})
				for(const auto & entry : *changes)
					for(const Bonus & bonus : entry.second)
					{
						bonus.validateAllMagicVulnerabilitySerialization(h);
						bonus.validateFrozenSerialization(h);
						bonus.validateSerpentsEmbraceSerialization(h);
						bonus.validateParalyzingGazeSerialization(h);
					}
			validateConfusionMarkers();
		}
		h & battleID;
		h & toAdd;
		h & toUpdate;
		h & toRemove;
		h & exchange;
		if(!h.saving)
			validateExchange();
		if(!h.saving)
			validateConfusionMarkers();
		assert(battleID != BattleID::NONE);
	}
};
