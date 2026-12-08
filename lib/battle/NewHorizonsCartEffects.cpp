/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "NewHorizonsCartEffects.h"
#include "NewHorizonsSupportEquipment.h"
#include "NewHorizonsCombatSkills.h"
#include "CBattleInfoCallback.h"
#include "BattleAttackInfo.h"
#include "Unit.h"
#include "IBattleState.h"
#include "SupportMachineMarkers.h"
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
bool creature(const battle::Unit * unit)
{
	return unit && unit->unitType() && !unit->isTurret()
		&& !unit->hasBonusOfType(BonusType::SIEGE_WEAPON)
		&& unit->unitSlot() != SlotID::COMMANDER_SLOT_PLACEHOLDER
		&& !unit->isClone() && unit->getPhantomInitialIntegrity() == 0;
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
UnitPassives passives(const Profile & profile)
{
	return {profile.faction == FactionID::CONFLUX ? std::min(9500, prismBasisPoints(profile.siege)) : 0,
		profile.faction == FactionID::STRONGHOLD && profile.round == 1 ? drumInitiative(profile.siege) : 0};
}
UnitPassives passives(const CBattleInfoCallback & battle, const battle::Unit * target)
{
	if(!creature(target)) return {};
	const auto * hero = commander(battle, target);
	if(!hero) return {};
	// The unit scan runs only for a hero with a faction Cart (a hot environment query).
	const bool standing = activeFaction(hero) != FactionID::NONE && !supportMachineMarkers::cartDestroyed(battle, target->unitSide());
	return passives(capture(hero, battle.battleGetRound(), standing));
}
int shotLuck(const CBattleInfoCallback & battle, const battle::Unit * source, bool shooting)
{
	if(battle.battleGetRound() < 1 || !shooting || !newHorizonsCombatSkills::isOrdinaryCreatureAttacker(source)
		|| !newHorizonsCombatSkills::isPhysicalAttackDamage(source, true, false)
		|| source->hasBonusOfType(BonusType::NO_LUCK) || source->hasBonusOfType(BonusType::MAX_LUCK))
		return 0;
	const auto side = battle.playerToSide(battle.battleGetActionController(source));
	if((side != BattleSide::ATTACKER && side != BattleSide::DEFENDER) || side != source->unitSide())
		return 0;
	const auto * hero = commander(battle, source);
	if(!quiverAvailable(battle.getBattle()->getCartEffectState(side), battle.battleGetRound()))
		return 0;
	return equipped(battle, hero, FactionID::RAMPART) ? quiverLuck(cartScaling(hero)) : 0;
}
bool quiverAvailable(const State & state, int round)
{
	return state.quiverRound != round;
}
void consumeQuiver(State & state, int round)
{
	state.quiverRound = round;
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
int wagonBasisPoints(int value) { return linear(1500, 25, value, std::numeric_limits<int>::max()); }
int quiverLuck(int value) { return 1 + std::max(0, value) / 60; }
int capacitorLimit(int value) { return static_cast<int>((300LL + int64_t{std::max(0, value)} * 5) / 100); }
int hellforgeBasisPoints(int value) { return linear(1000, 10, value, std::numeric_limits<int>::max()); }
int reliquaryBasisPoints(int value) { return linear(1500, 25, value, 10000); }
int obeliskBasisPoints(int value) { return linear(1500, 25, value, 10000); }
int drumInitiative(int value) { return 1 + std::max(0, value) / 60; }
int venomBasisPoints(int value) { return linear(500, 5, value, std::numeric_limits<int>::max()); }
int prismBasisPoints(int value) { return linear(1000, 10, value, 9500); }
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
		|| !newHorizonsCombatSkills::isOrdinaryCreatureAttacker(attack.attacker))
		return 0;
	const auto * hero = commander(battle, attack.attacker);
	return equipped(battle, hero, FactionID::DUNGEON) ? std::min(10000, obeliskBasisPoints(cartScaling(hero))) : 0;
}
int magicalProtection(const CBattleInfoCallback & battle, const battle::Unit * target)
{
	if(!creature(target)) return 0;
	const auto * hero = commander(battle, target);
	return equipped(battle, hero, FactionID::CONFLUX) ? std::min(9500, prismBasisPoints(cartScaling(hero))) : 0;
}
}
