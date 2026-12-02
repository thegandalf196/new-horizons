/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "NewHorizonsBallistaPerks.h"
#include "BattleAttackInfo.h"
#include "CBattleInfoCallback.h"
#include "IBattleState.h"
#include "NewHorizonsWarcast.h"
#include "Unit.h"
#include "../mapObjects/CGHeroInstance.h"
#include "../spells/CSpellHandler.h"
#include <array>

namespace newHorizonsBallistaPerks
{
namespace
{
constexpr const char * BALLISTA_PERK_SKILL_ID = "new-horizons:warMachines";
constexpr std::array<const char *, 5> BALLISTA_PERK_IDS{
	"new-horizons:warMachines.spellMarkedQuarry",
	"new-horizons:warMachines.spellConduit",
	"new-horizons:warMachines.manaBolts",
	"new-horizons:warMachines.runicBolts",
	"new-horizons:warMachines.arcaneVolley",
};

BattleSide ballistaPerkHeroSide(const CBattleInfoCallback & battle, const CGHeroInstance * hero)
{
	if(!hero)
		return BattleSide::NONE;
	const auto side = battle.playerToSide(hero->getOwner());
	return side == BattleSide::ATTACKER || side == BattleSide::DEFENDER ? side : BattleSide::NONE;
}

int64_t ballistaPerkKilledBy(const battle::Unit & defender, int64_t amount)
{
	const auto integrity = defender.getPhantomIntegrity();
	if(integrity > 0)
		return amount >= integrity ? defender.getCount() : 0;
	const auto firstHealth = defender.getFirstHPleft();
	return amount < firstHealth ? 0 : std::min<int64_t>(defender.getCount(),
		1 + (amount - firstHealth) / std::max<uint32_t>(1, defender.getMaxHealth()));
}
}

bool hasPerk(const CGHeroInstance * hero, Perk perk)
{
	return hero && hero->hasActivePerk(BALLISTA_PERK_SKILL_ID, BALLISTA_PERK_IDS.at(static_cast<size_t>(perk)));
}

const CGHeroInstance * commander(const CBattleInfoCallback & battle, const battle::Unit * ballista)
{
	if(!battle.getBattle() || !ballista || !ballista->isBallista())
		return nullptr;
	const auto * hero = battle.battleGetOwnerHero(ballista);
	return hero && hero->getCapabilityRules()["rulesetVersion"].Integer() >= 3
		&& battle.battleGetActionController(ballista) == hero->getOwner() ? hero : nullptr;
}

int spellMarkedQuarryPercent(const CBattleInfoCallback & battle, const BattleAttackInfo & attack)
{
	if(!attack.shooting || !attack.attacker || !attack.defender || attack.secondaryAttack)
		return 100;
	const auto * hero = commander(battle, attack.attacker);
	return hasPerk(hero, Perk::SpellMarkedQuarry)
		&& battle.battleGetOwner(attack.defender) != hero->getOwner()
		&& newHorizonsWarcast::carriesOwnHostileSpell(*attack.defender, hero->getOwner())
		? SPELL_MARKED_QUARRY_PERCENT : 100;
}

int manaBoltsRecovery(const CGHeroInstance * hero)
{
	const auto siege = hero ? hero->getSiegeCapabilities() : std::nullopt;
	return 2 + std::max(0, siege ? siege->siegeRating : 0) / 20;
}

int32_t conduitCost(const CBattleInfoCallback & battle, const CGHeroInstance * caster, int32_t cost)
{
	const auto side = ballistaPerkHeroSide(battle, caster);
	if(side == BattleSide::NONE || cost <= 1 || !battle.getBattle()
		|| battle.getBattle()->getCartEffectState(side).conduitRound != battle.battleGetRound()
		|| battle.battleGetFightingHero(side) != caster)
		return cost;
	return std::max<int32_t>(1, cost - SPELL_CONDUIT_REDUCTION);
}

bool runicBolts(const CBattleInfoCallback & battle, const BattleAttackInfo & attack)
{
	return attack.runicBoltsPart == 0 && attack.shooting && attack.physicalDamage && attack.defender
		&& hasPerk(commander(battle, attack.attacker), Perk::RunicBolts);
}

DamageEstimation combineRunicHalves(const BattleAttackInfo & attack,
	const DamageEstimation & physical, const DamageEstimation & magical)
{
	DamageEstimation result = physical;
	result.damage.min = physical.damage.min + magical.damage.min;
	result.damage.max = physical.damage.max + magical.damage.max;
	if(attack.defender)
	{
		result.kills.min = ballistaPerkKilledBy(*attack.defender, result.damage.min);
		result.kills.max = ballistaPerkKilledBy(*attack.defender, result.damage.max);
	}
	return result;
}

const battle::Unit * arcaneVolleyBallista(const CBattleInfoCallback & battle,
	const CGHeroInstance & hero, const CSpell & spell, const battle::Unit * target)
{
	const auto side = ballistaPerkHeroSide(battle, &hero);
	if(side == BattleSide::NONE || !hasPerk(&hero, Perk::ArcaneVolley) || !spell.isDamage()
		|| !target || !target->alive() || !target->isValidTarget() || target->unitSide() == side
		|| battle.getBattle()->getCartEffectState(side).volleyRound == battle.battleGetRound())
		return nullptr;
	for(const auto * unit : battle.battleGetAllUnits(false))
		if(unit && unit->alive() && unit->isBallista() && unit->unitSide() == side && !unit->isFrozen()
			&& commander(battle, unit) == &hero)
			return unit;
	return nullptr;
}
}
