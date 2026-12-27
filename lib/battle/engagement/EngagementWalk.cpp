/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "Engagement.h"
#include "EngagementAfterHit.h"
#include "EngagementCache.h"
#include "EngagementReactions.h"
#include "EngagementUnit.h"
#include "EngagementWalkParts.h"

#include "../CBattleInfoCallback.h"
#include "../AttackForecastScope.h"
#include "../CObstacleInstance.h"
#include "../CUnitState.h"
#include "../DoubleDamageChance.h"
#include "../ConsecratedArms.h"
#include "../IBattleState.h"
#include "../NewHorizonsArmorer.h"
#include "../NewHorizonsCombatSkills.h"
#include "../NewHorizonsFrozen.h"
#include "../NewHorizonsOffense.h"
#include "../NewHorizonsParalyzingGaze.h"
#include "../PassiveDivineMandate.h"
#include "../StrikeAftermath.h"
#include "../UnshakableFaithWard.h"
#include "../resistance/ResistanceAttack.h"
#include "../../mapObjects/CGHeroInstance.h"

VCMI_LIB_NAMESPACE_BEGIN

namespace battle::engagement::walking
{
bool engagementHigh(Roll roll, bool attackersBlow)
{
	switch(roll)
	{
		case Roll::BOTH_LOW:
			return false;
		case Roll::BOTH_HIGH:
			return true;
		default:
			return (roll == Roll::HIGH) == attackersBlow;
	}
}

std::optional<bool> engagementFavoured(Roll roll, bool chances, bool attackersBlow)
{
	return chances && roll != Roll::MID ? std::optional(engagementHigh(roll, attackersBlow)) : std::nullopt;
}

int64_t engagementPick(const DamageRange & range, Roll roll, bool attackersBlow)
{
	if(roll == Roll::MID)
		return std::midpoint(range.min, range.max);
	return engagementHigh(roll, attackersBlow) ? range.max : range.min;
}

/// The server's conditions for a blow, judged on the units as they are at that moment.
bool engagementGateHolds(const CBattleInfoCallback & battle, const Blow & blow, const CUnitState & actor,
	const CUnitState & victim, int64_t previousDamage, bool answersLost, int64_t killed)
{
	if(!actor.alive() || !victim.alive() || (blow.ranged && !actor.shots.canUse()) || killed < blow.kills)
		return false;
	switch(blow.gate)
	{
		case BlowGate::ALSO_RETALIATION_LEFT:
			return actor.ableToRetaliate() && !answersLost;
		case BlowGate::COUNTERFIRE_UNSPENT:
			return previousDamage > 0 && actor.archeryCounterfireRound != battle.battleGetRound();
		default:
			return true;
	}
}

std::optional<size_t> engagementSideIndex(BattleSide side)
{
	if(side == BattleSide::ATTACKER || side == BattleSide::DEFENDER)
		return static_cast<size_t>(side);
	return std::nullopt;
}

/// The chance flags the server rolls for a blow (rollAttackFlags), set to the outcome
/// `favoured` asks for: the best for the blow's side, the worst, or (empty) only what
/// is certain.
void engagementChances(const CBattleInfoCallback & battle, const Blow & blow, const CUnitState & actor,
	const CUnitState & victim, std::optional<bool> favoured, EngagementFortune & fortune, BattleAttackInfo & info)
{
	const auto controller = engagementSideIndex(battle.playerToSide(battle.battleGetActionController(&actor)));
	const bool certainLuck = controller && fortune.perfectFortune[*controller]
		&& battle.battleCanUsePerfectFortune(&actor, &victim, blow.ranged);
	if(certainLuck)
		fortune.perfectFortune[*controller] = false;
	const auto ownerSide = battle.playerToSide(battle.battleGetOwner(&actor));
	const auto owner = engagementSideIndex(ownerSide);
	const bool physical = newHorizonsCombatSkills::isPhysicalCreatureLuckAttack(&actor,
		newHorizonsCombatSkills::isPhysicalAttackDamage(&actor, blow.ranged));
	LuckStrikesSpent spentLuck;
	if(owner)
	{
		spentLuck.sideStruck = fortune.strikes[*owner].sideStruck;
		spentLuck.unitLucky = fortune.strikes[*owner].unitLucky;
	}
	if(controller)
		spentLuck.sidePhysicalStruck = fortune.strikes[*controller].sidePhysicalStruck;
	// Only a chance walk needs the Luck value; the middle walk strikes what is certain.
	const int luck = favoured ? battle.battleGetAttackLuck(&actor, &victim, blow.ranged, true, spentLuck) : 0;
	const int deathBlowChance = doubleDamageChance(actor, blow.ranged);
	const auto * hero = battle.battleGetFightingHero(actor.unitSide());
	const int doubleChance = hero ? hero->valOfBonuses(BonusType::BONUS_DAMAGE_CHANCE, BonusSubtypeID(actor.creatureId())) : 0;
	const bool best = favoured.value_or(false);
	info.luckyStrike = certainLuck || (best && luck > 0);
	info.deathBlow = deathBlowChance >= 100 || (best && deathBlowChance > 0);
	info.doubleDamage = doubleChance >= 100 || (best && doubleChance > 0);
	if(owner)
	{
		fortune.strikes[*owner].sideStruck = true;
		fortune.strikes[*owner].unitLucky = fortune.strikes[*owner].unitLucky || info.luckyStrike;
	}
	if(controller)
		fortune.strikes[*controller].sidePhysicalStruck = fortune.strikes[*controller].sidePhysicalStruck || physical;
	if(certainLuck || !favoured || *favoured || luck >= 0)
		return;
	// Nature's Providence or Second Chance ignores this side's next unlucky strike.
	if(owner && !fortune.negativeLuckIgnored[*owner]
		&& battle.getBattle()->getSylvanLuckState(ownerSide).canIgnoreNegativeLuck(physical))
		fortune.negativeLuckIgnored[*owner] = true;
	else
		info.unluckyStrike = true;
}

/// The effects the server removes once a blow has landed.
void engagementEndEffects(const Blow & blow, WalkedUnit & actor, WalkedUnit & victim, bool shatter, bool hurt)
{
	static const CSelector untilBeingAttacked(Bonus::UntilBeingAttacked);
	static const CSelector untilAttack(Bonus::UntilAttack);
	static const CSelector untilOwnAttack(Bonus::UntilOwnAttack);
	static const CSelector frozenMarker(newHorizonsFrozen::isMarker);
	if(hurt)
		victim.end(untilBeingAttacked);
	actor.end(untilAttack);
	if(blow.role == BlowRole::PRIMARY)
		actor.end(untilOwnAttack);
	if(shatter)
		victim.end(frozenMarker);
}

/// performRelentlessBarrage: it starts after shots that killed, while the shooter can act,
/// and the first repeat the shooter cannot make ends it.
bool engagementBarrageGoesOn(const Blow & blow, const CUnitState & actor, const CUnitState & victim, bool attackersBlow,
	EngagementSpent & spent)
{
	const auto & shooter = attackersBlow ? actor : victim;
	const auto & target = attackersBlow ? victim : actor;
	const bool able = shooter.alive() && target.alive() && shooter.canMove() && shooter.canShoot() && !spent.ended;
	if(!spent.barrage)
		spent.barrage = spent.shotKills > 0 && able;
	if(*spent.barrage && attackersBlow && !able)
		spent.barrage = false;
	return *spent.barrage;
}

/// Armorer Defiant lets `unit` answer despite No Quarter or a Paralyzing Gaze token, once a
/// round for its side: true when it does so now.
bool engagementDefiant(const CBattleInfoCallback & battle, const Unit & unit, bool usable, EngagementSpent & spent)
{
	const auto side = engagementSideIndex(battle.playerToSide(battle.battleGetActionController(&unit)));
	if(!usable || !side || spent.defiant[*side])
		return false;
	spent.defiant[*side] = true;
	return true;
}

/// Whether the server makes `blow` now: its gate, and what the blows before it left.
bool engagementAdmits(const CBattleInfoCallback & battle, const Blow & blow, WalkedUnit & actorUnit,
	WalkedUnit & victimUnit, bool attackersBlow, EngagementSpent & spent, int64_t killed)
{
	auto & actor = actorUnit.state();
	const auto & victim = victimUnit.state();
	// A stack Frozen when struck does not answer in melee, though Shatter thaws it.
	const bool deniedByFrost = std::exchange(spent.provokerFrozen, false) && blow.role == BlowRole::RETALIATION;
	if(deniedByFrost || !engagementGateHolds(battle, blow, actor, victim, std::exchange(spent.previousDamage, 0),
		spent.answersLost[attackersBlow ? 0 : 1], killed))
		return false;
	// An effect a blow left: a Frozen stack makes no blow, a paralysed one no melee blow of its own.
	if(actorUnit.changed() && (newHorizonsFrozen::isFrozen(actor)
		|| (blow.role == BlowRole::PRIMARY && !blow.ranged && actor.hasBonusOfType(BonusType::NOT_ACTIVE))))
		return false;
	if(blow.barrage && !engagementBarrageGoesOn(blow, actor, victim, attackersBlow, spent))
		return false;
	// A Paralyzing Gaze token takes the stack's next answer and the retaliation it would spend.
	auto & gaze = spent.gaze[attackersBlow ? 0 : 1];
	const bool answer = blow.role == BlowRole::RETALIATION || blow.role == BlowRole::FIRST_STRIKE
		|| blow.role == BlowRole::RANGED_RETALIATION;
	if(!answer || !gaze || !actor.ableToRetaliate())
		return true;
	static const CSelector token([](const Bonus * bonus) { return bonus && newHorizonsParalyzingGaze::isMarker(*bonus); });
	const bool defiant = engagementDefiant(battle, actor, battle.battleCanUseGazeDefiant(&victim, &actor, blow.ranged), spent);
	gaze = false;
	actorUnit.remove(token);
	if(defiant)
		return true;
	actorUnit.state().counterAttacks.use();
	return false;
}

/// Plays the after-hit rolls of a blow that landed; those `spent.landing` marks land.
/// What a landed spell's own damage takes counts for the side whose blow it followed, and its
/// kills pay Vicarious Redemption as each cast completes.
void engagementAfterHit(const CBattleInfoCallback & battle, EngagementParty & party, const Blow & blow, const BattleAttackInfo & info,
	WalkedUnit & actorUnit, WalkedUnit & victimUnit, bool frozenBeforeHit, bool attackersBlow, EngagementSpent & spent,
	Outcome & outcome)
{
	const auto & engagement = party.engagement;
	// A walk that rolls no chance lands only what is certain.
	const bool pair = victimUnit.state().unitId() == (attackersBlow ? engagement.defender : engagement.attacker);
	if(!spent.landing && pair && std::ranges::none_of(engagement.afterHit[attackersBlow ? 0 : 1], &AfterHitSpell::certain)
		&& newHorizonsFrozen::chancePercent(battle.getBattle()->getMagicRules()) < 100)
		return;
	const auto rolls = afterHit::rolls(battle, engagement, blow, info, actorUnit.state(), victimUnit.state(), frozenBeforeHit);
	const auto countBefore = victimUnit.state().getCount();
	const auto healthBefore = victimUnit.state().getAvailableHealth();
	for(const auto & roll : rolls)
	{
		// attackCasting stops once the victim is dead; a whole chance lands in every walk.
		if(!victimUnit.state().alive())
			break;
		if(!roll.certain)
		{
			if(!spent.landing)
				continue;
			const bool lands = outcome.rolls < 32 && (*spent.landing >> outcome.rolls & 1) != 0;
			++outcome.rolls;
			if(!lands)
				continue;
			outcome.landed.push_back(afterHit::name(roll));
		}
		const auto alive = victimUnit.state().getCount();
		afterHit::land(battle, roll, actorUnit.state(), victimUnit);
		if(const auto killed = alive - victimUnit.state().getCount(); killed > 0)
			engagementRedemption(battle, party, {{victimUnit.state().unitId(), killed}});
	}
	walkRecord(engagement, outcome, victimUnit.state().unitId(), attackersBlow,
		healthBefore - victimUnit.state().getAvailableHealth(), countBefore - victimUnit.state().getCount());
	if(!victimUnit.state().alive() && walkRises(victimUnit.state()))
		spent.rose = true;
}

/// Whether `unit` answers in this engagement: what its blow leaves it uses up only an answer.
bool engagementAnswering(const Engagement & engagement, uint32_t unit)
{
	return std::ranges::any_of(engagement.blows, [unit](const Blow & blow) { return blow.actor == unit; });
}

BlowOutcome engagementStrike(const CBattleInfoCallback & battle, EngagementParty & party, const Blow & blow, int index,
	WalkedUnit & actorUnit, WalkedUnit & victimUnit, Roll roll, bool chances, EngagementSpent & spent, Outcome & outcome)
{
	const auto & engagement = party.engagement;
	const bool attackersBlow = blow.actor == engagement.attacker;
	auto & actor = actorUnit.state();
	auto & victim = victimUnit.state();
	if(blow.role == BlowRole::COUNTERFIRE)
		actor.archeryCounterfireRound = battle.battleGetRound();
	// The two units as this blow meets them.
	if(spent.observer)
		(*spent.observer)(party.attacker.state(), party.defender.state(),
			[&party](uint32_t unit) { return party.walked(unit); });
	auto info = blowInfo(blow, actor, victim);
	engagementChances(battle, blow, actor, victim, engagementFavoured(roll, chances, attackersBlow), spent.fortune, info);
	// Storm Herald's shot and its jumps share one base roll.
	if(index >= 0 && std::ranges::any_of(engagement.shares, [index](const Share & share)
		{
			return share.kind == ShareKind::JUMP && share.ofBlow == index;
		}))
		info.sampledBaseDamage = engagementPick(battle.battleAttackBaseDamageRange(info), roll, attackersBlow);
	// Relentless Assault adds to the attacker's own blows on the unit they struck first.
	if(attackersBlow && blow.role == BlowRole::PRIMARY && victim.unitId() == engagement.relentlessTarget)
		info.relentlessAssaultDamagePercent = engagement.relentlessPercent;
	spent.targets.clear();
	spent.vow.clear();
	spent.reactions.clear();
	spent.destroyed.clear();
	spent.reprisals.clear();
	if(engagement.coupled)
		engagementCollect(battle, actor, CombatEventType::AFTER_ATTACK, victim.unitId(), spent.reactions);
	const auto temporaryBefore = victim.getHealth().getTemporaryHitPoints();
	const auto watch = walkWatchBefore(engagement, blow, actor, spent, outcome);
	auto [result, consumed, stand] = engagementHit(battle, engagement, blow, info, victimUnit, roll, attackersBlow, spent);
	if(spent.onPrimaryHit)
		spent.onPrimaryHit(actor, blow);
	spent.struck = {info.luckyStrike, info.unluckyStrike, info.deathBlow, info.doubleDamage, info.sampledBaseDamage,
		info.relentlessAssaultDamagePercent};
	spent.previousDamage = result.damage;
	if(attackersBlow)
		spent.shotKills += result.kills;
	spent.provokerFrozen = consumed.frozen;
	// The packet's further hits, struck with the actor as it was for its own (after Charge consumption).
	if(index >= 0)
		engagementShares(battle, party, blow, index, roll, spent, outcome);
	walkWatchHit(battle, watch, blow, actor, victim, spent, outcome);
	engagementAftermath(battle, party, blow, info, actorUnit, victimUnit, temporaryBefore, spent, outcome);
	// An effect added or ended gives a unit a copy of its own: from here on, read each unit afresh.
	const bool answering = engagementAnswering(engagement, victimUnit.state().unitId());
	if(answering && result.damage > 0
		&& newHorizonsParalyzingGaze::qualifiesAttack(battle, &actorUnit.state(), &victimUnit.state(), blow.ranged,
			info.physicalDamage, false)
		&& !std::exchange(spent.gaze[attackersBlow ? 1 : 0], true))
		victimUnit.add(newHorizonsParalyzingGaze::marker());
	// Counterfire and the pre-emptive strikes are reactions: they spend no retaliation.
	const bool retaliation = blow.role == BlowRole::RETALIATION || blow.role == BlowRole::FIRST_STRIKE
		|| blow.role == BlowRole::RANGED_RETALIATION;
	actorUnit.state().afterAttack(blow.ranged, retaliation,
		newHorizonsCombatSkills::isPhysicalAttackDamage(&actorUnit.state(), blow.ranged));
	engagementFocusPaid(blow, actorUnit);
	engagementEndEffects(blow, actorUnit, victimUnit, consumed.shatter, result.damage > 0);
	// Cleave's blow casts no spell after the attack.
	if(blow.cleavePercent == 0)
		engagementAfterHit(battle, party, blow, info, actorUnit, victimUnit, consumed.frozen, attackersBlow, spent, outcome);
	if(!spent.reactions.empty())
	{
		engagementReact(battle, party, std::exchange(spent.reactions, {}), spent.targets, blow.ranged, roll, chances, outcome);
		if(!actorUnit.state().alive() && walkRises(actorUnit.state()))
			outcome.rose = true;
		if(!victimUnit.state().alive() && walkRises(victimUnit.state()))
			spent.rose = true;
	}
	walkWatchAfter(watch, actorUnit.state(), spent, outcome);
	// Last Stand on the attacker, after an answer, ends its activation: no blow follows.
	spent.ended = spent.ended || (stand && !attackersBlow);
	return result;
}

/// The unit a blow strikes: Protect's protector, or the ward once the protector is gone.
WalkedUnit * engagementVictim(EngagementParty & party, Blow & blow)
{
	auto * victim = party.get(blow.victim);
	if(!blow.ward || (victim && victim->state().alive()))
		return victim;
	blow.victim = std::exchange(blow.ward, 0);
	return party.get(blow.victim);
}

/// What doAttackAction asks last before an answer: the side's Armorer Defiant for one the
/// attacker's block would deny, then the attacker's Fearless Advance, a chance roll.
bool engagementAnswers(const CBattleInfoCallback & battle, const Blow & blow, const CUnitState & actor,
	EngagementSpent & spent, Outcome & outcome)
{
	if(blow.defiant && !engagementDefiant(battle, actor, true, spent))
		return false;
	if(!blow.fearless || !spent.landing)
		return true;
	const bool prevented = outcome.rolls < 32 && (*spent.landing >> outcome.rolls & 1) != 0;
	++outcome.rolls;
	if(prevented)
		outcome.landed.emplace_back("Fearless Advance");
	return !prevented;
}

bool engagementPreempts(const CBattleInfoCallback & battle, EngagementParty & party, const EngagementPreempts & preempts,
	Roll roll, bool chances, EngagementSpent & spent, Outcome & outcome)
{
	const auto & engagement = party.engagement;
	for(auto [index, blow] : preempts)
	{
		const bool attackersBlow = blow.actor == engagement.attacker;
		auto * actorUnit = party.get(blow.actor);
		auto * victimUnit = engagementVictim(party, blow);
		if(!actorUnit || !victimUnit)
			continue;
		auto & actor = actorUnit->state();
		const auto & victim = victimUnit->state();
		const bool unspent = blow.preempt != Preempt::BATTLECRAFT || reactions::battlecraftPreemptive(battle, victim, actor) > 0;
		if(!unspent || !actor.alive() || !victim.alive() || newHorizonsFrozen::isFrozen(actor))
			continue;
		if(blow.preempt == Preempt::BATTLECRAFT)
			actor.battlecraftPreemptiveStrikeRound = battle.battleGetRound();
		auto result = engagementStrike(battle, party, blow, index, *actorUnit, *victimUnit, roll, chances, spent, outcome);
		walkRecord(engagement, outcome, blow.victim, attackersBlow, result.damage, result.kills);
		outcome.blows.push_back(std::move(result));
		if(!victimUnit->state().alive() || !actor.alive() || spent.ended)
			return false;
		// The strike may have petrified the stack about to blow, or taken its answer.
		if(!reactions::stillStrikes(victimUnit->state(), attackersBlow) || (attackersBlow && spent.answersLost[1]))
			return false;
	}
	return true;
}

cache::UnitFacts engagementFacts(const CBattleInfoCallback & battle, const Unit & unit)
{
	return cache::unit(battle, unit, [&battle, &unit]
	{
		static const CSelector meleeAreaSelector = Selector::type()(BonusType::ATTACKS_ALL_ADJACENT)
			.Or(Selector::type()(BonusType::MULTIHEX_UNIT_ATTACK))
			.Or(Selector::type()(BonusType::MULTIHEX_ENEMY_ATTACK))
			.Or(Selector::type()(BonusType::MULTIHEX_ANIMATION))
			.Or(Selector::type()(BonusType::THREE_HEADED_ATTACK))
			.Or(Selector::type()(BonusType::WIDE_BREATH))
			.Or(Selector::type()(BonusType::TWO_HEX_ATTACK_BREATH))
			.Or(Selector::type()(BonusType::PRISM_HEX_ATTACK_BREATH));
		static const CSelector rangedAreaSelector = Selector::type()(BonusType::SHOOTS_ALL_ADJACENT)
			.Or(Selector::type()(BonusType::SPELL_LIKE_ATTACK));
		auto reactions = events::survey(battle, unit);
		cache::UnitFacts facts;
		facts.endable = WalkedUnit::holdsEndable(unit);
		facts.gaze = newHorizonsParalyzingGaze::pending(unit).has_value();
		facts.reacts = reactions.followed;
		facts.unfollowed = std::move(reactions.unfollowed);
		facts.hasMeleeArea = unit.hasBonus(meleeAreaSelector);
		facts.hasRangedArea = unit.hasBonus(rangedAreaSelector);
		const auto prayer = consecratedArms::activePrayer(unit, consecratedArms::Prayer::STEADFAST_SOUL);
		facts.faithWards = prayer && prayer->policy.has(consecratedArms::Perk::UNSHAKABLE_FAITH)
			&& (!resistance::rulesActive(battle.getBattle()->getMagicRules()) || unshakableFaithWard::spentMarkers(unit).empty());
		facts.divineFury = newHorizonsPassiveDivineMandate::activeOrderRiders(battle, &unit).fury;
		facts.returnsAfterStrike = unit.hasBonusOfType(BonusType::RETURN_AFTER_STRIKE);
		facts.pendingDreadCavalry = battle.battleHasPendingDreadCavalry(&unit);
		for(const auto & obstacle : battle.getAllAffectedObstaclesByStack(&unit, {}))
		{
			if(!obstacle || !obstacle->triggersEffects() || !obstacle->getTrigger().hasValue())
				continue;
			if(const auto * spell = dynamic_cast<const SpellCreatedObstacle *>(obstacle.get());
				spell && spell->ID == SpellID::QUICKSAND)
				continue;
			facts.stationaryTrigger = true;
			break;
		}
		return facts;
	});
}
}

