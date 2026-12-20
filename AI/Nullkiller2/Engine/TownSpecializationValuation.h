/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "../../../lib/constants/EntityIdentifiers.h"
#include "../../../lib/constants/Enumerations.h"

class CGHeroInstance;
class CGTownInstance;

namespace NK2AI
{
/// Gold-equivalent daily value of a town's specialization (excluding daily Gold,
/// which CGTownInstance::dailyIncome() already includes).
int32_t townSpecializationDailyGoldValue(const CGTownInstance & town);
/// Immediate visit value for a hero entering an owned town with Coaching Inn or Veterans' Hall.
int32_t townSpecializationVisitGoldValue(const CGTownInstance & town, const CGHeroInstance & hero);
/// Combined extra town reward (Patroness + specialization capture/visit value).
int32_t townSpecializationExtraReward(const CGTownInstance & town, const CGHeroInstance & hero,
	PlayerRelations relations, int dailyIncomeMultiplier);
}
