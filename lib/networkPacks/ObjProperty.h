/*
 * ObjProperty.h, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#pragma once

#include "../constants/VariantIdentifier.h"
#include "../constants/EntityIdentifiers.h"

enum class ObjProperty : int8_t
{
	INVALID,
	OWNER,
	UNUSED,
	PRIMARY_STACK_COUNT,
	VISITORS,
	VISITED,
	ID,
	AVAILABLE_CREATURE,
	MONSTER_COUNT,
	MONSTER_POWER,
	MONSTER_EXP,
	MONSTER_RESTORE_TYPE,
	MONSTER_REFUSED_JOIN,

	//town-specific
	STRUCTURE_ADD_VISITING_HERO,
	STRUCTURE_CLEAR_VISITORS,
	STRUCTURE_ADD_GARRISONED_HERO, //changing buildings state
	BONUS_VALUE_FIRST,
	BONUS_VALUE_SECOND, //used in Rampart for special building that generates resources (storing resource type and quantity)

	SEERHUT_VISITED,
	SEERHUT_COMPLETE,
	SEERHUT_ADVANCE, //move a multi-quest seer hut to its next offerable quest
	OBELISK_VISITED,

	//creature-bank specific
	BANK_DAYCOUNTER,
	BANK_CLEAR,

	//object with reward
	REWARD_SELECT,
	REWARD_CLEARED,

	//hero-specific, authoritative weekly economic allowance
	NEW_HORIZONS_LAND_SURVEYOR_LAST_WEEK,
	NEW_HORIZONS_PROSPECTOR_LAST_WEEK,

	// Explicit identity for unclaimed creature-bank loot; never inferred from stacks.
	BANK_PENDING_CREATURE_REWARD,

	NEW_HORIZONS_MINE_MERCENARY_WEEK,
	NEW_HORIZONS_MINE_MERCENARY_PENDING,
	NEW_HORIZONS_HOARDER_LAST_WEEK,
	NEW_HORIZONS_COMPANY_DEFENSE_WEEK,
	NEW_HORIZONS_COMPANY_DEFENSE_OWNER,
	NEW_HORIZONS_COMPANY_DEFENSE_SLOT,
	NEW_HORIZONS_BATTLE_TESTED_POWER,
	NEW_HORIZONS_TOWN_SPEC_VISIT_WEEK,
	NEW_HORIZONS_ARMY_INSPECTED, // the player who has now seen a neutral army's exact numbers
	NEW_HORIZONS_WEEKLY_PAYMENT // what a flagged weekly structure paid this week, see WeeklyPayment
};

class NumericID : public StaticIdentifier<NumericID>
{
public:
	using StaticIdentifier<NumericID>::StaticIdentifier;

	static si32 decode(const std::string & identifier)
	{
		return std::stoi(identifier);
	}
	static std::string encode(const si32 index)
	{
		return std::to_string(index);
	}
};

using ObjPropertyID = VariantIdentifier<NumericID, MapObjectID, ObjectInstanceID, CreatureID, PlayerColor, TeamID>;
