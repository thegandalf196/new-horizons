/*
 * IBattleInfoCallback.h, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */

#pragma once
#include <algorithm>
#include <optional>
#include <memory>

#include "GameConstants.h"
#include "BattleHexArray.h"
#include "HeroCommand.h"

#include "../constants/Enumerations.h"

#include <vcmi/Entity.h>
#include <vcmi/scripting/ApiTags.h>

#define RETURN_IF_NOT_BATTLE(...) do { if(!duringBattle()) {logGlobal->error("%s called when no battle!", __FUNCTION__); return __VA_ARGS__; } } while (false)

struct CObstacleInstance;
class BattleField;
class CreatureService;
class IBattleInfo;

namespace battle
{
	class IUnitInfo;
	class Unit;
	class CUnitState;
	using Units = boost::container::small_vector<const Unit *, 4>;
	using UnitFilter = std::function<bool(const Unit *)>;
}

namespace scripting
{
	class Pool;
}

struct DamageRange
{
	int64_t min = 0;
	int64_t max = 0;
};

struct DLL_LINKAGE DamageEstimation
{
	DamageRange damage;
	DamageRange kills;
	/// Damage with every mitigating factor of the target left out. Abilities that reflect a strike
	/// back at its author, such as Fire Shield, work from this rather than from the damage dealt.
	DamageRange damageBeforeDefense;
	/// Order or legacy Focus Fire command whose offensive effect contributed, if any.
	/// This is transient calculation metadata and is not serialized or sent over the network.
	HeroCommand attackerOrderCause = HeroCommand::NONE;
	/// Order whose defensive effect contributed to this estimate, if any.
	/// Kept separately because both sides can have an active Order for the same hit.
	HeroCommand defenderOrderCause = HeroCommand::NONE;
	/// All contributing simultaneous Orders, in issue order; transient feedback only.
	std::vector<HeroCommand> attackerOrderCauses;
	std::vector<HeroCommand> defenderOrderCauses;
	/// Transient Archery explanation data for combat feedback and forecasts.
	int archeryDefenseIgnorePercent = 0;
	int archeryCrossfireDamagePercent = 0;
	bool archeryDeadeye = false;
	bool archeryHighArc = false;
	/// The Melee or Ranged Resistance this estimate met, in basis points after the cap
	/// and penetration; -1 when the Resistance rules did not resolve it. Transient.
	int32_t resistanceUsedBasisPoints = -1;
	/// Actual Guardian Spirit absorption during a resolved creature hit; transient feedback only.
	int64_t guardianSpiritAbsorbedDamage = 0;
	/// Incoming portion left after Guardian Spirit absorption, before Health caps it.
	int64_t guardianSpiritOverflowDamage = 0;

	void recordGuardianSpiritAbsorption(int64_t before, int64_t after, int64_t incoming)
	{
		guardianSpiritAbsorbedDamage = std::max<int64_t>(0, before - after);
		guardianSpiritOverflowDamage = guardianSpiritAbsorbedDamage > 0
			? std::max<int64_t>(0, incoming - guardianSpiritAbsorbedDamage) : 0;
	}

};

class DLL_LINKAGE IBattleInfoCallback : public IConstBonusProvider, public scripting::ApiRawPointer<IBattleInfoCallback>
{
public:
	virtual ~IBattleInfoCallback() = default;

	virtual const scripting::Pool & getScriptContextPool() const = 0;
	virtual const IBattleInfo * getBattle() const = 0;
	/// nullopt: legacy service; engaged null: owned domain UNKNOWN, never native fallback.
	/// Provider retains its actual source-bound owned service through every query.
	virtual std::optional<const CreatureService *> battleOwnedCreatureService() const { return std::nullopt; }
	/// Same current bound occurrence only; alias retains its whole Scratch/provider/environment.
	/// nullopt: legacy; engaged null: owned UNKNOWN, never a native acquireState fallback.
	virtual std::optional<std::shared_ptr<battle::CUnitState>> battleAcquireOwnedUnitState(const battle::Unit &) const { return std::nullopt; }
	virtual std::optional<PlayerColor> getPlayerID() const = 0;

	virtual TerrainId battleTerrainType() const = 0;
	virtual BattleField battleGetBattlefieldType() const = 0;

	///return none if battle is ongoing; otherwise the victorious side (0/1) or 2 if it is a draw
	virtual std::optional<BattleSide> battleIsFinished() const = 0;

	virtual si8 battleTacticDist() const = 0; //returns tactic distance in current tactics phase; 0 if not in tactics phase
	virtual BattleSide battleGetTacticsSide() const = 0; //returns which side is in tactics phase, undefined if none (?)
	virtual bool battleHasNativeStack(BattleSide side) const = 0;

	virtual uint32_t battleNextUnitId() const = 0;
	virtual int32_t nextObstacleId() const = 0; //returns next available obstacle ID

	virtual battle::Units battleGetUnitsIf(const battle::UnitFilter & predicate) const = 0;
	/// Player allowed to issue the active unit's actions; does not alter allegiance or effect relationships.
	virtual PlayerColor battleGetActionController(const battle::Unit * unit) const = 0;
	/// Compares the actor's action controller with the target's original battle-side owner.
	virtual bool battleMatchActionController(const battle::Unit * actor, const battle::Unit * target,
		bool sameOwner = false) const = 0;

	virtual const battle::Unit * battleGetUnitByID(uint32_t ID) const = 0;
	virtual const battle::Unit * battleGetUnitByPos(const BattleHex & pos, bool onlyAlive = true) const = 0;

	virtual const battle::Unit * battleActiveUnit() const = 0;

	/// find free hex for adding new stack on the battlefield
	virtual BattleHex getAvailableHex(const Creature * creature, BattleSide side, BattleHex initialPos = {}) const = 0;

	//blocking obstacles makes tile inaccessible, others cause special effects (like Land Mines, Moat, Quicksands)
	virtual std::vector<std::shared_ptr<const CObstacleInstance>> battleGetAllObstaclesOnPos(const BattleHex & tile, bool onlyBlocking = true) const = 0;
	virtual std::vector<std::shared_ptr<const CObstacleInstance>> getAllAffectedObstaclesByStack(const battle::Unit * unit, const BattleHexArray & passed) const = 0;
	virtual std::vector<std::shared_ptr<const CObstacleInstance>> battleGetAllObstacles(std::optional<BattleSide> perspective = std::nullopt) const = 0;

	virtual bool hasFortifications() const = 0;
	virtual bool hasMoat() const = 0;
	virtual EWallState battleGetWallState(EWallPart partOfWall) const = 0;
	/// Canonical New Horizons fortification HP; zero for legacy/proxy battles.
	virtual int32_t getWallStructuralHP(EWallPart partOfWall) const { (void)partOfWall; return 0; }
	virtual int32_t getWallStructuralMaximumHP(EWallPart partOfWall) const { (void)partOfWall; return 0; }
	virtual bool isWallPartAttackable(EWallPart wallPart) const = 0;
	virtual BattleHex wallPartToBattleHex(EWallPart part) const = 0;
	virtual EWallPart battleHexToWallPart(const BattleHex & hex) const = 0;
	virtual BattleHex getTowerShooterHex(EWallPart part) const = 0;
};
