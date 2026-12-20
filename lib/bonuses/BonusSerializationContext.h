/*
 * BonusSerializationContext.h, part of VCMI engine
 * Authors: listed in file AUTHORS in main folder
 * License: GNU General Public License v2.0 or later; see license.txt.
 */
#pragma once

/// Target-codec facts, propagated unchanged through serialized Bonus owners.
struct BonusSerializationContext
{
	bool adjacencyFiltersSupported;
	bool combatEventParametersSerialized;
	bool ordinaryRangedSpecialtiesSupported = false;
	bool ordinaryMaintenanceSpecialtiesSupported = false;
	bool ordinaryCombatSpecialtiesSupported = false;
	bool extendedOrdinarySpecialtiesSupported = false;
	bool passiveFactionSkillsSupported = false;
	bool nativeRulesRedesignSupported = false;
	bool commandAuthoritySupported = false;
	bool creatureAbilityProvenanceSupported = false;
	bool fortressSpecialtiesSupported = false;
	bool confluxSpecialtiesSupported = false;
	bool factionSupportEquipmentSupported = false;

	/// Every supported format carries every capability.
	template<typename Handler>
	static BonusSerializationContext fromHandler(const Handler &)
	{
		return {true, true, true, true, true, true, true, true, true, true, true, true, true};
	}
};
