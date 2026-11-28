/*
 * NewHorizonsShadowMagnitudes.h, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#pragma once

#include <cstdint>

class CGHeroInstance;

namespace newHorizonsMagic
{
/// Captured caster specialty after ordinary damage adjustments, with one integer floor.
DLL_LINKAGE int64_t lifeDrainDamageWithSpecialty(const CGHeroInstance * hero, int64_t ordinaryDamage);

/// Portion of actual Life Drain damage healed, before recipient wound limits.
DLL_LINKAGE int32_t lifeDrainHealingPercent(const CGHeroInstance * hero);

/// Transfer from the applied native damage receipt, excluding prehit temporary HP.
DLL_LINKAGE int64_t lifeDrainRecoveryFromDamage(const CGHeroInstance * hero,
	int64_t appliedDamage, int64_t prehitTemporaryHealth);

/// Pure magnitude with the already-composed cast coefficient. Night Feeder is
/// applied after the ordinary base cap. This is a lifesteal rate, not healed HP.
DLL_LINKAGE int32_t vampirismHealBasisPoints(int32_t rawSpellPower, int32_t coefficientBasisPoints, int32_t empowerBonusPercent, bool nightFeeder);

/// Pure Doom magnitude. Only its Spell Power term is scaled; fixed35 and cap60
/// remain unchanged. Initiative handling and recipient eligibility stay outside.
DLL_LINKAGE int32_t doomCripplingPenaltyPercent(int32_t rawSpellPower, int32_t coefficientBasisPoints, int32_t empowerBonusPercent);
}
