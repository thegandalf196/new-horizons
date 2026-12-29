/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "NewHorizonsCartEffects.h"
#include "NewHorizonsSupportEquipment.h"
#include "NewHorizonsCombatSkills.h"
#include "CBattleInfoCallback.h"
#include "BattleAttackInfo.h"
#include "Unit.h"
#include "UnitCreatureResolver.h"
#include "IBattleState.h"
#include "SupportMachineMarkers.h"
#include "../CCreatureHandler.h"
#include "../mapObjects/CGHeroInstance.h"
#include "../entities/hero/NewHorizonsQuartermaster.h"
#include <algorithm>
#include <limits>

namespace newHorizonsCartEffects
{
namespace
{
int linear(int base, int perSiege, int value, int cap)
{
	return static_cast<int>(std::clamp<int64_t>(int64_t{base} + int64_t{perSiege} * std::max(0, value), 0, cap));
}
int saturate(int64_t value)
{
	return static_cast<int>(std::clamp<int64_t>(value, 0, std::numeric_limits<int>::max()));
}
bool creature(const battle::Unit * unit)
{
	return unit && unit->unitType() && !unit->isTurret()
		&& !unit->hasBonusOfType(BonusType::SIEGE_WEAPON)
		&& unit->unitSlot() != SlotID::COMMANDER_SLOT_PLACEHOLDER
		&& !unit->isClone() && unit->getPhantomInitialIntegrity() == 0;
}
/// The creature's identifier in the unit's own identity domain (owned AI frames bind a resolver).
std::string creatureKey(const battle::Unit & unit)
{
	if(const auto * resolver = unit.unitCreatureResolver())
		return resolver->encode(unit.creatureId().getNum());
	return unit.unitType() ? unit.unitType()->getJsonKey() : std::string();
}
bool standingEffect(FactionID faction)
{
	return faction == FactionID::CASTLE || faction == FactionID::STRONGHOLD
		|| faction == FactionID::CONFLUX || faction == FactionID::DUNGEON;
}
}
const CGHeroInstance * commander(const CBattleInfoCallback & battle, const battle::Unit * unit)
{
	if(!creature(unit)) return nullptr;
	const auto * hero = battle.battleGetOwnerHero(unit);
	return hero && battle.playerToSide(hero->getOwner()) == unit->unitSide()
		&& battle.battleGetActionController(unit) == hero->getOwner() ? hero : nullptr;
}
Profile capture(const CGHeroInstance * hero, int round, bool standing)
{
	return {standing ? activeFaction(hero) : FactionID::NONE, cartScaling(hero), round};
}
UnitPassives passives(const Profile & profile, const battle::Unit & unit)
{
	UnitPassives result;
	if(profile.faction == FactionID::CASTLE)
		result.speed = wagonSpeed(profile.siege);
	else if(profile.faction == FactionID::STRONGHOLD)
		result.attack = drumAttack(profile.siege, profile.round);
	else if(profile.faction == FactionID::CONFLUX && prismElemental(unit))
		result.vulnerabilitySuppressionBasisPoints = prismBasisPoints(profile.siege);
	else if(profile.faction == FactionID::DUNGEON && obeliskShooter(unit))
		result.obeliskRangedGaze = true;
	return result;
}
UnitPassives passives(const CBattleInfoCallback & battle, const battle::Unit * target)
{
	if(!creature(target)) return {};
	const auto * hero = commander(battle, target);
	if(!hero) return {};
	// A hot environment query: the unit scan runs only for a hero whose Cart has a standing effect.
	const bool standing = standingEffect(activeFaction(hero)) && !supportMachineMarkers::cartDestroyed(battle, target->unitSide());
	return standing ? passives(capture(hero, battle.battleGetRound(), true), *target) : UnitPassives{};
}
int cartScaling(const CGHeroInstance * hero)
{
	return newHorizonsQuartermaster::cartSupply(hero);
}
FactionID activeFaction(const CGHeroInstance * hero)
{
	return newHorizonsEquipment::manufacture(hero, ArtifactPosition::MACH2);
}
bool equipped(const CGHeroInstance * hero, FactionID faction)
{
	return faction != FactionID::NONE && activeFaction(hero) == faction;
}
bool equipped(const CBattleInfoCallback & battle, const CGHeroInstance * hero, FactionID faction)
{
	if(!equipped(hero, faction))
		return false;
	for(const auto side : {BattleSide::ATTACKER, BattleSide::DEFENDER})
		if(battle.getBattle() && battle.getBattle()->getSideHero(side) == hero)
			return !supportMachineMarkers::cartDestroyed(battle, side);
	return false;
}
int wagonSpeed(int supply) { return 1 + std::max(0, supply) / 60; }
int drumAttack(int supply, int round)
{
	if(round < 1) return 0;
	return saturate(int64_t{round} + int64_t{round} * std::max(0, supply) / 100);
}
int prismBasisPoints(int supply) { return linear(2500, 50, supply, 8000); }
int capacitorShredBasisPoints(int supply) { return linear(500, 10, supply, 10000); }
int reliquaryMaximumSpellPower(int battleStartSpellPower, int supply)
{
	return saturate((int64_t{std::max(0, battleStartSpellPower)} * (60 + int64_t{std::max(0, supply)}) + 119) / 120);
}
int reliquarySpellPower(int souls, int battleStartSpellPower, int supply)
{
	const int64_t scale = 60 + int64_t{std::max(0, supply)};
	const int64_t gained = int64_t{std::max(0, souls)} * scale / (60 * SOULS_PER_SPELL_POWER);
	return saturate(std::min<int64_t>(gained, reliquaryMaximumSpellPower(battleStartSpellPower, supply)));
}
int reliquarySpellPower(const CBattleInfoCallback & battle, const CGHeroInstance & hero)
{
	const auto * state = battle.getBattle();
	if(!state) return 0;
	for(const auto side : {BattleSide::ATTACKER, BattleSide::DEFENDER})
	{
		if(state->getSideHero(side) != &hero) continue;
		if(!equipped(battle, &hero, FactionID::NECROPOLIS)) return 0;
		const auto & cart = state->getCartEffectState(side);
		return reliquarySpellPower(cart.reliquarySouls, cart.reliquaryBaseSpellPower, cartScaling(&hero));
	}
	return 0;
}
State battleStart(const CGHeroInstance * hero)
{
	State result;
	if(equipped(hero, FactionID::NECROPOLIS))
		result.reliquaryBaseSpellPower = std::max(0, hero->getPrimSkillLevel(PrimarySkill::SPELL_POWER));
	return result;
}
bool quiverShooter(const battle::Unit & unit)
{
	const auto key = creatureKey(unit);
	return key == "core:woodElf" || key == "core:grandElf";
}
bool capacitorShooter(const battle::Unit & unit)
{
	const auto key = creatureKey(unit);
	return key == "core:mage" || key == "core:archMage";
}
bool hellforgeShooter(const battle::Unit & unit)
{
	const auto key = creatureKey(unit);
	return key == "core:gog" || key == "core:magog";
}
bool obeliskShooter(const battle::Unit & unit)
{
	const auto key = creatureKey(unit);
	return key == "core:medusa" || key == "core:medusaQueen";
}
bool venomShooter(const battle::Unit & unit)
{
	const auto key = creatureKey(unit);
	return key == "core:lizardman" || key == "core:lizardWarrior";
}
bool obeliskRangedGaze(const CBattleInfoCallback & battle, const battle::Unit * unit)
{
	if(!unit || !obeliskShooter(*unit))
		return false;
	const auto * hero = commander(battle, unit);
	return equipped(battle, hero, FactionID::DUNGEON);
}
bool prismElemental(const battle::Unit & unit)
{
	const auto key = creatureKey(unit);
	for(const char * family : {"core:airElemental", "core:stormElemental", "core:earthElemental", "core:magmaElemental",
		"core:fireElemental", "core:energyElemental", "core:waterElemental", "core:iceElemental"})
		if(key == family)
			return true;
	return false;
}
int64_t suppressVulnerability(int64_t base, int64_t amplified, int suppressionBasisPoints)
{
	if(amplified <= base || suppressionBasisPoints <= 0)
		return amplified;
	return amplified - fraction(amplified - base, std::min(10000, suppressionBasisPoints));
}
int forceArrowChanceBasisPoints(int supply) { return linear(1000, 25, supply, 10000); }
int hellforgeBasisPoints(int value) { return linear(1500, 15, value, std::numeric_limits<int>::max()); }
int obeliskGazeChanceBasisPoints(int value) { return linear(2000, 20, value, 10000); }
int venomBasisPoints(int value) { return linear(500, 5, value, std::numeric_limits<int>::max()); }
int64_t fraction(int64_t amount, int basisPoints)
{
	if(amount <= 0 || basisPoints <= 0) return 0;
	const auto whole = amount / 10000;
	const auto tail = amount % 10000 * basisPoints / 10000;
	if(whole > (std::numeric_limits<int64_t>::max() - tail) / basisPoints)
		return std::numeric_limits<int64_t>::max();
	return whole * basisPoints + tail;
}
int rangedPenetration(const CBattleInfoCallback & battle, const BattleAttackInfo & attack)
{
	if(!attack.shooting || !attack.physicalDamage || attack.secondaryAttack
		|| !attack.attacker || !quiverShooter(*attack.attacker)
		|| !newHorizonsCombatSkills::isOrdinaryCreatureAttacker(attack.attacker))
		return 0;
	const auto * hero = commander(battle, attack.attacker);
	return equipped(battle, hero, FactionID::RAMPART) ? FORCE_ARROW_DEFENSE_IGNORE_BASIS_POINTS : 0;
}
}
