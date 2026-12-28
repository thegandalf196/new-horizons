/* Part of New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "SpellForecast.h"
#include "HeroActions.h"
#include "RoundOutlook.h"
#include "SpellAims.h"
#include "../../lib/CCreatureHandler.h"
#include "../../lib/CStack.h"
#include "../../lib/battle/CPlayerBattleCallback.h"
#include "../../lib/battle/IBattleState.h"
#include "../../lib/battle/resistance/ResistanceAttack.h"
#include "../../lib/battle/resistance/ResistanceEffects.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/spells/CSpell.h"
#include "../../lib/spells/ISpellMechanics.h"
#include "../../lib/spells/MagicHitForCast.h"
#include "../../lib/spells/SpellBonusProvenance.h"
#include "../../lib/spells/MirrorScales.h"
#include "../../lib/spells/RecipientSpellEffectPreview.h"
#include "../../lib/spells/SpellEffectPreview.h"
#include "../../lib/spells/effects/Effect.h"

#include <limits>

namespace horizonsCombat
{
namespace
{
struct Row;

/// One stack under one lasting spell. A measure answers what the effect is worth to the
/// stack that carries it: negative for a curse, whoever owns the stack.
struct Bearer
{
	const SpellQuestion & question;
	const Row & row;
	const StackOutlook & stack;
	/// The spell's own strength for this caster: a fraction for percentages, else the plain number.
	double strength;

	const RoundOutlook & outlook() const { return question.outlook; }
	double value(double hitPoints) const
	{
		return healthValue(*stack.unit, std::min<double>(hitPoints, static_cast<double>(stack.unit->getAvailableHealth())));
	}
};

using Measure = double (*)(const Bearer &);

/// How the shown strength of the spell reads.
enum class Reading
{
	NONE,
	PERCENT,
	NUMBER,
	/// The shown number is the duration.
	ROUNDS
};

struct Row
{
	std::string_view spell;
	Measure measure;
	/// Weight of the effect: the part of an activation or of an attack it changes.
	double share;
	int rounds;
	Reading reading = Reading::NONE;
};

double attacks(const Bearer & bearer)
{
	return bearer.outlook().attacks(bearer.stack, bearer.row.rounds);
}

double underAttack(const Bearer & bearer)
{
	return bearer.outlook().roundsUnderAttack(bearer.stack, bearer.row.rounds);
}

/// An effect that lasts for one activation, whenever that comes.
double nextAttack(const Bearer & bearer)
{
	if(!bearer.stack.prey || bearer.stack.approach > 1)
		return 0;
	const double wait = bearer.stack.unit->willMove() ? 1.0 : bearer.outlook().persistence();
	return bearer.stack.approach == 0 ? wait : wait * bearer.outlook().persistence();
}

/// The distance of the roll from the middle of the damage range to its end.
double rollSpread(const battle::Unit & unit, bool shot)
{
	const double low = unit.getMinDamage(shot);
	const double high = unit.getMaxDamage(shot);
	return high + low > 0 ? std::abs(high - low) / (high + low) : 0.0;
}

double strongerAttacks(const Bearer & bearer)
{
	return bearer.row.share * (bearer.strength != 0 ? bearer.strength : 1.0) * bearer.stack.output * attacks(bearer);
}

double weakerAttacks(const Bearer & bearer)
{
	return -strongerAttacks(bearer);
}

double highRolls(const Bearer & bearer)
{
	return rollSpread(*bearer.stack.unit, bearer.stack.shoots) * bearer.stack.output * attacks(bearer);
}

double lowRolls(const Bearer & bearer)
{
	return -highRolls(bearer);
}

double lostActivation(const Bearer & bearer)
{
	return -bearer.row.share * bearer.stack.output * nextAttack(bearer);
}

/// Loses the shot and has to fight hand to hand; others lose only their special abilities.
double lostShots(const Bearer & bearer)
{
	return -(bearer.stack.shoots ? bearer.row.share : 0.1) * bearer.stack.output * attacks(bearer);
}

/// Held in place: harmless while nobody comes to it, unless it shoots or already fights.
double rooted(const Bearer & bearer)
{
	const bool free = bearer.stack.shoots || bearer.stack.distance <= 1;
	return -(free ? 0.1 : bearer.row.share) * bearer.stack.output * attacks(bearer);
}

/// A melee stack thrown back to its own lines walks again; a shooter merely moves.
double sentBack(const Bearer & bearer)
{
	return bearer.stack.shoots ? 0.0 : lostActivation(bearer);
}

/// A random step frees a shooter that is blocked and delays a stack about to strike.
double displaced(const Bearer & bearer)
{
	const auto & unit = *bearer.stack.unit;
	if(unit.isShooter() && !bearer.stack.shoots && bearer.stack.distance <= 1)
		return bearer.row.share * bearer.stack.output * nextAttack(bearer);
	return bearer.stack.shoots || bearer.stack.distance > 2 ? 0.0 : -0.5 * bearer.row.share * bearer.stack.output * nextAttack(bearer);
}

/// Every attack of the bearer hurts the bearer itself.
double selfHarm(const Bearer & bearer)
{
	constexpr double FLAT_PART_OF_HIT = 0.10;
	const double pain = bearer.strength + FLAT_PART_OF_HIT * bearer.stack.outputHitPoints;
	// It answers attacks as well, about every other round.
	const double strikes = attacks(bearer) + 0.5 * underAttack(bearer);
	return -bearer.value(pain * strikes);
}

double softerDefense(const Bearer & bearer)
{
	constexpr double DAMAGE_PER_POINT = 0.05;
	const double points = bearer.stack.unit->getDefense(bearer.stack.shoots) * bearer.strength;
	return -std::min(0.5, points * DAMAGE_PER_POINT) * bearer.stack.incoming * underAttack(bearer);
}

/// Works at the bearer's activations: the first one comes only next round for a stack that has acted.
double firstTick(const Bearer & bearer)
{
	return bearer.stack.unit->willMove() ? 1.0 : bearer.outlook().persistence();
}

double growingPoison(const Bearer & bearer)
{
	const double stay = bearer.outlook().persistence();
	return -bearer.value(bearer.strength * firstTick(bearer) * (1.0 + 1.5 * stay + 2.0 * stay * stay));
}

/// Harms the bearer and then any one of the stacks beside it, friend or foe.
double contagion(const Bearer & bearer)
{
	const double stay = bearer.outlook().persistence();
	const double ticks = firstTick(bearer) * (1.0 + stay + stay * stay);
	double spread = 0;
	int neighbours = 0;
	for(const auto & other : bearer.outlook().stacks())
	{
		if(other.unit == bearer.stack.unit
			|| BattleHex::getDistance(other.unit->getPosition(), bearer.stack.unit->getPosition()) > 2)
			continue;
		++neighbours;
		spread += (other.mine == bearer.stack.mine ? 1.0 : -1.0) * healthValue(*other.unit,
			std::min(bearer.strength * ticks * stay, static_cast<double>(other.unit->getAvailableHealth())));
	}
	return -bearer.value(bearer.strength * ticks) - (neighbours > 0 ? spread / neighbours : 0.0);
}

double lessDamage(const Bearer & bearer)
{
	return bearer.strength * bearer.stack.incoming * underAttack(bearer);
}

double lessShotDamage(const Bearer & bearer)
{
	return bearer.strength * bearer.stack.incomingShot * underAttack(bearer);
}

/// Only a hostile hero makes magical protection useful. Its spellbook is hidden; that it has cast is not.
double lessSpellDamage(const Bearer & bearer)
{
	constexpr double UNSEEN_CASTER = 0.5;
	const auto & battle = bearer.question.battle;
	const auto side = CBattleInfoEssentials::otherSide(battle.battleGetMySide());
	if(!battle.battleHasHero(side))
		return 0;
	const double caster = battle.battleCastSpells(side) > 0 ? 1.0 : UNSEEN_CASTER;
	return caster * bearer.strength * bearer.row.share * bearer.value(std::numeric_limits<double>::max()) * (1.0 + bearer.outlook().persistence());
}

double damagePool(const Bearer & bearer)
{
	return bearer.value(std::min(bearer.strength, bearer.stack.incomingHitPoints * underAttack(bearer)));
}

/// Great protection that costs the bearer its reliability; a gift for one stack, a curse for another.
double unreliableShield(const Bearer & bearer)
{
	return lessDamage(bearer) - bearer.row.share * bearer.stack.output * attacks(bearer);
}

/// Lasts until the stack acts: against every attacker still to come if it is done for the round,
/// against the quicker ones if it is not.
double untouchable(const Bearer & bearer)
{
	const auto & unit = *bearer.stack.unit;
	if(&unit == &bearer.question.actor)
		return 0;
	double all = 0;
	double before = 0;
	for(const auto & attacker : bearer.outlook().stacks())
		if(attacker.mine != bearer.stack.mine && attacker.output > 0)
		{
			all += attacker.output;
			if(attacker.unit->willMove() && (!unit.willMove() || attacker.unit->getInitiative() > unit.getInitiative()))
				before += attacker.output;
		}
	return all > 0 ? bearer.row.share * bearer.stack.incoming * before / all : 0.0;
}

double punishedAttackers(const Bearer & bearer)
{
	constexpr double RETURNED = 0.30;
	const double returned = std::min(RETURNED * bearer.stack.incomingHitPoints, bearer.strength * 1.5);
	return returned * bearer.outlook().hitPointValue(!bearer.stack.mine) * underAttack(bearer);
}

/// Healing never returns the dead: at most the wounds of the living, about half a creature each round.
double woundsClosed(const Bearer & bearer, double hitPoints, double times)
{
	return healthValue(*bearer.stack.unit, std::min(hitPoints, 0.5 * static_cast<double>(bearer.stack.unit->getMaxHealth()))) * times;
}

double healedWounds(const Bearer & bearer)
{
	return woundsClosed(bearer, bearer.strength * bearer.stack.incomingHitPoints, underAttack(bearer));
}

double drainedLife(const Bearer & bearer)
{
	return woundsClosed(bearer, bearer.strength * bearer.stack.outputHitPoints, attacks(bearer));
}

double greaterHealth(const Bearer & bearer)
{
	return (bearer.strength / (1.0 + bearer.strength)) * bearer.stack.incoming * underAttack(bearer)
		+ woundsClosed(bearer, 0.1 * static_cast<double>(bearer.stack.unit->getMaxHealth()), underAttack(bearer));
}

/// Two strikes, endless answers, flight: a second attack for a stack that fights hand to hand.
double champion(const Bearer & bearer)
{
	return bearer.stack.shoots ? 0.1 * strongerAttacks(bearer) : strongerAttacks(bearer) + 0.3 * bearer.stack.incoming * underAttack(bearer);
}

double lostLuck(const Bearer & bearer)
{
	constexpr double CHANCE_PER_POINT = 0.04;
	const double luck = std::clamp(bearer.stack.unit->valOfBonuses(BonusType::LUCK), 0, 10);
	return -(1.0 - bearer.strength) * luck * CHANCE_PER_POINT * bearer.stack.output * attacks(bearer);
}

/// Worth of one temporary effect, as a part of what the stack deals and suffers in a round.
constexpr double ONE_EFFECT = 0.15;

/// What the temporary magic a stack carries does to it, in the same coin: hostile effects below zero.
double carriedMagic(const StackOutlook & stack, double persistence)
{
	std::set<SpellID> carried;
	const auto effects = stack.unit->getBonuses(Selector::sourceType()(BonusSource::SPELL_EFFECT));
	for(const auto & effect : *effects)
		if(const auto source = effect->sid.as<SpellID>(); source.hasValue())
			carried.insert(source);
	int balance = 0;
	for(const auto source : carried)
		balance += source.toSpell()->isPositive() ? 1 : source.toSpell()->isNegative() ? -1 : 0;
	return balance * ONE_EFFECT * (stack.output + stack.incoming) * persistence;
}

double cleansed(const Bearer & bearer)
{
	return -carriedMagic(bearer.stack, bearer.outlook().persistence());
}

/// Every lasting spell a hero can cast. A new one needs a row; a new kind of effect, a measure.
constexpr std::array ROWS{
	Row{"core:bless", highRolls, 1.0, 0, Reading::ROUNDS},
	Row{"new-horizons:massBless", highRolls, 1.0, 0, Reading::ROUNDS},
	Row{"core:curse", lowRolls, 1.0, 0, Reading::ROUNDS},
	Row{"new-horizons:massCurse", lowRolls, 1.0, 0, Reading::ROUNDS},
	Row{"core:sorrow", weakerAttacks, 0.04, 3, Reading::NUMBER},
	Row{"new-horizons:massSorrow", weakerAttacks, 0.04, 3, Reading::NUMBER},
	Row{"core:slow", weakerAttacks, 0.5, 2, Reading::PERCENT},
	Row{"new-horizons:massSlow", weakerAttacks, 0.5, 2, Reading::PERCENT},
	Row{"core:misfortune", lostLuck, 1.0, 2, Reading::PERCENT},
	Row{"core:forgetfulness", lostShots, 0.6, 0, Reading::ROUNDS},
	Row{"core:berserk", lostActivation, 1.3, 1},
	Row{"core:dispel", cleansed, 1.0, 1},
	Row{"new-horizons:doom", weakerAttacks, 1.25, 3, Reading::PERCENT},
	Row{"new-horizons:confusion", lostActivation, 0.6, 1},
	Row{"new-horizons:puppetMaster", lostActivation, 1.7, 1},
	Row{"new-horizons:polymorph", weakerAttacks, 0.2, 2},
	Row{"new-horizons:forcedRecall", sentBack, 0.8, 1},
	Row{"new-horizons:blink", displaced, 0.6, 1},
	Row{"new-horizons:entangle", rooted, 0.9, 0, Reading::ROUNDS},
	Row{"new-horizons:verdantPrison", rooted, 0.7, 2},
	Row{"new-horizons:hexOfPain", selfHarm, 1.0, 3, Reading::NUMBER},
	Row{"new-horizons:frailty", softerDefense, 1.0, 4, Reading::PERCENT},
	Row{"new-horizons:poison", growingPoison, 1.0, 3, Reading::NUMBER},
	Row{"new-horizons:plague", contagion, 1.0, 3, Reading::NUMBER},
	Row{"new-horizons:holyArmor", lessSpellDamage, 0.1, 2, Reading::PERCENT},
	Row{"new-horizons:heavenlyGale", lessShotDamage, 1.0, 2, Reading::PERCENT},
	Row{"new-horizons:guardianSpirit", damagePool, 1.0, 2, Reading::NUMBER},
	Row{"new-horizons:shieldOfChaos", unreliableShield, 0.5, 2, Reading::PERCENT},
	Row{"new-horizons:sanctuary", untouchable, 0.6, 1},
	Row{"new-horizons:divineRetribution", punishedAttackers, 1.0, 2, Reading::NUMBER},
	Row{"new-horizons:theChosen", champion, 1.0, 0, Reading::ROUNDS},
	Row{"new-horizons:vampirism", drainedLife, 1.0, 3, Reading::PERCENT},
	Row{"new-horizons:regeneration", healedWounds, 1.0, 3, Reading::PERCENT},
	Row{"new-horizons:massRegeneration", healedWounds, 1.0, 3, Reading::PERCENT},
	Row{"new-horizons:hydrasVitality", greaterHealth, 1.0, 3, Reading::PERCENT},
};

const Row * rowFor(const CSpell & spell)
{
	const auto key = spell.getJsonKey();
	const auto found = std::ranges::find(ROWS, std::string_view(key), &Row::spell);
	return found == ROWS.end() ? nullptr : &*found;
}

/// The stacks the cast lands on, Mirror Scales included.
std::vector<const battle::Unit *> recipientsOf(const SpellQuestion & question)
{
	std::vector<const battle::Unit *> result;
	// Mirror Scales turn a single-target hero spell onto the bearer's nearest enemy.
	if(!question.aim.empty() && question.aim.front().unitValue)
		if(const auto * turned = newHorizonsMirrorScales::turnedTo(question.mechanics, *question.aim.front().unitValue))
			return {turned};
	for(const auto * stack : question.mechanics.getAffectedStacks(question.aim))
		result.push_back(stack);
	return result;
}

double lastingForecast(const SpellQuestion & question, const Row & listed)
{
	const double number = question.shown;
	Row row = listed;
	if(row.reading == Reading::ROUNDS)
		row.rounds = std::max(1, static_cast<int>(number));
	const double strength = row.reading == Reading::PERCENT ? number / 100.0 : row.reading == Reading::NUMBER ? number : 0.0;
	double total = 0;
	for(const auto * unit : recipientsOf(question))
	{
		const auto * stack = question.outlook.of(unit);
		if(!stack || unit->hasBonusFrom(BonusSource::SPELL_EFFECT, BonusSourceID(question.spell.getId())))
			continue;
		total += (stack->mine ? 1.0 : -1.0) * effectShareLanding(question.battle, question.mechanics, *unit)
			* row.measure(Bearer{question, row, *stack, strength});
	}
	return total;
}

struct HealthChange
{
	const battle::Unit * unit;
	int64_t hitPoints;
};

/// What the instant effects of the cast do to each stack, from the preview the cast itself resolves by.
std::vector<HealthChange> healthChanges(const SpellQuestion & question, spells::effects::SpellEffectValue * raised = nullptr)
{
	std::vector<HealthChange> result;
	const auto canonical = question.mechanics.canonicalizeTarget(question.aim);
	question.mechanics.forEachEffect([&](const spells::effects::Effect & effect)
	{
		const auto reached = effect.transformTarget(&question.mechanics, question.aim, canonical);
		if(raised)
		{
			if(!reached.empty())
				*raised += effect.getHealthChange(&question.mechanics, reached);
			return false;
		}
		// An effect reports one sum, so each stack's part is what adding it to the list changes.
		battle::Target sofar;
		int64_t before = 0;
		for(const auto & destination : reached)
		{
			sofar.push_back(destination);
			const auto total = effect.getHealthChange(&question.mechanics, sofar).hpDelta;
			if(destination.unitValue && total != before)
				result.push_back({destination.unitValue, total - before});
			before = total;
		}
		return false;
	});
	return result;
}

double instantForecast(const SpellQuestion & question)
{
	double total = 0;
	for(const auto & change : healthChanges(question))
	{
		const auto * stack = question.outlook.of(change.unit);
		if(!stack)
			continue;
		const auto most = change.unit->getAvailableHealth();
		total += (stack->mine ? 1.0 : -1.0) * healthValue(*change.unit, static_cast<double>(std::max(change.hitPoints, -most)));
	}
	return total;
}

/// Half of what the target loses falls on one random other stack, whoever owns it.
double collateralForecast(const SpellQuestion & question)
{
	constexpr double SPILLED = 0.5;
	double lost = 0;
	for(const auto & change : healthChanges(question))
		lost += static_cast<double>(std::clamp<int64_t>(-change.hitPoints, 0, change.unit->getAvailableHealth()));
	double balance = 0;
	int others = 0;
	for(const auto & stack : question.outlook.stacks())
	{
		if(!question.aim.empty() && stack.unit == question.aim.front().unitValue)
			continue;
		++others;
		const double hit = std::min(lost * SPILLED, static_cast<double>(stack.unit->getAvailableHealth()));
		balance += (stack.mine ? -1.0 : 1.0) * healthValue(*stack.unit, hit);
	}
	return instantForecast(question) + (others > 0 ? balance / others : 0.0);
}

/// Damage the linked stacks suffer over two rounds, echoed on the first one.
double echoForecast(const SpellQuestion & question)
{
	constexpr int ROUNDS = 2;
	if(question.aim.size() < 2)
		return 0;
	const double echo = question.shown / 100.0;
	const auto * primary = question.aim.front().unitValue;
	double echoed = 0;
	for(size_t index = 1; index < question.aim.size(); ++index)
		if(const auto * linked = question.outlook.of(question.aim[index].unitValue))
			echoed += echo * linked->incomingHitPoints * question.outlook.roundsUnderAttack(*linked, ROUNDS);
	return healthValue(*primary, std::min(echoed, static_cast<double>(primary->getAvailableHealth())))
		* effectShareLanding(question.battle, question.mechanics, *primary);
}

/// Troops that appear now attack from the next round on and draw attacks meant for others.
double troopsForecast(const SpellQuestion & question, double hitPoints, double strike, double toughness, double shareOfAttention)
{
	const double stay = question.outlook.persistence();
	const double rounds = std::min(2.5, stay / (1.0 - stay));
	double attention = 0;
	for(const auto & stack : question.outlook.stacks())
		if(stack.mine)
			attention += stack.incomingHitPoints;
	const double absorbed = std::min(hitPoints * toughness, shareOfAttention * attention * (0.5 + rounds));
	return strike * rounds * question.outlook.hitPointValue(false) + absorbed * question.outlook.hitPointValue(true);
}

double summonForecast(const SpellQuestion & question)
{
	constexpr double ATTENTION = 0.3;
	spells::effects::SpellEffectValue raised;
	healthChanges(question, &raised);
	const auto * creature = raised.unitType;
	if(!creature)
		return 0;
	const double count = static_cast<double>(std::max<int64_t>(1, raised.unitsDelta));
	const double strike = count * std::midpoint<double>(creature->getBaseDamageMin(), creature->getBaseDamageMax());
	const double hitPoints = raised.hpDelta > 0 ? static_cast<double>(raised.hpDelta) : count * creature->getBaseHitPoints();
	// Its resistances speak for themselves: a stack of scales outlasts its hit points.
	const double hardened = std::clamp(creature->getId().toCreature()->valOfBonuses(BonusType::PHYSICAL_DAMAGE_REDUCTION_BASIS_POINTS) / 10000.0, 0.0, 0.8);
	return troopsForecast(question, hitPoints, strike, 1.0 / (1.0 - hardened), ATTENTION);
}

/// A copy that strikes like its source for two rounds.
double phantomForecast(const SpellQuestion & question)
{
	const auto * source = question.aim.empty() ? nullptr : question.outlook.of(question.aim.front().unitValue);
	if(!source)
		return 0;
	const double part = question.shown / 100.0;
	const double integrity = part * static_cast<double>(source->unit->getAvailableHealth());
	const double stay = question.outlook.persistence();
	return source->output * stay + std::min(integrity, source->incomingHitPoints) * question.outlook.hitPointValue(true);
}

double prisonForecast(const SpellQuestion & question)
{
	return lastingForecast(question, *rowFor(question.spell)) + summonForecast(question);
}

/// The two stacks trade all the magic they carry.
double exchangeForecast(const SpellQuestion & question)
{
	if(question.aim.size() != 2)
		return 0;
	const auto * first = question.outlook.of(question.aim[0].unitValue);
	const auto * second = question.outlook.of(question.aim[1].unitValue);
	if(!first || !second || first->mine == second->mine)
		return 0;
	const auto & own = first->mine ? *first : *second;
	const auto & hostile = first->mine ? *second : *first;
	const double stay = question.outlook.persistence();
	return 2.0 * (carriedMagic(hostile, stay) - carriedMagic(own, stay));
}

/// The aimed stack stands beside its prey at once instead of walking there.
double teleportForecast(const SpellQuestion & question)
{
	const auto * stack = question.aim.empty() ? nullptr : question.outlook.of(question.aim.front().unitValue);
	if(!stack || !stack->mine || stack->shoots || stack->approach == 0 || !stack->unit->willMove())
		return 0;
	return 0.7 * stack->output;
}

/// Every blade of the storm cuts alike; how deep depends on their number, which the caller has set.
double stormForecast(const SpellQuestion & question)
{
	double total = 0;
	for(const auto & blade : question.aim)
	{
		const auto cut = question.mechanics.adjustEffectValue(blade.unitValue);
		total += healthValue(*blade.unitValue, static_cast<double>(std::min(cut, blade.unitValue->getAvailableHealth())));
	}
	return total;
}

double purifyForecast(const SpellQuestion & question)
{
	if(question.aim.empty() || !question.hero)
		return 0;
	double total = 0;
	for(const auto & [unit, source] : purifyChoices(question.battle, *question.hero, question.aim.front().hexValue))
		if(const auto * stack = question.outlook.of(question.battle.battleGetUnitByID(static_cast<uint32_t>(unit))))
			total += ONE_EFFECT * (stack->output + stack->incoming) * question.outlook.persistence();
	return total;
}

/// Someone may walk around a trap, and only one that is entered does anything.
template<typename Harm>
double trapForecast(const SpellQuestion & question, const Harm & harm)
{
	constexpr double ENTERED = 0.5;
	std::set<const StackOutlook *> caught;
	double total = 0;
	for(const auto & trap : trapHexes(question.battle, question.outlook))
		if(std::ranges::any_of(question.aim, [&](const auto & place) { return place.hexValue == trap.hex; })
			&& caught.insert(trap.walker).second)
			total += ENTERED * harm(*trap.walker);
	return total;
}

double burningGroundForecast(const SpellQuestion & question)
{
	return trapForecast(question, [&](const StackOutlook & walker)
	{
		return healthValue(*walker.unit, std::min(question.shown, static_cast<double>(walker.unit->getAvailableHealth())));
	});
}

double quicksandForecast(const SpellQuestion & question)
{
	return trapForecast(question, [&](const StackOutlook & walker) { return walker.output * question.outlook.persistence(); });
}

struct AimRow
{
	std::string_view spell;
	double (*forecast)(const SpellQuestion &);
};

/// Spells whose worth is not one lasting effect per stack.
constexpr std::array AIM_ROWS{
	AimRow{"new-horizons:handOfFate", collateralForecast},
	AimRow{"new-horizons:soulChain", echoForecast},
	AimRow{"new-horizons:summonTrolls", summonForecast},
	AimRow{"new-horizons:summonLivingArmor", summonForecast},
	AimRow{"new-horizons:elementalConvergence", summonForecast},
	AimRow{"new-horizons:transfigureMatter", summonForecast},
	AimRow{"new-horizons:verdantPrison", prisonForecast},
	AimRow{"new-horizons:phantomArmy", phantomForecast},
	AimRow{"new-horizons:realityWarp", exchangeForecast},
	AimRow{"new-horizons:purify", purifyForecast},
	AimRow{"core:teleport", teleportForecast},
	AimRow{"new-horizons:lifeDrain", instantForecast},
	AimRow{"new-horizons:vengefulVines", instantForecast},
	AimRow{"new-horizons:stormOfDaggers", stormForecast},
	AimRow{"core:landMine", burningGroundForecast},
	AimRow{"core:fireWall", burningGroundForecast},
	AimRow{"core:quicksand", quicksandForecast},
	AimRow{"new-horizons:naturesWrath", instantForecast},
	AimRow{"new-horizons:pandemonium", instantForecast},
	AimRow{"new-horizons:disintegrate", instantForecast},
	AimRow{"new-horizons:forceLance", instantForecast},
	AimRow{"new-horizons:soulReaper", instantForecast},
	AimRow{"new-horizons:holyWrath", instantForecast},
	AimRow{"new-horizons:masterChainLightning", instantForecast},
	AimRow{"core:chainLightning", instantForecast},
	AimRow{"core:implosion", instantForecast},
};

const AimRow * aimRowFor(const CSpell & spell)
{
	const auto key = spell.getJsonKey();
	const auto found = std::ranges::find(AIM_ROWS, std::string_view(key), &AimRow::spell);
	return found == AIM_ROWS.end() ? nullptr : &*found;
}
}

bool hasForecast(const CSpell & spell)
{
	return aimRowFor(spell) || rowFor(spell);
}

static double primaryNumber(const newHorizonsMagic::SpellEffectPreview & preview)
{
	return preview.primary ? std::abs(static_cast<double>(preview.primary->value)) / std::max(1, preview.primary->scale) : 0.0;
}

double shownStrength(const CPlayerBattleCallback & battle, const CGHeroInstance & hero, const CSpell & spell)
{
	return primaryNumber(newHorizonsMagic::spellEffectPreview(hero, spell, &battle));
}

double shownStrength(const spells::Mechanics & mechanics, const battle::Unit & recipient)
{
	const auto preview = newHorizonsMagic::recipientSpellEffectPreview(mechanics, &recipient);
	return preview ? primaryNumber(preview->effect) : 0.0;
}

double spellForecast(const SpellQuestion & question)
{
	if(const auto * whole = aimRowFor(question.spell))
		return whole->forecast(question);
	const auto * row = rowFor(question.spell);
	return row ? lastingForecast(question, *row) : 0.0;
}

double effectShareLanding(const CPlayerBattleCallback & battle, const spells::Mechanics & mechanics, const battle::Unit & unit)
{
	if(!mechanics.isNegativeSpell() || !mechanics.isMagicalEffect())
		return 1.0;
	const auto * state = battle.getBattle();
	if(!state || !resistance::rulesActive(state->getMagicRules()))
		return 1.0 - std::clamp(battle.battleGetMagicResistanceBasisPoints(&unit), 0, 10000) / 10000.0;
	const auto caster = mechanics.getCasterColor();
	const auto cast = spells::effectCastFor(mechanics, battle, caster, mechanics.getSpellId(), mechanics.getSpellId());
	if(cast.beneficial || !cast.magical || battle.battleGetOwner(&unit) == caster)
		return 1.0;
	return 1.0 - resistance::effectBasisPoints(resistance::shownMagicResistance(battle, unit).value_or(0),
		cast.penetrationBasisPoints, cast.floorPercent) / 10000.0;
}
}
