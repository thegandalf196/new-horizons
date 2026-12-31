/*
 * BattleActionProcessor.h, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#pragma once
#include "spells/AutomaticHeroCast.h"
#include "battle/NewHorizonsAerialSupremacy.h"
#include "battle/AttackBaseDamageRoll.h"
#include <array>
#include "BattlePetrifyingBlood.h"
#include "DreadCavalryAction.h"
#include <optional>

#include "battle/BattleDisplacementCause.h"
#include "battle/IBattleInfoCallback.h"
#include "battle/Destination.h"
#include "battle/NewHorizonsOrdinaryStrike.h"
#include "battle/RelentlessAssaultState.h"
#include "bonuses/Bonus.h"
#include "combatScripts/CombatEventPayload.h"

struct BattleLogMessage;
struct BattleAttack;
class BattleAction;
struct HeroOrderState;
class CBattleInfoCallback;
class BattleHex;
class CStack;
class PlayerColor;
class CSpell;
class CGHeroInstance;
enum class BonusType : uint16_t;

namespace battle
{
class Unit;
class CUnitState;
}

class CGameHandler;
class BattleProcessor;
class ICombatEventScript;
namespace newHorizonsLivingInferno { struct Trail; }
namespace battlePrimaryStrikeAftermath { struct Prepared; }
namespace battlePrimaryAftermathPublication { struct Prepared; }
namespace battleConsecratedArms { struct AttackContext; }

/// Processes incoming battle action queries and applies requested action(s)
class BattleActionProcessor : boost::noncopyable
{
	struct MovementResult
	{
		/// Number of hexes actually traversed, including a committed partial move.
		int distance = 0;
		/// Movement points spent along the committed path. Flying keeps geometric cost.
		int movementCost = 0;
		/// Unit failed to complete movement due to stepping into obstacle
		bool obstacleHit = false;
		/// Unit was unable to move to destination, e.g. invalid request
		bool invalidRequest = false;
		/// Local receipt set at the requested endpoint commit, before landing reactions.
		bool destinationCommitted = false;
		/// Accepted voluntary native flight, captured at the endpoint commit before reactions.
		int voluntaryFlightDistance = 0;
	};

	struct MeleeReturnResult
	{
		int movementCost = 0;
		newHorizonsOrdinaryStrike::EffectPlan mark;
	};

	/// Borrowed validated inputs for committing one native flight, never a new route.
	struct FlightMovementInput
	{
		BattleHex start;
		BattleHex destination;
		const BattleHexArray & path;
		int distance;
		int movementRange;
		bool canUseGate;
		EGateState gateState;
		bool hasWideMoat;
		bool voluntary;
		bool provokesOpportunityAttacks = true;
	};

	/// Per-action snapshot shared by an attack's multistrikes. It is local to
	/// the authoritative action; only the resulting side state is replicated.
	struct RelentlessAssaultActionContext
	{
		bool eligible = false;
		BattleSide side = BattleSide::NONE;
		uint32_t primaryTargetUnitId = RelentlessAssaultState::INVALID_TARGET;
		uint32_t lastRecordedTargetUnitId = RelentlessAssaultState::INVALID_TARGET;
		int damagePercent = 0;
	};

	static bool armorerLastStandEndedActivation(const CStack *);
	BattleProcessor * owner;
	CGameHandler * gameHandler;
	/// Scoped dispatch provenance, never gameplay/save state. Automatic forced
	/// actions cannot be mistaken for voluntary movement by shared moveStack.
	bool voluntaryMovementAction = false;
	PendingPetrifyingBlood * activePetrifyingBlood = nullptr;

	/// One reaction to a combat event that is about to run. Which script it is and how it is ordered
	/// are decided when it is collected, so that running it is nothing but a dispatch. Units are kept
	/// by id rather than by pointer because a reaction running before it may remove either from the battle.
	struct PendingTrigger
	{
		CombatEventType event;
		int32_t self;
		int32_t other; ///< -1 when the event has no unit on the other side
		/// Order in which reactions to the same event run. Bonus order is alphabetical by ability
		/// name, which would let a mod decide what runs first by renaming an ability, so scripts that
		/// care declare a priority instead. It orders the attacker's reactions against its victims'.
		int priority = 0;
		std::shared_ptr<const Bonus> bonus;
		const ICombatEventScript * script = nullptr; ///< null for a predefined ON_COMBAT_EVENT reaction
	};

	/// Gathers everything one unit reacts to one event with, without running any of it yet, so that
	/// several units reacting to the same attack can be ordered against each other.
	void collectEventTriggers(const CBattleInfoCallback & battle, std::vector<PendingTrigger> & pending, CombatEventType event, const battle::Unit * self, const battle::Unit * other) const;
	void runEventTriggers(const CBattleInfoCallback & battle, std::vector<PendingTrigger> & pending, const CombatEventPayload & payload);
	/// Predefined reaction of the ON_COMBAT_EVENT bonus - grant a bonus, or cast a spell
	void runPredefinedReaction(const CBattleInfoCallback & battle, const Bonus & bonus, const battle::Unit * self, const battle::Unit * other);

	/// Notifies the attacker and every unit it hits of one point of the attack, as one group ordered
	/// by priority, so that a script runs before or after another whichever side of the attack it
	/// sits on. The attacker reacts to `attackerEvent`, its victims to `targetEvent`.
	void processAttackTriggers(const CBattleInfoCallback & battle, CombatEventType attackerEvent, CombatEventType targetEvent, const CStack * attacker, const CStack * defender, const CombatEventPayload & payload);

	/// Which attack of an action this is, as opposed to who makes it - what every step of one
	/// attack has to agree on.
	struct AttackDescriptor
	{
		BattleHex targetHex;
		/// hexes the attacker travelled before striking, which the damage of a charge scales with
		int distance = 0;
		int voluntaryFlightDistance = 0; // Local first-offensive-blow receipt; reactions default to zero.
		/// zero-based position of this attack among those its own side makes in this action;
		/// a counterattack is its side's attack 0
		int attackIndex = 0;
		/// the attack that the legacy spell-casting abilities fire on, which is not the same as
		/// attackIndex 0 for a defender striking first
		bool first = false;
		bool ranged = false;
		int archeryRangedDamageMultiplierPercent = 100;
		bool counter = false;
		/// This attack is a reaction to an incoming attack/action; unlike the
		/// presentation counter flag, this can end the active stack via Last Stand.
		bool retaliation = false;
		/// Counterfire is a counter-flagged reaction but does not consume normal retaliation.
		bool archeryCounterfire = false;
		bool battlecraftOverwatch = false;
		bool brace = false;
		int preemptiveDamagePercent = 0;
		bool cleaveFollowup = false;
		int cleaveDamagePercent = 0;
		BattleSide perfectMomentSide = BattleSide::NONE;
		bool * manaLeechSequenceSpent = nullptr;
		bool * equipmentPoisonSpent = nullptr;
		std::optional<newHorizonsAerialSupremacy::Excursion> aerialExcursion;
		int dreadCavalryDamagePercent = 100;
		int enchantedDamagePercent = 0; ///< every blow of an enchanted attack; answers leave it at zero
		int defenderVoluntaryTravelDistance = 0; // Matching ordinary retaliation only.
		int64_t * hostileCreatureKills = nullptr; // Action-local normal-sequence receipt, never passed to Barrage.
		bool * struck = nullptr; // Set once the blow is struck; a blow lost to a pre-emptive strike leaves it alone.
		bool heroVolley = false; // Orrin's Volley Command shot: never provokes Counterfire.
		BattleHex rangedChainOrigin = BattleHex::INVALID;
		std::optional<AttackBaseDamageRoll> * sharedBaseRoll = nullptr;
	};

	/// Action-local accounting for Rain of Arrows. The original primary footprint
	/// is captured before the first projectile, since the target can die mid-volley.
	struct RainOfArrowsAction
	{
		bool enabled = false;
		uint32_t primaryTargetUnitId = 0;
		std::vector<BattleHex> primaryFootprint;
		int64_t actualPrimaryDamage = 0;
	};

	bool canResolveAttack(const CBattleInfoCallback & battle, const CStack * attacker,
		const CStack * defender, const AttackDescriptor & attack) const;
	bool admitAttack(const CBattleInfoCallback & battle, const CStack * attacker,
		const CStack * defender, const AttackDescriptor & attack);
	struct StormHeraldJump
	{
		uint32_t target = 0;
		BattleHex origin;
		BattleHex impact;
	};
	std::vector<StormHeraldJump> prepareStormHeraldHits(const CBattleInfoCallback &, BattleAttack &,
		std::shared_ptr<battle::CUnitState>, CombatEventPayload &, const CStack & primary, int jumps,
		const AttackDescriptor &, std::array<bool, 2> &, battleConsecratedArms::AttackContext &) const;
	void publishStormHeraldStrike(const CBattleInfoCallback &, BattleAttack &,
		const std::vector<StormHeraldJump> &, bool harvested);
	void performOrdinaryRangedRetaliation(const CBattleInfoCallback & battle,
		const CStack * retaliator, const CStack * shooter);
	bool tryAerialRetaliation(const CBattleInfoCallback & battle, const CStack * griffin, const CStack * shooter);
	/// How walkVolley makes a volley.
	struct VolleyPlan
	{
		AttackDescriptor shot; ///< the first shot; the others take their index
		int shots = 0; ///< beyond the opening shot, no more than this many are made
		BattleSide side = BattleSide::NONE; ///< the side whose action it is
		bool firstStrike = false; ///< the target answers before the first shot
		bool answered = false; ///< the target may answer at all
		bool area = false; ///< a shot that may aim at an empty hex: its shots alone, whatever stands there
	};
	/// A volley's shots and its target's answer in the order the volley's engagement describes.
	/// Before anything after the opening shot, `beyondOpening` runs once.
	/// False: the battle has gone away and the action ends.
	bool walkVolley(const CBattleInfoCallback & battle, const CStack *& stack, const CStack *& target, const VolleyPlan & plan,
		RelentlessAssaultActionContext * relentlessAssault, RainOfArrowsAction & rainOfArrows,
		const std::function<bool()> & reacquire, const std::function<void()> & beyondOpening);
	MovementResult moveStack(const CBattleInfoCallback & battle, int stack, BattleHex dest,
		bool voluntary = false, bool provokesOpportunityAttacks = true);
	/// Ordinary approach, or a validated Secret Tunnel sortie (lib/battle/NewHorizonsSecretTunnel.h).
	MovementResult moveToAttackSource(const CBattleInfoCallback & battle, const CStack & stack, BattleHex dest, const CStack * target);
	bool tunnelStack(const CBattleInfoCallback & battle, const CStack & stack, BattleHex dest, int distance);
	MeleeReturnResult returnThroughSecretTunnel(const CBattleInfoCallback & battle, const CStack & stack, BattleHex home);
	bool commitFlyingMovement(const CBattleInfoCallback & battle, const CStack & unit,
		const FlightMovementInput & input, newHorizonsLivingInferno::Trail & trail, MovementResult & result);
	void resolveOverwatch(const CBattleInfoCallback & battle, const CStack * mover,
		const BattleHex & from, const BattleHex & to, bool crossesOccupiedHex = false);
	bool commitWalkSegmentWithOpportunityAttacks(const CBattleInfoCallback & battle, const CStack * currentUnit,
		BattleHex dest, const BattleHexArray & tiles, bool voluntary, bool provokesOpportunityAttacks,
		BattleHex & lastCommittedPosition, std::set<uint32_t> & alreadyStruck,
		newHorizonsLivingInferno::Trail & livingInferno, bool & nightProwlerGrantedThisMove,
		MovementResult & result);
	void breakSanctuary(const CBattleInfoCallback & battle, const battle::Unit * stack);
	battlePrimaryStrikeAftermath::Prepared preparePrimaryStrikeAftermath(const CBattleInfoCallback & battle,
		const CStack * attacker, const CStack * defender, const AttackDescriptor & attack, const BattleAttack & packet) const;
	void publishPrimaryStrikeAftermath(const CBattleInfoCallback & battle, const CStack * attacker,
		const CStack * defender, const BattleAttack & packet,
		const battlePrimaryAftermathPublication::Prepared & prepared, dreadCavalryAction::Context * dreadCavalry);
	void makeAttack(const CBattleInfoCallback & battle, const CStack * attacker, const CStack * defender,
		const AttackDescriptor & attack, bool * destroyedEnemyOut = nullptr,
		RelentlessAssaultActionContext * relentlessAssault = nullptr,
		RainOfArrowsAction * rainOfArrows = nullptr,
		dreadCavalryAction::Context * dreadCavalry = nullptr, std::optional<uint32_t> * primaryMeleeTarget = nullptr);
	RainOfArrowsAction beginRainOfArrows(const CBattleInfoCallback & battle,
		const CStack * attacker, const CStack * primaryTarget) const;
	void resolveRainOfArrows(const CBattleInfoCallback & battle, const CStack * attacker,
		RainOfArrowsAction & action);
	void finalizeOpportunistSequence(const CBattleInfoCallback & battle,
		const CStack * stack, int remainingMovement, bool allowMovement = true) const;
	void setPursuitMovementRemaining(const CBattleInfoCallback & battle, const CStack * stack, int32_t remaining) const;
	void setCleaveUsed(const CBattleInfoCallback & battle, const CStack * stack) const;

	/// Rolls what is decided before any damage: luck, and the abilities that double it by chance.
	void rollAttackFlags(const CBattleInfoCallback & battle, const CStack * attacker, const CStack * defender, BattleAttack & bat, bool perfectMoment) const;
	/// Fills in what a script reacting before the attack gets to see - who is about to be hit and how
	/// much health each of them has left. Nothing about the damage, which has not been rolled yet.
	void describeUpcomingAttack(CombatEventPayload & payload, const CStack * defender, const battle::Units & secondaryTargets) const;
	/// Everyone the attack hits besides its primary target: the extra hexes of a multiple-hex attack
	/// and, on top of those, everything the spell a spell-like attack stands for would have hit.
	/// Also sets the flags of `bat` that say which of the two this attack is.
	battle::Units collectSecondaryTargets(const CBattleInfoCallback & battle, const CStack * attacker, const CStack * defender, const AttackDescriptor & attack, BattleAttack & bat) const;
	/// Marks every hit of a spell-like attack as caused by the spell, so that the client animates it.
	void markSpellLikeAttack(const CStack * attacker, BattleAttack & bat) const;

	void handleAfterAttackCasting(const CBattleInfoCallback & battle, const CStack * attacker, const CStack * defender, const CombatEventPayload & payload, bool specialtyStrike);
	bool resolvePrimaryAttackCasts(const CBattleInfoCallback &, const CStack *&, const CStack *&, bool,
		const CombatEventPayload &, const battlePrimaryStrikeAftermath::Prepared &);
	void attackCasting(const CBattleInfoCallback & battle, bool ranged, BonusType attackMode, const battle::Unit * attacker, const CStack * defender, SpellID onlySpell = SpellID(), bool specialtyStrike = false);

	void handlePetrifyingBlood(const CBattleInfoCallback & battle, const CStack * attacker, const BattleAttack & attack);
	void resolvePetrifyingBlood(const CBattleInfoCallback & battle, const PendingPetrifyingBlood & pending);
	std::set<SpellID> getSpellsForAttackCasting(const TConstBonusListPtr & spells, const CStack *defender);

	/// Rolls the damage one attacked unit takes and appends what scripts need to know about it to the payload
	DamageEstimation applyBattleEffects(const CBattleInfoCallback & battle, BattleAttack & bat,
		std::shared_ptr<battle::CUnitState> attackerState, CombatEventPayload & payload,
		const battle::Unit * def, const AttackDescriptor & attack, bool secondary, bool bracePreemptive,
		int preemptiveDamagePercent, int cleaveDamagePercent,
		int relentlessAssaultDamagePercent, int archeryRangedDamageMultiplierPercent,
		bool retaliation, std::array<bool, 2> & lastStandUsedThisAttack, int dreadCavalryDamagePercent,
		battleConsecratedArms::AttackContext & consecrated) const;
	void publishHeroOrderState(const CBattleInfoCallback & battle, BattleSide side) const;

	void addGenericKilledLog(BattleLogMessage & blm, const CStack * defender, int32_t killed, bool multiple) const;
	void addGenericDamageLog(BattleLogMessage& blm, const std::shared_ptr<battle::CUnitState> &attackerState, int64_t damageDealt) const;

	bool canStackAct(const CBattleInfoCallback & battle, const CStack * stack);
	std::optional<bool> handleMeleeContinuationRequest(const CBattleInfoCallback & battle,
		const BattleAction & ba, const battle::Unit * active, BattleSide controllingSide,
		BattleAction * effectiveActionOut, bool * masterGateActivationContinuationOut);


	bool doEmptyAction(const CBattleInfoCallback & battle, const BattleAction & ba);
	bool doEndTacticsAction(const CBattleInfoCallback & battle, const BattleAction & ba);
	bool doRetreatAction(const CBattleInfoCallback & battle, const BattleAction & ba);
	bool doSurrenderAction(const CBattleInfoCallback & battle, const BattleAction & ba);
	bool validateHeroSpellAction(const CBattleInfoCallback & battle, const BattleAction & ba);
	bool prepareUnitSpellAction(const CBattleInfoCallback & battle, BattleAction & ba);
	bool doHeroSpellAction(const CBattleInfoCallback & battle, const BattleAction & ba,
		spells::AutomaticHeroCastReceipt automatic = spells::AutomaticHeroCastReceipt{});
	/// Units a hero spell aims at, captured before the cast for the Castle specialties.
	struct CastleCastContext
	{
		std::optional<uint32_t> centre; // Frost Ring centre unit
		std::optional<uint32_t> unitTarget; // single-unit target (Bless)
	};
	CastleCastContext prepareCastleSpecialtyCast(const CBattleInfoCallback & battle, const CSpell & spell,
		const battle::Target & target) const;
	/// Anointed Ranks marker, Frost Mantle and Sermon after an accepted hero cast.
	void completeCastleSpecialtyCast(const CBattleInfoCallback & battle, const BattleAction & ba,
		const CGHeroInstance & hero, const CSpell & spell, const CastleCastContext & context);
	/// Adela's next Order also grants its chosen prayer(s) to her Blessed stack, then clears the mark.
	void grantBenediction(const CBattleInfoCallback & battle, const BattleAction & ba,
		const std::vector<uint8_t> & prayerChoices);
	/// Orrin's Volley Command after an accepted Focus Fire!; no-op for every other commander.
	void performVolleyCommand(const CBattleInfoCallback & battle, BattleSide side);
	void castPassiveDivineMandate(const CBattleInfoCallback & battle, const BattleAction & issued, const HeroOrderState & order);
	void grantConsecratedPrayers(const CBattleInfoCallback & battle, const BattleAction & action, const HeroOrderState & order);
	void castDivineFury(const CBattleInfoCallback & battle, const battle::Unit * source,
		const battle::Unit * target, BattleSide issuingSide, bool ordinaryPrimaryCreatureAttack, bool underOrderAtStrike);
	bool doHeroCommandAction(const CBattleInfoCallback & battle, const BattleAction & ba);
	bool doDemonicGatingAction(const CBattleInfoCallback & battle, const BattleAction & ba);
	bool doWalkAction(const CBattleInfoCallback & battle, const BattleAction & ba);
	bool doWaitAction(const CBattleInfoCallback & battle, const BattleAction & ba);
	bool doDefendAction(const CBattleInfoCallback & battle, const BattleAction & ba);
	bool applyDefendStance(const CBattleInfoCallback & battle, const CStack * stack, bool voluntary, bool holding = true);
	bool validatePostMoveAction(const CBattleInfoCallback & battle, const BattleAction & ba, const CStack * stack);
	void finishUnifiedWalkActivation(const CBattleInfoCallback & battle, uint32_t stackNumber,
		const BattleHex & startingPosition, bool requestedStationary, bool allowContinuation);
	void clearMovedThisActivation(const CBattleInfoCallback & battle, uint32_t stackNumber);
	bool doAttackAction(const CBattleInfoCallback & battle, const BattleAction & ba, bool allowPursuitContinuation,
		dreadCavalryAction::Context & dreadCavalry);
	bool doMeleeActionWithContinuation(const CBattleInfoCallback & battle, const BattleAction & ba, bool allowPursuitContinuation);
	MeleeReturnResult returnAfterMeleeStrike(const CBattleInfoCallback & battle, const BattleAction & ba, const CStack * stack,
		const battle::Target & target, BattleHex startingPos, int beforeAttackSpeed, int movementSpent, bool reducedBudget, const battle::Unit * victim);
	void finishMeleeMovement(const CBattleInfoCallback & battle, const BattleAction & ba,
		int beforeAttackSpeed, int movementSpent, bool destroyedEnemy,
		bool allowPursuitContinuation, dreadCavalryAction::Context & dreadCavalry);
	bool doWalkAndSpellcastAction(const CBattleInfoCallback & battle, const BattleAction & ba);
	bool doShootAction(const CBattleInfoCallback & battle, const BattleAction & ba, bool allowPursuitContinuation);
	bool doShootActionCore(const CBattleInfoCallback & battle, const BattleAction & ba, bool allowPursuitContinuation);
	bool performPendingRangedFollowUp(const CBattleInfoCallback &, const CStack *, const CStack *, BattleHex, BattleSide, bool);
	void performRelentlessBarrage(const CBattleInfoCallback &, const CStack *, const CStack *, BattleHex, int,
		RelentlessAssaultActionContext &, RainOfArrowsAction &);
	bool doCatapultAction(const CBattleInfoCallback & battle, const BattleAction & ba);
	bool doUnitSpellAction(const CBattleInfoCallback & battle, const BattleAction & ba);
	bool doHealAction(const CBattleInfoCallback & battle, const BattleAction & ba);
	bool doFirstAidTentAction(const CBattleInfoCallback & battle, const CStack * tent, const battle::Target & target);

	bool dispatchBattleAction(const CBattleInfoCallback & battle, const BattleAction & ba, bool allowPursuitContinuation);
	bool makeBattleActionImpl(const CBattleInfoCallback & battle, const BattleAction & ba,
		bool * masterGateActivationContinuationOut = nullptr, bool voluntary = true);
	void removeBonuses(const CBattleInfoCallback & battle, const battle::Unit * stack, BonusList bonuses);

public:
	bool resolveOpportunityAttacksOnLeave(const CBattleInfoCallback & battle, const CStack * mover,
		BattleHex fromPos, BattleHex toPos, std::set<uint32_t> & alreadyStruck, bool crossesOccupiedHex);
	bool resolveForcedDisplacementSteps(const CBattleInfoCallback & battle, const CStack * mover,
		BattleHex destination, BattleDisplacementCause cause);
	explicit BattleActionProcessor(BattleProcessor * owner, CGameHandler * newGameHandler);

	void processBattleEventTriggers(const CBattleInfoCallback & battle, CombatEventType event, const battle::Unit * target, const battle::Unit * secondary, const CombatEventPayload & payload = CombatEventPayload());

	bool makeAutomaticBattleAction(const CBattleInfoCallback & battle, const BattleAction & ba);
	bool makePlayerBattleAction(const CBattleInfoCallback & battle, PlayerColor player, const BattleAction & ba,
		BattleAction * effectiveActionOut = nullptr, bool * masterGateActivationContinuationOut = nullptr);
};
