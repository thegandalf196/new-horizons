/*
 * UnitEnvironmentQueries.cpp, part of VCMI engine
 * Authors: listed in file AUTHORS in main folder
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 */
#include "StdInc.h"
#include "NewHorizonsCartEffects.h"
#include "NewHorizonsSylvanTactics.h"
#include "UnitEnvironmentQueries.h"
#include "UnitOwnershipQuery.h"
#include "Unit.h"
#include "UnitCreatureResolver.h"
#include "NewHorizonsBloodrage.h"
#include "../spells/NewHorizonsMagic.h"
#include "../spells/NewHorizonsSorceryRevision.h"
#include <algorithm>
#include <stdexcept>

newHorizonsNecromancy::CombatPassives battle::UnitEnvironmentContext::filterNecromancyPassives(
	const newHorizonsNecromancy::CombatPassives & captured, CreatureID creature) const
{
	return newHorizonsNecromancy::passivesForCreature(captured, creature);
}

battle::UnitEnvironmentQueries::UnitEnvironmentQueries(const UnitEnvironmentContext & context) : context(context) {}

bool battle::UnitEnvironmentQueries::unitHasAmmoCart(const Unit * unit) const
{
	if(!context.available() || !unit)
		return false;
	context.requireSubject(*unit);
	const auto side = context.ownership().playerToSide(context.ownership().owner(*unit));
	if(side == BattleSide::NONE || !context.sideHasAmmoArtifact(side))
		return false;
	// The equipped Cart supplies ammunition until its battlefield unit is destroyed. The first
	// matching Cart unit, dead or alive, decides; a battle without one reads the artifact alone.
	const auto carts = context.unitsIf([this, unit](const Unit * candidate)
	{
		return candidate->isAmmoCart() && context.ownership().matches(*candidate, *unit, true);
	});
	return carts.empty() || carts.front()->alive();
}

PlayerColor battle::UnitEnvironmentQueries::unitEffectiveOwner(const Unit * unit) const
{
	if(!context.available())
		return PlayerColor::CANNOT_DETERMINE;
	if(!unit)
		throw std::invalid_argument("Unit ownership requires a subject");
	context.requireSubject(*unit);
	return context.ownership().owner(*unit);
}

std::optional<int> battle::UnitEnvironmentQueries::unitMagicResistance(const Unit * unit) const
{
	if(!context.available() || !unit)
		return std::nullopt;
	context.requireSubject(*unit);
	return context.magicResistance(unit);
}

int battle::UnitEnvironmentQueries::unitSylvanTacticsSpeed(const Unit * unit, int turn) const
{
	if(!newHorizonsSylvanTactics::ordinary(unit) || !context.available()) return 0;
	context.requireSubject(*unit);
	const auto side = context.ownership().playerToSide(context.ownership().owner(*unit));
	if(side != BattleSide::ATTACKER && side != BattleSide::DEFENDER) return 0;
	// Policy 6 Fleetfoot follows the stack's own Waiting flag until its resumed activation begins.
	return context.fortune(side).tactics.speedBonus(unit->unitId(), turn, unit->waited(turn));
}
int battle::UnitEnvironmentQueries::unitSylvanTacticsInitiativePercent(const Unit * unit) const
{
	if(!newHorizonsSylvanTactics::ordinary(unit) || !context.available()) return 0;
	context.requireSubject(*unit);
	for(auto side : {BattleSide::ATTACKER, BattleSide::DEFENDER})
	 if(context.fortune(side).tactics.disrupted.contains(unit->unitId())) return newHorizonsSylvanTactics::DISRUPTIVE_INITIATIVE_PERCENT;
	return 0;
}

int battle::UnitEnvironmentQueries::unitFortuneSpeed(const Unit * unit) const
{
	if(!unit || !context.available())
		return 0;
	context.requireSubject(*unit);
	const auto side = context.ownership().playerToSide(context.ownership().owner(*unit));
	return side == BattleSide::ATTACKER || side == BattleSide::DEFENDER
		? context.fortune(side).speedBonus(unit->unitId()) : 0;
}

int battle::UnitEnvironmentQueries::bloodrageDamagePercent(const Unit * unit) const
{
	if(!context.available() || !unit)
		return 0;
	context.requireSubject(*unit);
	if(!unit->alive() || unit->isGhost())
		return 0;
	const auto side = context.ownership().playerToSide(context.ownership().owner(*unit));
	if(side != BattleSide::ATTACKER && side != BattleSide::DEFENDER)
		return 0;
	const int cap = std::max(0, context.bloodrageCap(side));
	if(cap == 0)
		return 0;
	const int globalDamage = std::max(0, context.bloodrageDamage(side));
	const int personalIncrement = std::max(0, unit->getPersonalBloodrageIncrement());
	return static_cast<int>(std::min<int64_t>(cap, static_cast<int64_t>(globalDamage) + personalIncrement));
}

bool battle::UnitEnvironmentQueries::unitSlowAffectsSpeed(const Unit * unit) const
{
	if(!context.available() || !unit)
		return false;
	context.requireSubject(*unit);
	return newHorizonsSorceryRevision::slowAffectsSpeed(context.magicRules());
}

