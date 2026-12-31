/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "BeastAbility.h"
#include "NewHorizonsOrdinaryStrike.h"
#include "../constants/EntityIdentifiers.h"

#include <cstdint>
#include <optional>

VCMI_LIB_NAMESPACE_BEGIN

struct Bonus;
class CBattleInfoCallback;

namespace battle
{
class Unit;
}

/// Rule values of the Handling of Hazardous Beasts abilities that more than one site reads:
/// the server, the engagement walk and the AI ask here, so they cannot disagree.
namespace hazardousBeasts
{
/// A body of flesh: not undead, non-living, mechanical or a war machine.
DLL_LINKAGE bool livingBody(const battle::Unit & unit);
/// What Cannibalism eats and Parasitism infests: a living body that is neither summoned nor a clone.
DLL_LINKAGE bool organic(const battle::Unit & unit);

/// Death Incarnate: +2% damage per creature the stare kills, up to +40%, for the battle.
inline constexpr int32_t DEATH_INCARNATE_PERMILLE_PER_KILL = 20;
inline constexpr int32_t DEATH_INCARNATE_CAP_PERMILLE = 400;

/// Premium the unit already holds from Death Incarnate, in permille.
DLL_LINKAGE int32_t deathIncarnatePermille(const battle::Unit & unit);
/// The battle-long GENERAL_DAMAGE_PREMY_PERMILLE record, carrying the new running total, that a
/// stare killing `killed` creatures adds to `actor`; none without the ability, kills or room.
DLL_LINKAGE std::optional<Bonus> deathIncarnateGain(const battle::Unit & actor, int64_t killed);

/// Cannibalism, an action: on its turn a Gnoll stack may devour the corpse of an organic stack,
/// friend or foe, standing next to it or walking next to it first (the spell `DEVOUR_SPELL`, cast
/// with ADJACENT_SPELLCASTER). It regains 30% of the dead stack's Health, healing the top Gnoll
/// and then bringing back fallen ones, never above the battle-start count; Frenzied Appetite
/// raises the share through potency (45%). The corpse is consumed: removed from the battlefield,
/// so nothing can devour, raise or resurrect it again.
inline constexpr int32_t DEVOUR_PERMILLE = 300;
inline constexpr const char * DEVOUR_SPELL = "new-horizons:devour";
/// Whether `corpse` can be devoured: a dead, organic, uncovered stack that is not a ghost.
DLL_LINKAGE bool devourable(const CBattleInfoCallback & battle, const battle::Unit & corpse);
/// Health `gnolls` would eat from `corpse`: the share of its battle-start count's Health, before
/// the Gnolls' own battle-start cap.
DLL_LINKAGE int64_t devourHealth(const battle::Unit & gnolls, const battle::Unit & corpse);
/// What devouring `corpse` would give `gnolls`: Health healed (fallen ones included) and the
/// number of fallen Gnolls back on their feet. Zero when they have nothing to regain.
struct DevourGain
{
	int64_t health = 0;
	int64_t returned = 0;
};
DLL_LINKAGE DevourGain devourGain(const battle::Unit & gnolls, const battle::Unit & corpse);
/// Health the Gnolls lack, fallen ones up to the battle-start count included: 0 when nothing
/// could be regained, so they cannot devour.
DLL_LINKAGE int64_t hunger(const battle::Unit & gnolls);

/// Oviposition: Wyverns that Hold lay a clutch, and at their next activation max(1, 10% of the
/// stack) Wyverns hatch beside them, at most half the battle-start count over the battle. Prolific
/// Brood raises both through potency (15%, 75%). The hatched brood is a temporary stack that
/// merges later hatchings and lays no eggs itself.
inline constexpr int32_t OVIPOSITION_HATCH_PERCENT = 10;
inline constexpr int32_t OVIPOSITION_CAP_PERCENT = 50;
/// Alive Wyverns of an army (not summoned, not a clone) with Oviposition.
DLL_LINKAGE bool laysEggs(const battle::Unit & wyverns);
DLL_LINKAGE bool clutchPending(const battle::Unit & wyverns);
/// Wyverns hatched from `wyverns` this battle.
DLL_LINKAGE int64_t hatched(const battle::Unit & wyverns);
/// The most Wyverns `wyverns` may hatch this battle (half its starting number, more with Prolific Brood).
DLL_LINKAGE int64_t hatchLimit(const battle::Unit & wyverns);
/// The smallest starting number whose limit lets this stack's kind hatch at all. There is no
/// minimum hatch: a smaller stack never breeds (owner decision).
DLL_LINKAGE int64_t smallestBreedingStack(const battle::Unit & wyverns);
/// Wyverns the next hatching yields; 0 once the battle's limit is reached or without the ability.
DLL_LINKAGE int64_t hatchCount(const battle::Unit & wyverns);
/// The key of a brood's hidden `marker` record (Oviposition: the parent's unit id); none when
/// `unit` is not such a brood.
DLL_LINKAGE std::optional<uint32_t> broodKey(const battle::Unit & unit, beastAbility::Ability marker);
/// Whether `bonus` is one of the hidden battle-long records of this file.
DLL_LINKAGE bool isRecord(const Bonus & bonus);
/// Whether removing `selected` removes `candidate`: records are matched by kind (subtype) and
/// the infesting stack (stacking) on the unit that holds them, not by their source id or
/// value: a Polymorph changes the holder's creature, and two equal fly stacks leave equal
/// values.
DLL_LINKAGE bool sameRecord(const Bonus & selected, const Bonus & candidate);
/// The hidden battle-long records of the rules above.
DLL_LINKAGE Bonus clutchRecord(const battle::Unit & wyverns);
DLL_LINKAGE Bonus hatchedRecord(const battle::Unit & wyverns, int64_t total);
DLL_LINKAGE Bonus broodRecord(const battle::Unit & brood, beastAbility::Ability marker, uint32_t key);

/// Caudal Autotomy: whether the stack has already shed its tail this battle.
DLL_LINKAGE bool tailShed(const battle::Unit & lizardmen);

/// Parasitism: a damaging melee hit by flies with the ability infests an organic enemy for the
/// battle (Cure removes it). Each fly stack counts once, at most three. When infested creatures
/// die, 30% of their maximum Health per infesting stack goes to a pool (the infesting hit's own
/// kills included), and at the next activation
/// floor(pool / fly Health) flies of the best infesting type hatch into their side's brood beside
/// the victim. Brood flies do not infest. Leeching Parasites: at each of its activations an infested
/// stack takes 1 damage per infesting fly (as counted at their latest hit), at most 10% of its Health.
inline constexpr int32_t PARASITISM_MAX_STACKS = 3;
inline constexpr int32_t PARASITISM_POOL_PERMILLE = 300;
inline constexpr int32_t LEECHING_CAP_PERCENT = 10;
/// What a hit does to its target's infestation: nothing, a new infestation, a refresh of this
/// fly stack's own, or a refusal because three other stacks already infest it.
enum class Infestation : uint8_t { NONE, NEW, REFRESHED, REFUSED };
/// The single rule behind infestation(), the casualty watch and the battle log: a damaging
/// (`damage` > 0) melee hit of `flies` on `target`.
DLL_LINKAGE Infestation infestationOutcome(const battle::Unit & flies, const battle::Unit & target, bool shooting,
	int64_t damage);
/// The records a hit of `attack` leaves on its target: a new or refreshed infestation, nothing
/// when the hit does not infest. `damage` is what the hit dealt.
DLL_LINKAGE newHorizonsOrdinaryStrike::EffectPlan infestation(const BattleAttackInfo & attack, int64_t damage);
/// The infestation records `unit` carries, one per infesting fly stack, with their Leeching marks.
DLL_LINKAGE std::vector<Bonus> infestationRecords(const battle::Unit & unit);
DLL_LINKAGE int infestingStacks(const battle::Unit & unit);
/// Thousandths of Health of flies that `deaths` creatures of `creatureHealth` add to the pool
/// while `stacks` fly stacks infest them.
DLL_LINKAGE int64_t parasitePoolShare(int64_t creatureHealth, int64_t deaths, int stacks);
DLL_LINKAGE int64_t parasitePool(const battle::Unit & unit);
DLL_LINKAGE std::vector<Bonus> parasitePoolRecords(const battle::Unit & unit);
/// The best fly type infesting `unit`: the highest level, then the higher type id.
DLL_LINKAGE CreatureID broodType(const battle::Unit & unit);
/// The better of two fly types by the same order as broodType.
DLL_LINKAGE CreatureID betterBrood(CreatureID one, CreatureID other);
DLL_LINKAGE Bonus parasitePoolRecord(const battle::Unit & unit, int64_t total, CreatureID flies);
/// Leeching Parasites' damage at the victim's activation.
DLL_LINKAGE int64_t leechingDamage(const battle::Unit & unit);

/// Natural Venom: poison the hero's creatures inflict is 25% stronger, both stored physical
/// Poison and Wyvern venom (10 / 30 becomes 12 / 37).
inline constexpr int32_t NATURAL_VENOM_PERCENT = 125;
DLL_LINKAGE bool naturalVenom(const battle::Unit & poisoner);
/// Strength of the Poison that this stack causes: Natural Venom and items, percent.
DLL_LINKAGE int32_t poisonPercent(const battle::Unit & poisoner);
/// `value` made 25% stronger, rounded toward zero, when `poisoner` has Natural Venom.
DLL_LINKAGE int64_t withNaturalVenom(const battle::Unit & poisoner, int64_t value);

/// Living Stone: creatures of the petrified target that die at once,
/// min(floor(Basilisks x 8 x potency / 100 / target Health), ceil(20% of the target)), and one
/// creature always stays, petrified.
inline constexpr int32_t LIVING_STONE_HEALTH_PER_BASILISK = 8;
inline constexpr int32_t LIVING_STONE_CAP_PERCENT = 20;
/// 0 for a target that is not living (Living Stone needs flesh to turn to stone).
DLL_LINKAGE int64_t livingStoneKills(const battle::Unit & basilisks, const battle::Unit & target);
/// The Health that kills exactly `kills` creatures of `target`, its wounded top one included.
DLL_LINKAGE int64_t livingStoneHealth(const battle::Unit & target, int64_t kills);
}

VCMI_LIB_NAMESPACE_END