namespace battle::engagement
{
namespace
{
/// Per-walk view of Hero Orders so Charge consumption on the first primary melee hit is visible
/// to that blow's area shares and to later blows without touching the live battle.
class WalkOrderView final : public CBattleInfoCallback
{
	const CBattleInfoCallback & source;
	std::array<std::shared_ptr<std::vector<HeroOrderState>>, 2> orders;

	std::shared_ptr<std::vector<HeroOrderState>> & slot(BattleSide side)
	{
		return orders[side == BattleSide::DEFENDER ? 1 : 0];
	}
	const std::shared_ptr<std::vector<HeroOrderState>> & slot(BattleSide side) const
	{
		return orders[side == BattleSide::DEFENDER ? 1 : 0];
	}

public:
	WalkOrderView(const CBattleInfoCallback & source, std::array<bool, 2> hasCharge) : source(source)
	{
		for(const auto side : {BattleSide::ATTACKER, BattleSide::DEFENDER})
		{
			const size_t idx = side == BattleSide::DEFENDER ? 1 : 0;
			if(!hasCharge[idx])
				continue;
			auto held = source.battleGetHeroOrderStates(side);
			if(std::ranges::any_of(held, [](const HeroOrderState & order) { return order.command == HeroCommand::CHARGE; }))
				slot(side) = std::make_shared<std::vector<HeroOrderState>>(std::move(held));
		}
	}