int battle::UnitEnvironmentQueries::unitSpeedBonus(const Unit * unit) const
{
	if(!context.available() || !unit)
		return 0;
	context.requireSubject(*unit);
	if(!unit->alive() || unit->isGhost())
		return 0;
	const auto side = context.ownership().playerToSide(context.ownership().owner(*unit));
	if(side != BattleSide::ATTACKER && side != BattleSide::DEFENDER)
		return 0;
	const int cap = context.bloodrageCap(side);
	const int damage = bloodrageDamagePercent(unit);
	const int bonus = std::max(0, context.bloodrageSpeed(side));
	return cap > 0 && static_cast<int64_t>(damage) * 2 >= cap ? bonus : 0;
}

int battle::UnitEnvironmentQueries::unitAdditionalRetaliations(const Unit * unit) const
{
	if(!context.available() || !unit)
		return 0;
	context.requireSubject(*unit);
	if(!unit->alive() || unit->isGhost())
		return 0;
	const auto side = context.ownership().playerToSide(context.ownership().owner(*unit));
	if(side != BattleSide::ATTACKER && side != BattleSide::DEFENDER)
		return 0;
	const int cap = context.bloodrageCap(side);
	const int damage = bloodrageDamagePercent(unit);
	const int bonus = std::max(0, context.bloodrageRetaliations(side));
	return cap > 0 && static_cast<int64_t>(damage) * 2 >= cap ? bonus : 0;
}

int battle::UnitEnvironmentQueries::unitBloodragePainIncrement(const Unit * unit) const
{
	if(!context.available() || !unit)
		return 0;
	context.requireSubject(*unit);
	if(!unit->alive() || unit->isGhost())
		return 0;
	const auto side = context.ownership().playerToSide(context.ownership().owner(*unit));
	if(side != BattleSide::ATTACKER && side != BattleSide::DEFENDER)
		return 0;
	const int rank = context.bloodrageRank(side);
	const int increment = context.bloodragePain(side);
	return context.bloodrageCap(side) > 0 && rank > 0
		&& (increment == newHorizonsBloodrage::incrementForRank(rank)
			|| increment == 2 * newHorizonsBloodrage::incrementForRank(rank)) ? increment : 0;
}

bool battle::UnitEnvironmentQueries::unitHasVeteranCohesion(const Unit * unit) const
{
	if(!context.available() || !unit)
		return false;
	context.requireSubject(*unit);
	const auto owner = context.ownership().owner(*unit);
	for(const auto side : {BattleSide::ATTACKER, BattleSide::DEFENDER})
		if(context.ownership().sidePlayer(side) == owner)
			return context.sideHasVeteranCohesion(side);
	return false;
}

std::optional<std::pair<int32_t, int32_t>> battle::UnitEnvironmentQueries::unitMoraleLimits(const Unit * unit) const
{
	if(!context.available() || !unit)
		return std::nullopt;
	context.requireSubject(*unit);
	return newHorizonsMagic::moraleLimits(context.magicRules());
}

newHorizonsNecromancy::CombatPassives battle::UnitEnvironmentQueries::unitNecromancyPassives(const Unit * unit) const
{
	if(!context.available() || !unit)
		return {};
	context.requireSubject(*unit);
	const auto side = context.ownership().playerToSide(context.ownership().owner(*unit));
	if(side != BattleSide::ATTACKER && side != BattleSide::DEFENDER)
		return {};
	return context.filterNecromancyPassives(context.necromancyPassives(side), unit->creatureId());
}

newHorizonsElementalAttunement::UnitPassives battle::UnitEnvironmentQueries::unitElementalAttunement(const Unit * unit) const
{
	if(!context.available() || !unit) return {};
	context.requireSubject(*unit);
	if(const auto observed = context.committedElementalAttunement(unit)) return *observed;
	const auto side = unit->unitSide(); // Army passives follow the original hero bonus source.
	if(side != BattleSide::ATTACKER && side != BattleSide::DEFENDER) return {};
	if(!context.knowsElementalAttunementProfile(side))
		throw std::invalid_argument("Unknown hero policy requires admitted current elemental unit facts");
	const auto profile = context.elementalAttunementProfile(side);
	if(profile.rank == 0) return {};
	const auto mask = context.elementalAttunementMask(side);
	if(const auto * resolver = unit->unitCreatureResolver())
		return newHorizonsElementalAttunement::passivesForCreatureKey(profile, mask,
			resolver->encode(unit->creatureId().getNum()));
	return newHorizonsElementalAttunement::passivesForCreature(profile, mask, unit->creatureId());
}


newHorizonsCartEffects::UnitPassives battle::UnitEnvironmentQueries::unitCartPassives(const Unit * unit) const
{
	if(!context.available() || !unit) return {};
	context.requireSubject(*unit);
	const auto side = context.ownership().playerToSide(context.ownership().owner(*unit));
	if((side != BattleSide::ATTACKER && side != BattleSide::DEFENDER) || side != unit->unitSide() || !unit->unitType()
		|| unit->isTurret() || unit->hasBonusOfType(BonusType::SIEGE_WEAPON)
		|| unit->unitSlot() == SlotID::COMMANDER_SLOT_PLACEHOLDER
		|| unit->isClone() || unit->getPhantomInitialIntegrity() > 0)
		return {};
	return newHorizonsCartEffects::passives(context.cartProfile(side), *unit);
}
