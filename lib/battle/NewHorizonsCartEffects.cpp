/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "NewHorizonsCartEffects.h"
#include "NewHorizonsSupportEquipment.h"
#include "NewHorizonsCombatSkills.h"
#include "CBattleInfoCallback.h"
#include "BattleAttackInfo.h"
#include "Unit.h"
#include "IBattleState.h"
#include "../mapObjects/CGHeroInstance.h"
#include "../entities/artifact/CartStores.h"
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
Profile capture(const CGHeroInstance * hero, int round)
{
	return {activeFaction(hero), cartScaling(hero), round,
		newHorizonsQuartermaster::hasPerk(hero, newHorizonsQuartermaster::Perk::SupplyLine)};
}
UnitPassives passives(const Profile & profile)
{
	return {profile.faction == FactionID::CONFLUX ? std::min(9500, standing(profile.supplyLine, prismBasisPoints(profile.siege))) : 0,
		profile.faction == FactionID::STRONGHOLD && profile.round == 1
			? standing(profile.supplyLine, drumInitiative(profile.siege)) : 0};
}
UnitPassives passives(const CBattleInfoCallback & battle, const battle::Unit * target)
{
	if(!creature(target)) return {};
	const auto * hero = commander(battle, target);
	if(!hero) return {};
	return passives(capture(hero, battle.battleGetRound()));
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
	if(!quiverAvailable(battle.getBattle()->getCartEffectState(side), battle.battleGetRound(), supplyLine(hero)))
		return 0;
	return equipped(hero, FactionID::RAMPART) ? quiverLuck(cartScaling(hero)) : 0;
}
bool supplyLine(const CGHeroInstance * hero)
{
	return newHorizonsQuartermaster::hasPerk(hero, newHorizonsQuartermaster::Perk::SupplyLine);
}
int standing(bool enabled, int value)
{
	return enabled ? value + value / 4 : value;
}
bool quiverAvailable(const State & state, int round, bool secondShot)
{
	return state.quiverRound != round || (secondShot && state.supplyLineQuiverRound != round);
}
void consumeQuiver(State & state, int round)
{
	if(state.quiverRound == round)
		state.supplyLineQuiverRound = round;
	else
		state.quiverRound = round;
}
int cartScaling(const CGHeroInstance * hero)
{
	return newHorizonsQuartermaster::supplyRating(hero);
}
FactionID activeFaction(const CGHeroInstance * hero)
{
	return newHorizonsCartStores::hasCartStores(hero)
		? newHorizonsEquipment::manufacture(hero, ArtifactPosition::MACH2) : FactionID::NONE;
}
bool equipped(const CGHeroInstance * hero, FactionID faction)
{
	return faction != FactionID::NONE && activeFaction(hero) == faction;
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
int64_t wagonAddition(const CGHeroInstance * hero, int64_t base)
{
	return equipped(hero, FactionID::CASTLE) ? fraction(base, standing(supplyLine(hero), wagonBasisPoints(cartScaling(hero)))) : 0;
}
int rangedPenetration(const CBattleInfoCallback & battle, const BattleAttackInfo & attack)
{
	if(!attack.shooting || !attack.physicalDamage || attack.secondaryAttack
		|| !newHorizonsCombatSkills::isOrdinaryCreatureAttacker(attack.attacker))
		return 0;
	const auto * hero = commander(battle, attack.attacker);
	return equipped(hero, FactionID::DUNGEON) ? std::min(10000, standing(supplyLine(hero), obeliskBasisPoints(cartScaling(hero)))) : 0;
}
int magicalProtection(const CBattleInfoCallback & battle, const battle::Unit * target)
{
	if(!creature(target)) return 0;
	const auto * hero = commander(battle, target);
	return equipped(hero, FactionID::CONFLUX) ? std::min(9500, standing(supplyLine(hero), prismBasisPoints(cartScaling(hero)))) : 0;
}
}
