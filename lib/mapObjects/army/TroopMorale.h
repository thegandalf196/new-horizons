/*
 * TroopMorale.h, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#pragma once

#include "../../bonuses/BonusSelector.h"

VCMI_LIB_NAMESPACE_BEGIN

/// The morale an army has from how many factions serve in it. The penalty for undead among them is a second
/// morale bonus of the same type and source, and the two come in no fixed order: never take the first of both.
inline CSelector troopMoraleSelector()
{
	return Selector::sourceType()(BonusSource::ARMY).And(Selector::type()(BonusType::MORALE))
		.And(Selector::source(BonusSource::ARMY, BonusCustomSource::undeadMoraleDebuff).Not());
}

VCMI_LIB_NAMESPACE_END
