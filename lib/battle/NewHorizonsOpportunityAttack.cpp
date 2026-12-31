/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "NewHorizonsOpportunityAttack.h"
#include "BeastAbility.h"
#include "IBattleState.h"
#include "CBattleInfoCallback.h"
#include "CUnitState.h"
#include "NewHorizonsArchery.h"
#include "NewHorizonsShroud.h"
#include "NewHorizonsStun.h"
#include "../CCreatureHandler.h"
#include <algorithm>
#include <limits>
#include <unordered_map>

VCMI_LIB_NAMESPACE_BEGIN

namespace newHorizonsOpportunityAttack
{
namespace
{
std::string creatureKey(const battle::Unit & unit)
{
	const auto * cr = unit.unitType();
	return cr ? cr->getJsonKey() : std::string();
}

bool footprintsAdjacent(const BattleHexArray & a, const BattleHexArray & b)
{
	for(const auto ha : a)
		for(const auto hb : b)
			if(ha.isAvailable() && hb.isAvailable() && BattleHex::mutualPosition(ha, hb) != -1)
				return true;
	return false;
}
}

namespace
{
int32_t naturalPerRound(const battle::Unit & unit)
{
	const auto key = creatureKey(unit);
	if(key == "core:royalGriffin" || key == "core:hydra" || key == "core:chaosHydra")
		return std::numeric_limits<int32_t>::max();
	if(key == "core:cerberus")
		return 3;
	if(key == "core:griffin")
		return 2;
	return 1;
}
}

int32_t maxPerRound(const battle::Unit & unit)
{
	const int32_t natural = naturalPerRound(unit);
	if(natural == std::numeric_limits<int32_t>::max() || !unit.mayHaveBonusType(BonusType::OPPORTUNITY_ATTACKS))
		return natural;
	return natural + std::max(0, unit.valOfBonuses(BonusType::OPPORTUNITY_ATTACKS));
}

bool creatureExempt(const battle::Unit & mover)
{
	const auto key = creatureKey(mover);
	return key == "new-horizons:wisp"
		|| key == "new-horizons:wispUpgrade"
		|| key == "core:devil"
		|| key == "core:archDevil"
		|| key == "core:harpyHag"
		|| key == "core:fireDragonFly"
		|| key == "core:wraith"
		|| key == "new-horizons:ghost";
}

bool canThreaten(const CBattleInfoCallback & battle, const battle::Unit & threatener)
{
	if(!threatener.alive() || threatener.isGhost() || !threatener.getPosition().isAvailable())
		return false;
	if(threatener.isTurret() || threatener.hasBonusOfType(BonusType::SIEGE_WEAPON))
		return false;
	if(!threatener.canMove() || newHorizonsStun::isStunned(threatener))
		return false;
	const auto * state = dynamic_cast<const battle::CUnitState *>(&threatener);
	if(state && state->opportunityAttacksUsed >= maxPerRound(threatener))
		return false;
	return true;
}

Exemption exemption(const CBattleInfoCallback & battle, const battle::Unit & mover, bool crossesOccupiedHex)
{
	if(creatureExempt(mover))
		return Exemption::ALWAYS;
	// Permanent Shadow and any other source of the marker.
	if(mover.mayHaveBonusType(BonusType::IGNORES_OPPORTUNITY_ATTACKS)
		&& mover.hasBonusOfType(BonusType::IGNORES_OPPORTUNITY_ATTACKS))
		return Exemption::ALWAYS;
	const auto * hero = battle.battleGetOwnerHero(&mover);
	if(mover.isShooter() && newHorizonsArchery::hasSkirmisher(hero))
		return Exemption::ALWAYS;
	if(crossesOccupiedHex && newHorizonsShroud::hasVeiledMovement(hero))
		return Exemption::ALWAYS;
	const auto * state = dynamic_cast<const battle::CUnitState *>(&mover);
	if(state && beastAbility::has(mover, beastAbility::Ability::CAUDAL_AUTOTOMY))
	{
		if(state->caudalAutotomyActivationSerial < 0)
			return Exemption::TAIL;
		if(battle.getBattle() && state->caudalAutotomyActivationSerial == battle.getBattle()->getActivationSerial())
			return Exemption::ALWAYS; // The move that shed the tail stays free to its end.
	}
	return Exemption::NONE;
}

bool moverExempt(const CBattleInfoCallback & battle, const battle::Unit & mover, bool crossesOccupiedHex)
{
	return exemption(battle, mover, crossesOccupiedHex) != Exemption::NONE;
}

bool pathCrossesOccupiedHex(const CBattleInfoCallback & battle, const battle::Unit & mover,
	const BattleHexArray & tiles)
{
	for(const auto hex : tiles)
	{
		if(!hex.isAvailable())
			continue;
		const auto * occupant = battle.battleGetUnitByPos(hex, true);
		if(occupant && occupant->unitId() != mover.unitId())
			return true;
	}
	return false;
}

bool sharesFootprint(const CBattleInfoCallback & battle, const battle::Unit & mover, BattleHex position)
{
	return std::ranges::any_of(mover.getHexes(position), [&](const BattleHex & hex)
	{
		const auto * occupant = hex.isAvailable() ? battle.battleGetUnitByPos(hex, true) : nullptr;
		return occupant && occupant->unitId() != mover.unitId();
	});
}

bool threatensFrom(const CBattleInfoCallback & battle, const battle::Unit & threatener,
	const battle::Unit & mover, BattleHex moverPos)
{
	if(threatener.unitId() == mover.unitId() || !moverPos.isAvailable())
		return false;
	if(!canThreaten(battle, threatener))
		return false;
	if(!battle.battleMatchActionController(&threatener, &mover))
		return false;
	if(!battle.battleCanAttackUnitAction(&threatener, &mover))
		return false;
	return footprintsAdjacent(threatener.getHexes(), mover.getHexes(moverPos));
}

namespace
{
std::vector<const battle::Unit *> threatenersOnLeave(const CBattleInfoCallback & battle,
	const battle::Unit & mover, BattleHex fromPos, BattleHex toPos, const std::set<uint32_t> & alreadyStruck)
{
	std::vector<const battle::Unit *> result;
	if(!fromPos.isAvailable() || !toPos.isAvailable() || fromPos == toPos
		|| !mover.alive() || mover.isGhost() || mover.isInvincible())
		return result;
	for(const auto * unit : battle.battleAliveUnits())
	{
		if(!unit || alreadyStruck.contains(unit->unitId()))
			continue;
		if(threatensFrom(battle, *unit, mover, fromPos))
			result.push_back(unit);
	}
	if(result.size() <= 1)
		return result;

	std::vector<battle::Units> order;
	battle.battleGetTurnOrder(order, 64, 0, 0);
	std::unordered_map<uint32_t, size_t> queueRank;
	size_t idx = 0;
	for(const auto & turn : order)
		for(const auto * u : turn)
			if(u && !queueRank.contains(u->unitId()))
				queueRank.emplace(u->unitId(), idx++);

	std::stable_sort(result.begin(), result.end(), [&](const battle::Unit * a, const battle::Unit * b)
	{
		const auto itA = queueRank.find(a->unitId());
		const auto itB = queueRank.find(b->unitId());
		const size_t rankA = itA != queueRank.end() ? itA->second : std::numeric_limits<size_t>::max();
		const size_t rankB = itB != queueRank.end() ? itB->second : std::numeric_limits<size_t>::max();
		if(rankA != rankB)
			return rankA < rankB;
		const int initA = a->getInitiative();
		const int initB = b->getInitiative();
		if(initA != initB)
			return initA > initB;
		return a->unitId() < b->unitId();
	});
	return result;
}
}

std::vector<const battle::Unit *> provokersOnLeave(const CBattleInfoCallback & battle,
	const battle::Unit & mover, BattleHex fromPos, BattleHex toPos,
	const std::set<uint32_t> & alreadyStruck, bool crossesOccupiedHex)
{
	if(moverExempt(battle, mover, crossesOccupiedHex))
		return {};
	return threatenersOnLeave(battle, mover, fromPos, toPos, alreadyStruck);
}

bool shedsTail(const CBattleInfoCallback & battle, const battle::Unit & mover, BattleHex fromPos,
	BattleHex toPos, const std::set<uint32_t> & alreadyStruck, bool crossesOccupiedHex)
{
	return exemption(battle, mover, crossesOccupiedHex) == Exemption::TAIL
		&& !threatenersOnLeave(battle, mover, fromPos, toPos, alreadyStruck).empty();
}
}

VCMI_LIB_NAMESPACE_END