	bool active() const { return orders[0] || orders[1]; }

	void consumeCharge(const Unit & actor, const Blow & blow)
	{
		const auto side = source.playerToSide(source.battleGetOwner(&actor));
		if(side != BattleSide::ATTACKER && side != BattleSide::DEFENDER)
			return;
		auto & held = slot(side);
		if(!held)
			return;
		const bool counter = blow.role == BlowRole::RETALIATION || blow.role == BlowRole::FIRST_STRIKE
			|| blow.role == BlowRole::RANGED_RETALIATION || blow.role == BlowRole::COUNTERFIRE
			|| blow.role == BlowRole::OVERWATCH || blow.role == BlowRole::PREEMPTIVE;
		if(!strikeAftermath::chargeConsumedByBlow(actor, blow.travel, blow.ranged, counter))
			return;
		auto copy = std::make_shared<std::vector<HeroOrderState>>(*held);
		if(strikeAftermath::consumeCharge(actor, blow.travel, blow.ranged, counter, *copy))
			held = std::move(copy);
	}

	const IBattleInfo * getBattle() const override { return source.getBattle(); }
	std::optional<PlayerColor> getPlayerID() const override { return source.getPlayerID(); }
	VisibleHeroPolicy battleGetVisibleHeroPolicy(BattleSide side) const override { return source.battleGetVisibleHeroPolicy(side); }
	const nativeDamage::PreparedUnit * preparedUnitDamageFacts(const Unit & u, bool s) const override
	{
		return source.preparedUnitDamageFacts(u, s);
	}
	std::shared_ptr<const std::vector<HeroOrderState>> preparedHeroOrderStates(BattleSide side) const override
	{
		if((side == BattleSide::ATTACKER || side == BattleSide::DEFENDER) && slot(side))
			return slot(side);
		return source.preparedHeroOrderStates(side);
	}
	std::vector<HeroOrderState> battleGetHeroOrderStates(BattleSide side) const override
	{
		if((side == BattleSide::ATTACKER || side == BattleSide::DEFENDER) && slot(side))
			return *slot(side);
		return source.battleGetHeroOrderStates(side);
	}
	std::optional<HeroOrderState> battleGetHeroOrderState(BattleSide side, HeroCommand command) const override
	{
		if((side == BattleSide::ATTACKER || side == BattleSide::DEFENDER) && slot(side))
		{
			const auto found = std::ranges::find(*slot(side), command, &HeroOrderState::command);
			return found == slot(side)->end() ? std::nullopt : std::optional(*found);
		}
		return source.battleGetHeroOrderState(side, command);
	}
	std::optional<HeroOrderState> battleGetHeroOrderState(BattleSide side) const override
	{
		if((side == BattleSide::ATTACKER || side == BattleSide::DEFENDER) && slot(side))
			return slot(side)->empty() ? std::nullopt : std::optional(slot(side)->back());
		return source.battleGetHeroOrderState(side);
	}
};

/// Count active health-fraction rules currently tripped on `firstVictim` (and on `attacker` when
/// coupled), monotone non-decreasing in first-blow damage (including when the unit dies).
int walkHealthFlips(const CBattleInfoCallback & battle, const Engagement & engagement,
	const CUnitState & attacker, const CUnitState & firstVictim)
{
	int flips = 0;
	const auto aSide = battle.playerToSide(battle.battleGetOwner(&attacker));
	const auto dSide = battle.playerToSide(battle.battleGetOwner(&firstVictim));
	const auto * aHero = aSide == BattleSide::ATTACKER || aSide == BattleSide::DEFENDER ? battle.battleGetFightingHero(aSide) : nullptr;
	const auto * dHero = dSide == BattleSide::ATTACKER || dSide == BattleSide::DEFENDER ? battle.battleGetFightingHero(dSide) : nullptr;
	const auto halfOf = [](int64_t maximum) { return maximum / 2 + maximum % 2; };
	const auto countOn = [&](const CUnitState & target, BattleSide targetSide, const CGHeroInstance * oppHero, BattleSide oppSide)
	{
		const int64_t hp = target.getAvailableHealth();
		const int64_t maxHp = getMaximumHealth(target);
		const bool dead = hp <= 0;
		if(maxHp > 0)
		{
			if(oppHero && oppHero->hasActivePerk(newHorizonsOffense::SKILL, newHorizonsOffense::NO_QUARTER)
				&& (dead || newHorizonsOffense::belowNoQuarterThreshold(hp, maxHp)))
				++flips;
			if((oppSide == BattleSide::ATTACKER || oppSide == BattleSide::DEFENDER)
				&& battle.getBattle()->getBloodrageLowHealthIncrement(oppSide) > 0 && (dead || hp < halfOf(maxHp)))
				++flips;
			if((targetSide == BattleSide::ATTACKER || targetSide == BattleSide::DEFENDER)
				&& battle.getBattle()->getBloodragePainIncrement(targetSide) > 0
				&& (dead || target.personalBloodrageIncrement > 0))
				++flips;
		}
		if(oppHero && oppHero->hasActivePerk(newHorizonsHeroes::BuiltinCombatPerk::Executioner)
			&& (dead || hp * 100 < target.getTotalHealth() * 40))
			++flips;
		if(dead || target.veteranCohesionEarned)
			++flips;
	};
	countOn(firstVictim, dSide, aHero, aSide);
	if(engagement.coupled)
		countOn(attacker, aSide, dHero, dSide);
	return flips;
}
}

Outcome walk(const CBattleInfoCallback & battle, const Engagement & engagement, const Unit & attacker,
	const Unit & defender, Roll roll, bool chances, std::optional<uint32_t> landing, const BlowObserver * observer,
	std::optional<int64_t> firstStruck, bool firstOnly)
{
	const AttackForecastScope forecastScope;
	using namespace walking;

	const auto bf = cache::battle(battle);
	WalkOrderView orderView(battle, bf.hasCharge);
	const CBattleInfoCallback & view = orderView.active() ? static_cast<const CBattleInfoCallback &>(orderView) : battle;

	const auto attackerFacts = engagementFacts(battle, attacker);
	const auto defenderFacts = engagementFacts(battle, defender);
	Outcome outcome;
	WalkedUnit walkedAttacker(attacker, attackerFacts.endable);
	WalkedUnit walkedDefender(defender, defenderFacts.endable);
	EngagementParty party(battle, engagement, walkedAttacker, walkedDefender);
	EngagementSpent spent;
	spent.landing = landing;
	spent.observer = observer;
	spent.firstStruck = firstStruck;
	spent.firstOnly = firstOnly;
	if(orderView.active())
		spent.onPrimaryHit = [&orderView](const Unit & actor, const Blow & blow) { orderView.consumeCharge(actor, blow); };
	// The attacker's action has started, as StartAction leaves it.
	if(!view.battleTacticDist())
		strikeAftermath::startAction(walkedAttacker.state());
	spent.gaze = {attackerFacts.gaze, defenderFacts.gaze};
	// The observer sees the units once more when the walk is over.
	const auto over = [&party, &spent]
	{
		if(spent.observer)
			(*spent.observer)(party.attacker.state(), party.defender.state(),
				[&party](uint32_t unit) { return party.walked(unit); });
	};
	if(!engagementPath(view, engagement, party, roll, chances, spent, outcome))
	{
		outcome.rose = outcome.rose || spent.rose;
		over();
		return outcome;
	}
	EngagementPreempts preempting; ///< the pre-emptive strikes waiting for the blow they answer
	for(int index = 0; index < static_cast<int>(engagement.blows.size()); ++index)
	{
		auto blow = engagement.blows[index];
		if(blow.role == BlowRole::OVERWATCH)
			continue;
		if(blow.role == BlowRole::PREEMPTIVE)
		{
			preempting.emplace_back(index, blow);
			continue;
		}
		auto preempts = std::exchange(preempting, {});
		if(blow.role == BlowRole::PRIMARY)
			spent.blowCame = false;
		else if(blow.role == BlowRole::RETALIATION && !spent.blowCame)
			continue; // nothing came that it could answer
		const bool attackersBlow = blow.actor == engagement.attacker;
		auto * actorUnit = party.get(blow.actor);
		const auto ward = blow.ward;
		auto * victimUnit = engagementVictim(party, blow);
		// The server raises such a unit with the hit that kills it: the blows after it differ, and
		// the walk goes on only to keep what it has always given a consumer that asks no forecast.
		// A risen stack's retaliations are spent, so an answer it would make is no blow either way.
		outcome.rose = outcome.rose || spent.rose || engagementRisen(engagement, index, blow, actorUnit, victimUnit, party);
		// Last Stand on the attacker ends its own blows; an answer already provoked still comes.
		if((spent.ended && attackersBlow) || !actorUnit || !victimUnit
			|| !engagementAdmits(view, blow, *actorUnit, *victimUnit, attackersBlow, spent, outcome.killed)
			|| !engagementAnswers(view, blow, actorUnit->state(), spent, outcome))
			continue;
		// Once the protector is gone, the blow is the ward's to answer; a unit Last Stand saved
		// Defends now, and its pre-emptive strikes are judged as the server judges them again.
		if((ward && blow.victim == ward) || (attackersBlow && vstd::contains(spent.stood, blow.victim)))
		{
			preempts.clear();
			for(const auto & preempt : reactions::preempts(view, actorUnit->state(), victimUnit->state(), blow))
				preempts.emplace_back(-1, preempt);
		}
		if(!engagementPreempts(view, party, preempts, roll, chances, spent, outcome)
			|| !actorUnit->state().alive() || !victimUnit->state().alive() || (spent.ended && attackersBlow))
		{
			outcome.rose = outcome.rose || spent.rose || engagementRisen(engagement, index, blow, actorUnit, victimUnit, party);
			continue;
		}
		auto result = engagementStrike(view, party, blow, index, *actorUnit, *victimUnit, roll, chances, spent, outcome);
		spent.blowCame = spent.blowCame || blow.role == BlowRole::PRIMARY;
		walkRecord(engagement, outcome, blow.victim, attackersBlow, result.damage, result.kills);
		outcome.blows.push_back(std::move(result));
		if(std::ranges::any_of(engagement.shares, [index](const Share & share)
			{
				return share.kind == ShareKind::CLEAVE && share.ofBlow == index;
			}))
			engagementCleave(view, party, blow, roll, chances, spent, outcome);
		outcome.rose = outcome.rose || spent.rose;
		if(spent.firstOnly && spent.firstMet)
		{
			outcome.healthFlips = walkHealthFlips(view, engagement, party.attacker.state(), victimUnit->state());
			return outcome;
		}
	}
	engagementReturn(view, engagement, party, attacker.getPosition(), spent);
	for(const auto & share : engagement.shares)
		if(share.kind == ShareKind::RAIN)
			engagementRain(view, party, share, outcome);
	outcome.rose = outcome.rose || spent.rose;
	over();
	return outcome;
}
}

VCMI_LIB_NAMESPACE_END
