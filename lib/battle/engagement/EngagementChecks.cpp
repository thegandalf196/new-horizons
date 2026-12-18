/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "EngagementChecks.h"
#include "EngagementAfterHit.h"
#include "EngagementReactions.h"
#include "../NewHorizonsArchery.h"
#include "EngagementWalkParts.h"

#include "../CBattleInfoCallback.h"
#include "../CUnitState.h"
#include "../ConsecratedArms.h"
#include "../ConsecratedArmsCombat.h"
#include "../NewHorizonsAttackControllers.h"
#include "../UnshakableFaithWard.h"
#include "../resistance/ResistanceAttack.h"
#include "../NewHorizonsCombatSkills.h"
#include "../BattleAttackInfo.h"
#include "../IBattleState.h"
#include "../../mapObjects/CGHeroInstance.h"

VCMI_LIB_NAMESPACE_BEGIN

namespace battle::engagement
{
int blowCount(const CBattleInfoCallback & battle, const Unit & attacker, BattleSide side, bool ranged)
{
	int blows = attacker.getTotalAttacks(ranged);
	if(const auto * hero = battle.battleGetFightingHero(side))
		blows += hero->valOfBonuses(BonusType::HERO_GRANTS_ATTACKS, BonusSubtypeID(attacker.creatureId()));
	return blows;
}

int volleyShots(const CBattleInfoCallback & battle, const Unit & shooter)
{
	const int shots = blowCount(battle, shooter, battle.playerToSide(battle.battleGetActionController(&shooter)), true);
	const auto state = shooter.acquireState();
	return std::max(1, state->shots.isLimited() ? std::min(shots, state->shots.available()) : shots);
}

namespace checks
{
namespace
{
/// The causes a hex cannot change.
std::string pairUnsupported(const Unit & attacker)
{
	if(!newHorizonsCombatSkills::isOrdinaryCreatureAttacker(&attacker))
		return "not an ordinary creature attacker";
	if(attacker.hasBonusOfType(BonusType::SPELL_BEFORE_ATTACK))
		return "spell before attack";
	return {};
}

/// Whether Unshakable Faith may still turn away an affliction a blow leaves on `unit`: the
/// server drops the affliction from its packet (CreatureAbilityApplication), which the walk does not.
bool faithWards(const CBattleInfoCallback & battle, const Unit & unit)
{
	const auto prayer = consecratedArms::activePrayer(unit, consecratedArms::Prayer::STEADFAST_SOUL);
	if(!prayer || !prayer->policy.has(consecratedArms::Perk::UNSHAKABLE_FAITH))
		return false;
	return !resistance::rulesActive(battle.getBattle()->getMagicRules()) || unshakableFaithWard::spentMarkers(unit).empty();
}
}

cache::PairFacts pairFacts(const CBattleInfoCallback & battle, const Unit & attacker, const Unit & defender, bool ranged)
{
	return cache::pair(battle, attacker, defender, ranged, [&]
	{
		cache::PairFacts result;
		result.unsupported = pairUnsupported(attacker);
		if(result.unsupported.empty())
		{
			result.afterHit = afterHit::spells(battle, attacker, defender, ranged);
			result.unsupported = afterHit::unsupported(battle, result.afterHit, attacker, defender);
		}
		// Bloodlust after an Ogre's melee blow falls on one of its side's units at random.
		const auto bloodlust = [&battle](const Unit & striker, const Unit & struck)
		{
			return newHorizonsAttackControllers::captureStrike(battle, BattleAttackInfo(&striker, &struck, 0, false), 0).bloodlust;
		};
		if(result.unsupported.empty() && !ranged && (bloodlust(attacker, defender) || bloodlust(defender, attacker)))
			result.unsupported = "Bloodlust after an Ogre's melee blow";
		// A Consecrated Arms judgment deals magical damage after each blow (battleConsecratedArms::applyJudgment).
		if(result.unsupported.empty() && (consecratedArms::judgmentPotency(attacker).basisPoints
			|| consecratedArms::judgmentPotency(defender).basisPoints))
			result.unsupported = "a Consecrated Arms judgment";
		return result;
	});
}

std::string reactions(const CBattleInfoCallback & battle, Engagement & engagement)
{
	std::vector<uint32_t> struck{engagement.attacker, engagement.defender};
	const auto add = [&struck](uint32_t unit)
	{
		if(unit && std::ranges::find(struck, unit) == struck.end())
			struck.push_back(unit);
	};
	// Storm Herald's jumps and Cleave pick their victims among the enemies of the blow's actor.
	std::set<BattleSide> reached;
	for(const auto & blow : engagement.blows)
	{
		add(blow.actor);
		add(blow.victim);
		add(blow.ward);
		const auto * actor = battle.battleGetUnitByID(blow.actor);
		const auto * victim = battle.battleGetUnitByID(blow.victim);
		if(actor && victim && reactions::bulwarkReflection(battle, *actor, *victim, blow.ranged) > 0)
			engagement.coupled = true;
	}
	for(const auto & share : engagement.shares)
	{
		if(share.kind == ShareKind::AREA)
			add(share.victim);
		// makeAttack lets every stack a physical shot strikes answer with Counterfire; the walk
		// answers only for the target.
		const auto & blow = engagement.blows[share.ofBlow];
		const auto * shooter = blow.ranged ? battle.battleGetUnitByID(blow.actor) : nullptr;
		const auto * further = share.kind == ShareKind::AREA && share.victim != blow.victim
			? battle.battleGetUnitByID(share.victim) : nullptr;
		if(shooter && further && !shooter->hasBonusOfType(BonusType::SPELL_LIKE_ATTACK)
			&& newHorizonsArchery::canUseCounterfire(battle.battleGetOwnerHero(further), further)
			&& battle.battleCanShoot(further, shooter->getPosition()))
			return "Counterfire from a further target";
		const auto * actor = share.kind == ShareKind::JUMP || share.kind == ShareKind::CLEAVE
			? battle.battleGetUnitByID(engagement.blows[share.ofBlow].actor) : nullptr;
		if(actor)
			reached.insert(actor->unitSide() == BattleSide::ATTACKER ? BattleSide::DEFENDER : BattleSide::ATTACKER);
	}
	const auto * attacker = battle.battleGetUnitByID(engagement.attacker);
	for(const auto * unit : battle.battleGetUnitsIf([&reached](const Unit * unit)
		{
			return unit->alive() && reached.contains(unit->unitSide());
		}))
	{
		add(unit->unitId());
		if(attacker && reactions::bulwarkReflection(battle, *attacker, *unit, false) > 0)
			engagement.coupled = true;
	}
	for(const auto id : struck)
		if(const auto * unit = battle.battleGetUnitByID(id))
		{
			if(faithWards(battle, *unit))
				return "an Unshakable Faith ward on a struck unit";
			const auto facts = walking::engagementFacts(battle, *unit);
			if(!facts.unfollowed.empty())
				return facts.unfollowed;
			engagement.coupled = engagement.coupled || facts.reacts;
		}
	return {};
}

bool strikesFirst(const Unit & defender, bool ranged, bool feathered)
{
	static const auto melee = Selector::typeSubtype(BonusType::FIRST_STRIKE, BonusCustomSubtype::damageTypeAll)
		.Or(Selector::typeSubtype(BonusType::FIRST_STRIKE, BonusCustomSubtype::damageTypeMelee));
	static const auto shot = Selector::typeSubtype(BonusType::FIRST_STRIKE, BonusCustomSubtype::damageTypeAll)
		.Or(Selector::typeSubtype(BonusType::FIRST_STRIKE, BonusCustomSubtype::damageTypeRanged));
	return defender.hasBonus(ranged ? shot : melee) && !defender.hasBonusOfType(BonusType::NOT_ACTIVE) && !feathered;
}
}
}

VCMI_LIB_NAMESPACE_END
