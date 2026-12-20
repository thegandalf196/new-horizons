/*
 * SiegeInfo.h, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#pragma once
#include "../GameConstants.h"

//only for use in BattleInfo
struct DLL_LINKAGE SiegeInfo
{
	std::map<EWallPart, EWallState> wallState;
	// Canonical New Horizons fortifications retain their real structural HP in
	// addition to the legacy visual state. Empty/false means legacy battle.
	std::map<EWallPart, int32_t> structuralHP;
	std::map<EWallPart, int32_t> structuralMaximumHP;
	bool canonicalStructuralHP = false;
	EGateState gateState;

	SiegeInfo();

	// return EWallState decreased by value of damage points
	static EWallState applyDamage(EWallState state, unsigned int value);
	static constexpr int32_t MAX_GOVERNOR_STRUCTURAL_BONUS = 2000000;
	static int32_t maximumStructuralHP(EWallPart part);
	int32_t structuralMaximum(EWallPart part) const;
	void initializeStructuralHP(int32_t reinforcementBonus);
	void validateSerialization() const;
	static EWallState stateFromStructuralHP(EWallPart part, int32_t hp);
	static EWallState stateFromStructuralHP(int32_t hp, int32_t maximum);

	template <typename Handler> void serialize(Handler &h)
	{
		if(h.saving)
			validateSerialization();
		h & wallState;
		h & structuralHP;
		h & canonicalStructuralHP;
		h & gateState;
		h & structuralMaximumHP;
		if(!h.saving)
			validateSerialization();
	}
};
