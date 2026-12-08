/*
 * IUnitInfo.h, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */

#pragma once

#include <optional>
#include <utility>

#include "../GameConstants.h"
#include "BattleSide.h"
#include "NewHorizonsNecromancyCombat.h"
#include "NewHorizonsElementalAttunement.h"
#include "CartEffectState.h"

class CCreature;

namespace battle
{

class Unit;
class UnitCreatureResolver;
class OwnedUnitStateLoanSource;

class DLL_LINKAGE IUnitEnvironment
{
public:
	/// Optional OWNING acquire capability, distinct from gameplay environment
	/// contributions. Absence keeps native/reference acquisition unchanged.
	/// A present capability must return an owned state or throw, never borrow.
	virtual const OwnedUnitStateLoanSource * ownedUnitStateLoanSource() const noexcept { return nullptr; }
	/// nullopt retains native spell lookup. An owned environment must either
	/// classify within its captured identity domain or explicitly refuse.
	virtual bool unitHasAmmoCart(const Unit * unit) const = 0; //todo: handle ammo cart with bonus system
	/// This Cart or Tent already lost a hit marker in the current action.
	virtual bool unitMarkedThisAction(const Unit *) const { return false; }

	virtual PlayerColor unitEffectiveOwner(const Unit * unit) const = 0;
	virtual std::optional<int> unitMagicResistance(const Unit *) const { return std::nullopt; }
	virtual int unitSylvanTacticsSpeed(const Unit *, int = 0) const { return 0; }
	virtual int unitSylvanTacticsInitiativePercent(const Unit *) const { return 0; }
	virtual int unitFortuneSpeed(const Unit *) const { return 0; }
	virtual int unitSpeedBonus(const Unit *) const { return 0; }
	virtual newHorizonsCartEffects::UnitPassives unitCartPassives(const Unit *) const { return {}; }
	/// Dynamic active-Order contribution; never cache in a unit's bonus-tree cache.
	virtual int unitWarfareStatBonus(const Unit *) const { return 0; }
	virtual bool unitSlowAffectsSpeed(const Unit *) const { return false; }
	virtual newHorizonsNecromancy::CombatPassives unitNecromancyPassives(const Unit *) const { return {}; }
	virtual int unitAdditionalRetaliations(const Unit *) const { return 0; }
	virtual newHorizonsElementalAttunement::UnitPassives unitElementalAttunement(const Unit *) const { return {}; }
	virtual int unitBloodragePainIncrement(const Unit *) const { return 0; }
	virtual bool unitHasVeteranCohesion(const Unit *) const { return false; }
	/// Saved-context Morale range for this unit, or nullopt to use legacy engine limits.
	virtual std::optional<std::pair<int32_t, int32_t>> unitMoraleLimits(const Unit *) const { return std::nullopt; }
	/// Copied legacy luck range, or nullopt to retain native engine limits.
	virtual std::optional<std::pair<int32_t, int32_t>> unitLuckLimits(const Unit *) const { return std::nullopt; }
};

/// Explicit copied preparation values. Engaged zero is a fact, not a fallback sentinel.
struct UnitPreparationHealthBasis
{
	int64_t battleStartMaximumHP;
	int64_t rebirthOriginalHP;
};

class DLL_LINKAGE IUnitInfo
{
public:
	virtual int32_t unitBaseAmount() const = 0;
	/// Legacy providers remain absent. An owned frame must supply both nonnegative values.
	virtual std::optional<UnitPreparationHealthBasis> unitPreparationHealthBasis() const { return std::nullopt; }

	virtual uint32_t unitId() const = 0;
	virtual BattleSide unitSide() const = 0;
	virtual PlayerColor unitOwner() const = 0;
	virtual SlotID unitSlot() const = 0;

	virtual const CCreature * unitType() const = 0;
	/// Null retains the exact native entity/identifier paths; owned providers bind a complete table.
	virtual const UnitCreatureResolver * unitCreatureResolver() const { return nullptr; }
};

}
