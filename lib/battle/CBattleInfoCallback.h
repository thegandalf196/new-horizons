/*
 * CBattleInfoCallback.h, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#pragma once

#include "NewHorizonsAerialSupremacy.h"
#include <vcmi/spells/Magic.h>

#include <cstdint>
#include <cstddef>
#include <functional>

#include "ReachabilityInfo.h"
#include "BattleMovementQuery.h"
#include "BattleAttackInfo.h"
#include "RelentlessAssaultState.h"
#include "HeroCommand.h"
#include "FocusFireState.h"
#include "LuckStrikesSpent.h"
#include "BattleUnitTurnReason.h"
#include "ReducedExtraActivationState.h"
#include "ArmorerDefiantState.h"
#include "NewHorizonsWarMachines.h"
#include "BattleDisplacementCause.h"
#include "BattleRangedShotPreview.h"
#include "ShootingRange.h"
#include "../entities/creature/NewHorizonsCreatureCategoryRules.h"
#include "../spells/SpellCostBreakdown.h"
#include "../bonuses/Bonus.h"
#include "../entities/hero/NewHorizonsLeadership.h"

class CGHeroInstance;
namespace newHorizonsQuartermaster { enum class Perk : uint8_t; }
class CStack;
class BattleInfo;
class ISpellCaster;
class SpellCastEnvironment;
class ServerCallback;
class CSpell;
struct CObstacleInstance;
class IBonusBearer;
class PossiblePlayerBattleAction;
struct DamageAttackInfo;
namespace nativeDamage { struct PreparedUnit; }
struct DamagePayloadPreparation;

namespace battle { struct MeleeContactFootprint; }

namespace vstd
{
class RNG;
}

namespace spells
{
	class Caster;
	class Spell;

	namespace effects
	{
		struct SpellEffectValue;
	}
}

struct DLL_LINKAGE AttackableTiles
{
	/// Hexes on which only hostile units will be targeted
	BattleHexArray hostileCreaturePositions;
	/// for Dragon Breath, hexes on which both friendly and hostile creatures will be targeted
	BattleHexArray friendlyCreaturePositions;
	/// for animation purposes, if any of targets are on specified positions, unit should play alternative animation
	BattleHexArray overrideAnimationPositions;
};

/// Read-only Morale snapshot separating its calculated value from any active combat floor.
struct DLL_LINKAGE BattleMoraleInfo
{
	int32_t real = 0;
	int32_t effective = 0;
	int32_t standardBearerBonus = 0;
	int32_t firstRoundModifier = 0;
	int32_t steadfastAdjustment = 0;
	int32_t espritDeCorpsAdjustment = 0;
	bool commandingPresenceFloorApplied = false;
	bool furyUnboundFloorApplied = false;
};

/// Detached First Aid result, separating ordinary healing from permanent casualty restoration.
struct DLL_LINKAGE FirstAidHealingPreview
{
	int64_t survivorHealedHP = 0;
	int64_t restoredHP = 0;
	int32_t restoredCount = 0;
	/// Arcane Ward Tent: removes a harmful spell effect and returns this much Mana.
	bool intrinsicCleanse = false;
	int32_t mana = 0;
	/// Mire Coven Lodge buff or Shaman's Yurt tonic.
	bool usefulRider = false;

	int64_t totalHealedHP() const
	{
		return survivorHealedHP + restoredHP;
	}
};

struct DLL_LINKAGE BattleClientInterfaceData
{
	std::vector<SpellID> creatureSpellsToCast;
	ui8 tacticsMode;
};

struct DLL_LINKAGE ForcedAction {
	EActionType type = EActionType::NO_ACTION;
	BattleHex position;
	const battle::Unit * target = nullptr;
};

using SpellEffectValUptr = std::unique_ptr<spells::effects::SpellEffectValue>;

namespace heroCommands
{
enum class TargetRejection
{
	NONE, UNAVAILABLE, TARGET_COUNT, NO_STACK, NOT_LIVING, TARGET_UNAVAILABLE, FRIENDLY_REQUIRED,
	ENEMY_REQUIRED, ORDINARY_REQUIRED, INVULNERABLE, NO_FOCUS_RECIPIENT,
	NO_MELEE_RECIPIENT, SAME_STACK, NOT_ADJACENT, NO_ADJACENT_WARD, ACTIVATION_UNSPENT, NO_RECIPIENT,
	/// Second Wind: not the same stack two rounds running.
	RECENT_SECOND_WIND
};
}

class DLL_LINKAGE CBattleInfoCallback : public virtual CBattleInfoEssentials
{
public:
	/// Shared live/projected Leadership readout; original-army composition is frozen.
	/// An enemy stack's efficiency is readable: it is part of the damage it deals.
	virtual newHorizonsHeroes::LeadershipStackReadout battleLeadershipReadout(const battle::Unit * unit) const;

	/// Empty for invalid, absent or hidden sides. Provider dispatch occurs only
	/// after visibility admission; projected providers must not use native values.
	TConstBonusListPtr battleGetHeroBonuses(BattleSide side, const CSelector & selector, bool unstacked = false) const;
	/// Actual visible hero Morale, including derived sources, limits and hero flags; no rolls.
	int battleGetHeroMorale(BattleSide side) const;
	/// Battle snapshot only; never falls back to world or installed settings.
	std::optional<newHorizonsCreatures::CreatureCategoryView> battleGetCreatureCategory(CreatureID creature) const;
	/// Whether a living, actual defensive tower is controlled by the saved Fortification Engineer perk.
	bool battleCanUseFortificationEngineer(const battle::Unit * turret) const;
	/// Whether this active Ballista has an earned ranged follow-up allowance.
	bool battleHasPendingRangedFollowUp(const battle::Unit * unit) const;
	/// Snapshot of one side's once-per-combat reduced activation allowance.
	ReducedExtraActivationState battleGetReducedExtraActivationState(BattleSide side) const;
	/// Output percentage for the unit currently carrying a reduced activation identity.
	bool battleHasPendingDreadCavalry(const battle::Unit * unit) const;
	int battleGetDreadCavalryDamagePercent(const battle::Unit * unit) const;
	int battleGetDreadCavalryMovementRemaining(const battle::Unit * unit) const;
	int32_t battleGetActivationOutputPercent(const battle::Unit * unit) const;
	bool battleIsMoraleExtraActivation(const battle::Unit * unit) const;
	int32_t battleGetDirectActivationOutputPercent(const BattleAttackInfo & info) const;
	/// First Aid Tent raw healing after activation output modifiers, before target HP caps.
	int64_t battleGetFirstAidHealingOutput(const battle::Unit * healer) const;
	int64_t battleGetFirstAidCreatureHealingOutput(const battle::Unit * healer, const battle::Unit * target, int treatmentPercent = 100) const;
	bool battleHasWarMachinesPerk(const battle::Unit * machine, const std::string & perk) const;
	/// Quartermaster Tent/Cart perk of the machine's commanding hero (or its legacy War Machines identity).
	bool battleHasQuartermasterPerk(const battle::Unit * machine, newHorizonsQuartermaster::Perk perk) const;
	bool battleCanRepairWarMachine(const battle::Unit * healer, const battle::Unit * target) const;
	FirstAidStructureRepairPreview battleGetFirstAidStructureRepairPreview(
		const battle::Unit * healer, EWallPart part) const;
	BreachmakerPreview battleGetBreachmakerPreview(const battle::Unit * attacker,
		EWallPart part, int32_t finalDamage) const;
	bool battleCanHealWithFirstAidTent(const battle::Unit * healer, const battle::Unit * target) const;
	int64_t battleGetBattlefieldMedicRestorationBudget(const battle::Unit * healer, const battle::Unit * target) const;
	FirstAidHealingPreview battleGetFirstAidHealingPreview(const battle::Unit * healer, const battle::Unit * target, int treatmentPercent = 100) const;
	const battle::Unit * battleGetFirstAidTriageTarget(const battle::Unit * healer, const battle::Unit * primary) const;
	/// Raw Catapult structural output after activation modifiers, before wall HP caps.
	int32_t battleGetCatapultStructuralDamage(const battle::Unit * attacker, int32_t hitQuality = 1) const;
	/// Whether the earned shot can currently be used against at least one legal enemy.
	bool battleCanTakeRangedFollowUp(const battle::Unit * unit) const;
	/// Saved final damage multiplier for a pending Ballista shot, or 100 when none applies.
	int battleGetRangedFollowUpDamagePercent(const battle::Unit * unit) const;
	std::vector<SpellSchool> battleGetActiveSpellSchools() const;
	std::vector<SpellSchool> battleGetSpellSchools(SpellID spell) const;
	int battleGetSpellLevel(SpellID spell) const;
	bool battleUsesHeroCommands() const;
	bool battleCanUseHeroCommand(BattleSide side, HeroCommand command) const;
	bool battleCanBeginHeroCommand(BattleSide side, HeroCommand command) const;
	/// Living controlled shooter eligibility shared by Focus Fire and issuance recipient snapshots.
	bool battleIsFocusFireRecipient(const battle::Unit * unit, BattleSide side) const;
	/// Shared real/hypothetical ammunition policy, including the off-field bank artifact.
	bool battleUnitHasAmmoCart(const battle::Unit * unit) const;
	/// Effective spell resistance, including allied aura and the saved New Horizons cap.
	int battleGetMagicResistance(const battle::Unit * unit) const;
	int battleGetMagicResistanceBasisPoints(const battle::Unit * unit) const;
	/// Real and effective Morale, including dynamic bonuses and the applied floor reason.
	BattleMoraleInfo battleGetMoraleInfo(const battle::Unit * unit) const;
	/// Effective Morale for the current battle, including dynamic Standard Bearer adjacency.
	int battleGetMorale(const battle::Unit * unit) const;
	/// Whether one saved Order state still benefits this living unit, independent of its perk provider.
	bool battleOrderBenefitAppliesTo(const HeroOrderState & state, BattleSide side,
		const battle::Unit * unit) const;
	/// Whether the current controller's Commanding Presence currently floors this unit's Morale.
	bool battleHasCommandingPresence(const battle::Unit * unit) const;
	/// Flat Creature Attack/Defense from an active Veteran Commander benefit.
	int battleWarfareStatBonus(const battle::Unit * unit) const;
	/// The stance in force; known to both sides. NONE without a hero or without Order rules.
	HeroCommand battleGetStance(BattleSide side) const;
	/// What a stance or an Order gives, and what a stance costs, with the hero's actual numbers: of the
	/// command in force this round, else as if the hero chose it now. `target` is the friendly stack that a
	/// stance or an Order for one friendly stack would help, or the enemy of Focus Fire; without it the
	/// strength that single stacks draw from Warcasting is left out. Empty if the hero is hidden or the
	/// rules lack the command. Whether it may be chosen at all: battleCanBeginHeroCommand and
	/// battleGetHeroOrderTargetRejection.
	std::optional<heroCommands::CommandValues> battleGetCommandValues(BattleSide side, HeroCommand command,
		uint32_t target = HeroOrderState::INVALID_UNIT_ID) const;
	/// The percentage that this stance or Order of the hero gives to one stack. Damage, queries and the AI
	/// all read this one.
	int battleHeroCommandPercent(const CGHeroInstance * hero, const HeroOrderState & order, uint32_t recipient) const;
	/// Exact read-only captured formula seam for live damage and AI branches.
	int battleSecondWindPercent(BattleSide side, const HeroOrderState & order, uint32_t recipient, bool crown = false) const;
	/// Effective turn-start FEARFUL chance after the current controller's Fearless protection.
	int battleGetFearChance(const battle::Unit * affected) const;
	bool battleCanConfirmHeroCommand(BattleSide side, HeroCommand command, uint32_t targetUnitId) const;
	std::vector<uint32_t> battleGetHeroCommandTargets(BattleSide side, HeroCommand command) const;
	std::optional<FocusFireState> battlePrepareFocusFireState(BattleSide side, uint32_t targetUnitId) const;
	std::optional<FocusFireState> battleGetFocusFireState(BattleSide side) const;
	/// Effective Luck for this strike; leaves displayed/static unit bonuses unchanged.
	/// Threshold checks may exclude Serendipity's trigger-chance-only +1.
	/// `spent` names what earlier strikes of the same attack used up, for a forecast.
	int battleGetAttackLuck(const battle::Unit * attacker, const battle::Unit * target, bool shooting,
		bool includeChanceOnlySerendipity = true, const LuckStrikesSpent & spent = {}) const;
	bool battleCanUsePerfectMoment(const battle::Unit * attacker, const battle::Unit * target = nullptr,
		bool shooting = false) const;
	bool battleCanUseCounterBattery(const battle::Unit * attacker) const;
	bool battleIsCounterBatteryMachineTarget(const battle::Unit * attacker, const battle::Unit * target) const;
	bool battleHasCounterBatteryMachineTarget(const battle::Unit * attacker) const;
	bool battleCounterBatteryControlsMachineTargetsOnly(const battle::Unit * attacker) const;
	/// Current action controller's unspent token; no natural-Luck or active-unit threshold.
	bool battleCanUsePerfectFortune(const battle::Unit * attacker, const battle::Unit * target = nullptr,
		bool shooting = false) const;
	/// Pre-strike eligibility only. Consumers retain this answer through projected casualties.
	bool battleCanTriggerPerfectFortune(const BattleAttackInfo & attack) const;
	bool battleCanTriggerCleave(const battle::Unit * attacker) const;
	bool battleCanTriggerNoQuarter(const BattleAttackInfo & attack) const;
	/// `current`: a unit as a forecast's walk has it now, when it plays copies of the units.
	const battle::Unit * battleSelectCleaveTarget(const battle::Unit * attacker, const battle::Unit * destroyed,
		const std::function<const battle::Unit *(const battle::Unit *)> & current = nullptr) const;
	int battleSylvanTacticsSpeed(const battle::Unit * unit, int turn = 0) const;
	int battleSylvanTacticsInitiativePercent(const battle::Unit * unit) const;
	int battleFortuneSpeed(const battle::Unit * unit) const;
	/// Threshold-based Bloodrage Speed and retaliation bonuses for the current controller.
	int battleBloodrageSpeed(const battle::Unit * unit) const;
	int battleBloodrageRetaliations(const battle::Unit * unit) const;
	/// Saved Rage Through Pain increment for the unit's current controlling side.
	int battleBloodragePainIncrement(const battle::Unit * unit) const;
	bool battleBeginsActivation(const battle::Unit * unit, BattleUnitTurnReason reason) const;
	std::vector<uint32_t> battleFortuneAdjacentFriends(const battle::Unit * unit) const;
	/// Expected luck damage used by the AI, without consuming RNG.
	int64_t battleExpectedLuckDamage(const BattleAttackInfo & attack) const;
	/// All active Order snapshots for the side, newest issued last.
	virtual std::vector<HeroOrderState> battleGetHeroOrderStates(BattleSide side) const;
	/// One active Order snapshot by command identity.
	virtual std::optional<HeroOrderState> battleGetHeroOrderState(BattleSide side, HeroCommand command) const;
	/// Compatibility projection of the newest active Order snapshot.
	virtual std::optional<HeroOrderState> battleGetHeroOrderState(BattleSide side) const;
	/// Current cumulative physical creature damage percentage for the unit's side.
	int battleGetBloodrageDamagePercent(const battle::Unit * unit) const;
	/// Bloodrage attack damage, including Blood Scent when this target is below half maximum HP.
	int battleGetBloodrageDamagePercent(const battle::Unit * attacker, const battle::Unit * defender) const;
	/// Projectable side-local Relentless Assault state; hypothetical battles override this view.
	virtual const RelentlessAssaultState & battleGetRelentlessAssaultState(BattleSide side) const;
	/// Additive Expert Offense streak damage for an ordinary primary target.
	int battleGetRelentlessAssaultDamagePercent(const battle::Unit * attacker,
		const battle::Unit * primaryTarget) const;
	/// True for an ordinary hostile melee blow delivered from behind the defender.
	bool battleIsShroudFlankingAttack(const BattleAttackInfo & attack) const;
	/// Current positional melee engagement, independent of FLANK Order hit history.
	double battleDeepFlankDamagePercent(const BattleAttackInfo & attack) const;
	int battleShroudMeleeContactSideCount(const BattleAttackInfo & attack) const;
	int battleEncircledDoomDamagePercent(const BattleAttackInfo & attack) const;
	/// Whether an accepted non-flying Ghost Walk route crosses a living hostile footprint
	/// while the current controlling hero has Night Prowler.
	bool battleNightProwlerCrossesEnemy(const battle::Unit * mover, const BattleHexArray & committedPath) const;
	/// Whether a living creature stack is protected by an allied formation at the
	/// attack's projected defender position (or its current position when omitted).
	bool battleHasFormationFightingProtection(const battle::Unit * defender,
		const BattleHex & assumedPosition = BattleHex::INVALID) const;
	/// Whether Armorer Bastion can reduce the next physical creature attack against this unit.
	bool battleHasBastionProtection(const battle::Unit * defender) const;
	/// Expert Shroud flanks deny the defender's normal retaliation.
	bool battleShroudDeniesRetaliation(const BattleAttackInfo & attack) const;
	bool battleCanUseDefiant(const BattleAttackInfo & attack, newHorizonsArmorer::DefiantDenialCause cause) const;
	/// Current otherwise-eligible ordinary counter; no inferred triggering-hit history.
	bool battleCanUseGazeDefiant(const battle::Unit * opponent, const battle::Unit * retaliator, bool ranged,
		const newHorizonsAerialSupremacy::Excursion * aerial = nullptr) const;
	bool battleHasMagicalRetaliationBlock(const battle::Unit * attacker) const;
	/// Validates target coverage and snapshots all transient state for a canonical Order.
	std::optional<HeroOrderState> battlePrepareHeroOrderState(BattleSide side, HeroCommand command,
		const std::vector<uint32_t> & targetUnitIds) const;
	/// Same read-only validation as preparation (legacy Focus Fire uses its own
	/// preparation API); Protect's first stage requires a legal adjacent Ward.
	heroCommands::TargetRejection battleGetHeroOrderTargetRejection(BattleSide side, HeroCommand command,
		const std::vector<uint32_t> & targetUnitIds, bool selectingProtector = false) const;
	/// Returns the actual melee defender after a valid Protect interception, without consuming it.
	const battle::Unit * battleResolveHeroOrderTarget(const battle::Unit * attacker,
		const battle::Unit * defender, bool shooting) const;
	/// Number of melee attacks Protect can redirect for this saved hero snapshot.
	/// Ordinary Protect allows one; an active Shield Master perk allows two.
	int battleHeroOrderProtectInterceptionLimit(BattleSide side) const;
	/// Returns true only for an eligible unit still occupying its unbroken Hold anchor.
	/// Deterministic current-controller protection; animation and hostility do not classify the cause.
	bool battleIsForcedDisplacementImmune(const battle::Unit * unit, BattleDisplacementCause cause) const;
	/// One endpoint, complete ordinary footprint and protection, without state mutation or RNG.
	bool battleCanForciblyDisplace(const battle::Unit * unit, const BattleHex & destination,
		BattleDisplacementCause cause) const;
	bool battleIsHoldTheLineRecipient(const HeroOrderState & state, const battle::Unit * unit) const;
	/// Saved Iron Discipline reduction for an anchored, unbroken Hold recipient.
	int battleGetHoldTheLineMagicalReductionBasisPoints(const battle::Unit * unit) const;
	/// Independent Magical Damage Reduction supplied by the target's current controlling hero.
	/// Returns zero outside the saved New Horizons multiplicative-MDR profile.
	virtual int battleGetPerkMagicalReductionBasisPoints(const battle::Unit * unit) const;
	/// Whether this saved battle uses the New Horizons multiplicative magical-damage rules.
	bool battleUsesNewHorizonsMultiplicativeMDR() const;
	/// Returns whether Brace is armed for this defender and this qualifying incoming attack.
	bool battleCanTriggerHeroOrderBrace(const battle::Unit * attacker, const battle::Unit * defender,
		int movementDistance, bool shooting, bool counter) const;
	/// Distinct side used by a melee attack against a Flank target, or zero when not adjacent.
	/// Optional positions let forecasts use the same footprint geometry as the proposed attack.
	uint8_t battleHeroOrderFlankSide(const battle::Unit * attacker, const battle::Unit * defender,
		const BattleHex & attackerPosition = BattleHex::INVALID,
		const BattleHex & defenderPosition = BattleHex::INVALID) const;
	/// Exact ordinary melee damage-percent contribution from an active Flank Order for this attack.
	/// Uses proposed positions when supplied and performs no state mutation.
	int battleHeroOrderFlankMeleeDamagePercent(const BattleAttackInfo & attack) const;
	/// Flank's per-additional-side bonus for this hero snapshot (Encirclement changes 4% to 7%).
	int battleHeroOrderFlankAdditionalSidePercent(BattleSide side) const;
	int battleHeroOrderFlankAdditionalSidePercent(BattleSide side,
		int divineMandateEfficiencyBonusPercent) const;
	/// Target liveness/hostility, not permission to issue again or a promise of available shots.
	bool battleIsFocusFireTargetActive(BattleSide side) const;
	bool battleIsTargetedRangedCommand(const battle::Unit * attacker, const battle::Unit * defender,
		bool shooting, bool secondaryAttack = false) const;
	int battleTargetedRangedCommandPercent(const battle::Unit * attacker, const battle::Unit * defender,
		bool shooting, bool secondaryAttack = false) const;
	HeroCommand battleGetActiveDoctrine(BattleSide side) const;
	HeroCommand battleGetActiveOrder(BattleSide side) const;
	const scripting::Pool & getScriptContextPool() const override;
	std::optional<BattleSide> battleIsFinished() const override; //return none if battle is ongoing; otherwise the victorious side (0/1) or 2 if it is a draw

	std::vector<std::shared_ptr<const CObstacleInstance>> battleGetAllObstaclesOnPos(const BattleHex & tile, bool onlyBlocking = true) const override;
	std::vector<std::shared_ptr<const CObstacleInstance>> getAllAffectedObstaclesByStack(const battle::Unit * unit, const BattleHexArray & passed) const override;
	//Handle obstacle damage here, requires SpellCastEnvironment
	bool handleObstacleTriggersForUnit(SpellCastEnvironment & spellEnv, const battle::Unit & unit, const BattleHexArray & passed = {}) const;
	/// Apply standing hazards without treating continued Quicksand occupation as a new entry.
	bool handleStationaryObstacleTriggersForUnit(SpellCastEnvironment & spellEnv, const battle::Unit & unit) const;
	/// Existing visible landing hazards, evaluated through the supplied hypothetical callback.
	bool evaluateLandingObstacleTriggersForUnit(ServerCallback & server, const battle::Unit & unit) const;
	/// Trigger hazards on crossed footprints while the stack remains at its last
	/// legal position (used when a friendly occupied transit tile cannot be a
	/// committed movement segment endpoint).
	bool handleObstacleTriggersForUnitAtPositions(SpellCastEnvironment & spellEnv, const battle::Unit & unit,
		const BattleHexArray & positions, const BattleHexArray & passed = {}) const;

	const CStack * battleGetStackByPos(const BattleHex & pos, bool onlyAlive = true) const;

	const battle::Unit * battleGetUnitByPos(const BattleHex & pos, bool onlyAlive = true) const override;

	///returns all alive units excluding turrets
	battle::Units battleAliveUnits() const;
	///returns all alive units from particular side excluding turrets
	battle::Units battleAliveUnits(BattleSide side) const;

	void battleGetTurnOrder(std::vector<battle::Units> & out, const size_t maxUnits, const int maxTurns, const int turn = 0, BattleSide lastMoved = BattleSide::NONE, bool includeRapidResponse = true, bool includeSeizeInitiative = true) const;

	///returns reachable hexes (valid movement destinations), DOES contain stack current position (lite version)
	BattleHexArray battleGetAvailableHexes(const battle::Unit * unit, bool obtainMovementRange) const;
	BattleHexArray battleGetAvailableHexes(const ReachabilityInfo & cache, const battle::Unit * unit, bool obtainMovementRange) const;

	//returns hexes the unit can occupy, obtainMovementRange ignores tactics mode (for double-wide units includes both head and tail)
	BattleHexArray battleGetOccupiableHexes(const battle::Unit * unit, bool obtainMovementRange) const;
	BattleHexArray battleGetOccupiableHexes(const BattleHexArray & availableHexes, const battle::Unit * unit) const;
	//returns from which hex the attacker would attack the target from given direction; INVALID if not possible; the hex may be inccessible
	BattleHex fromWhichHexAttack(const battle::Unit * attacker, const BattleHex & target, const BattleHex::EDir & direction, bool allowLongWeapon = true) const;

	//returns to which hex the (head of) unit would move to occupy position (possibly by tail)
	BattleHex toWhichHexMove(const battle::Unit * unit, const BattleHex & position) const;
	BattleHex toWhichHexMove(const BattleHexArray & availableHexes, const battle::Unit * unit, const BattleHex & position) const;

	//return true iff attacker move towards and attack position from direction (spatial reasoning only)
	bool battleCanAttackHex(const battle::Unit * attacker, const BattleHex & position, const BattleHex::EDir & direction) const;
	bool battleCanAttackHex(const BattleHexArray & availableHexes, const battle::Unit * attacker, const BattleHex & position, const BattleHex::EDir & direction) const; //reuse availableHexes on multiple calls
	bool battleCanAttackHex(const battle::Unit * attacker, const BattleHex & position) const; //check all directions
	bool battleCanAttackHex(const BattleHexArray & availableHexes, const battle::Unit * attacker, const BattleHex & position) const; //reuse availableHexes on multiple calls

	virtual int battleGetSurrenderCost(const PlayerColor & Player) const; //returns cost of surrendering battle, -1 if surrendering is not possible
	ReachabilityInfo::TDistances battleGetDistances(const battle::Unit * unit, const BattleHex & assumedPosition) const;
	BattleHexArray battleGetAttackedHexes(const battle::Unit * attacker, const BattleHex & destinationTile, const BattleHex & attackerPos = BattleHex::INVALID) const;
	bool isEnemyUnitWithinSpecifiedRange(const BattleHex & attackerPosition, const battle::Unit * defenderUnit, unsigned int range) const;
	bool isHexWithinSpecifiedRange(const BattleHex & attackerPosition, const BattleHex & targetPosition, unsigned int range) const;

	std::pair< BattleHexArray, int > getPath(const BattleHex & start, const BattleHex & dest, const battle::Unit * stack) const;

	virtual bool battleCanTargetEmptyHex(const battle::Unit * attacker) const; //determines of stack with given ID can target empty hex to attack - currently used only for SPELL_LIKE_ATTACK shooting
	bool battleCanAttackUnit(const battle::Unit * attacker, const battle::Unit * target) const; //determines if attacker can attack target (no spatial reasoning)
	/// Direct player action legality, using the action controller while preserving physical allegiance elsewhere.
	bool battleCanAttackUnitAction(const battle::Unit * attacker, const battle::Unit * target) const;
	/// Legal move-then-shoot destinations for Skirmisher, limited to half the unit's current movement.
	BattleHexArray battleGetSkirmisherTargetHexes(const battle::Unit * attacker) const;
	BattleHexArray battleGetSkirmisherAttackFromHexes(const battle::Unit * attacker, const BattleHex & targetHex,
		ReachabilityInfo::TDistances * distances = nullptr) const;
	/// Exact legality test for a player-selected Skirmisher firing destination.
	bool battleCanSkirmisherAttackFromHex(const battle::Unit * attacker, const BattleHex & targetHex, const BattleHex & attackFromHex) const;
	bool battleCanShoot(const battle::Unit * attacker, const BattleHex & dest) const; //determines if stack with given ID shoot at the selected destination
	/// battleCanShoot at `dest` with `defender` standing there, such as a unit's state after a move it has not made yet.
	bool battleCanShootUnit(const battle::Unit * attacker, const battle::Unit * defender, const BattleHex & dest) const;
	bool battleOverwatchReady(const battle::Unit * shooter) const;
	/// Strict outside-to-inside entry, evaluated using the mover's proposed
	/// footprint. Instant relocation and movement cause are handled by callers.
	bool battleCanOverwatch(const battle::Unit * shooter, const battle::Unit * mover,
		const BattleHex & from, const BattleHex & to, bool crossesOccupiedHex = false) const;
	std::vector<uint32_t> battleGetOverwatchReactors(const battle::Unit * mover,
		const BattleHex & from, const BattleHex & to, bool crossesOccupiedHex = false) const;
	/// Direct player shot legality, using the action controller rather than changing damage/effect relationships.
	bool battleCanShootAction(const battle::Unit * attacker, const BattleHex & dest) const;
	bool battleCanShoot(const battle::Unit * attacker) const; //determines if stack with given ID shoot in principle
	/// What an ordinary shot by `shooter`, standing at `origin`, would do to a unit on `target`:
	/// full strength, reduced by the distance, wall or adjacent-target rules exactly as the damage
	/// calculation reduces it, or impossible. `origin` may be a hex the shooter has not moved to:
	/// a detached copy stands there and the battle is not changed; the hexes the shooter would
	/// leave count as empty. An empty `target` holds a hypothetical single-hex hostile unit with
	/// no protection of its own, which engages the shooter if it stands adjacent.
	battle::RangedShotPreview battleRangedShotPreview(const battle::Unit & shooter, const BattleHex & origin,
		const BattleHex & target) const;
	bool isLongWeaponAttack(const battle::Unit * attacker, const battle::Unit * defender) const;
	/// Forecast a moved actor without treating its vacated footprint as a corridor blocker.
	bool isLongWeaponAttack(const battle::Unit * attacker, const battle::Unit * defender,
		const BattleHex & attackerPosition) const;
	//hexes of the defender that the attacker can reach in melee; empty if no melee attack is possible
	BattleHexArray meleeAttackHexes(const battle::Unit * attacker, const battle::Unit * defender, const BattleHex & attackerPos = BattleHex::INVALID, const BattleHex & defenderPos = BattleHex::INVALID) const;
	bool isMeleeAttackPossible(const battle::Unit * attacker, const battle::Unit * defender, const BattleHex & attackerPos = BattleHex::INVALID, const BattleHex & defenderPos = BattleHex::INVALID) const;
	/// Adjacency OR the attacker's Long Reach distance; adjacency-only callers should keep using isMeleeAttackPossible.
	bool isMeleeAttackPossibleWithLongReach(const battle::Unit * attacker, const battle::Unit * defender,
		const BattleHex & attackerPos = BattleHex::INVALID, const BattleHex & defenderPos = BattleHex::INVALID) const;
	bool battleIsUnitBlocked(const battle::Unit * unit) const; //returns true if there is neighboring enemy stack
	battle::Units battleAdjacentUnits(const battle::Unit * unit) const;

	/// Attacker-side base range before target defenses, with no RNG or mutations.
	virtual DamageRange battleAttackBaseDamageRange(const BattleAttackInfo & info) const;
	virtual DamageEstimation calculateDmgRange(const BattleAttackInfo & info) const;
	/// Optional immutable AI probe inputs. The default/native world has none;
	/// caller must discard preparation before any branch mutation.
	virtual const nativeDamage::PreparedUnit * preparedUnitDamageFacts(const battle::Unit &, bool shooting) const
	{
		return nullptr;
	}
	/// Owning immutable Order lease. Null means unavailable, including unknown
	/// knowledge; an admitted empty collection has a non-null owning lease.
	virtual std::shared_ptr<const std::vector<HeroOrderState>> preparedHeroOrderStates(BattleSide) const
	{
		return nullptr;
	}
	/// Internal immutable getter-chain proof, never authority or policy knowledge.
	virtual bool hasCanonicalDamageQuerySources(size_t remaining = 512, const BattleInfo * expected = nullptr) const;

	/// estimates damage dealt by attacker to defender;
	/// only non-random bonuses are considered in estimation
	/// returns pair <min dmg, max dmg>
	DamageEstimation battleEstimateDamage(const BattleAttackInfo & bai, DamageEstimation * retaliationDmg = nullptr) const;
	DamageEstimation battleEstimateDamage(const battle::Unit * attacker, const battle::Unit * defender, const BattleHex & attackerPosition, DamageEstimation * retaliationDmg = nullptr) const;
	DamageEstimation battleEstimateDamage(const battle::Unit * attacker, const battle::Unit * defender, int getMovementRange, DamageEstimation * retaliationDmg = nullptr) const;

	/// preview of damage / restored HP and units killed or raised/summoned for given parameters
	/// returns hpDelta and unitsDelta
	SpellEffectValUptr getSpellEffectValue(const CSpell * spell, const spells::Caster * caster, const spells::Mode spellMode, const BattleHex & targetHex) const;

	/// damage estimation for spell-like-attack case, eg. Death Cloud
	DamageEstimation estimateSpellLikeAttackDamage(const battle::Unit * shooter, const CSpell * spell,const BattleHex & aimHex) const;

	int64_t getFirstAidHealValue(const CGHeroInstance * owner, const battle::Unit * target) const;

	bool battleIsInsideWalls(const BattleHex & from) const;
	bool battleHasPenaltyOnLine(const BattleHex & from, const BattleHex & dest, bool checkWall, bool checkMoat) const;
	bool battleHasDistancePenalty(const IBonusBearer * shooter, const BattleHex & shooterPosition, const BattleHex & destHex) const;
	/// The distance up to which a shot by `shooter` has no distance penalty in this battle.
	int battlePenaltyFreeDistance(const IBonusBearer * shooter) const;
	/// The live Range of a unit in this battle, with its hero's and the battle's modifiers.
	battle::ShootingRange battleShootingRange(const battle::Unit * shooter) const;
	bool battleHasWallPenalty(const IBonusBearer * shooter, const BattleHex & shooterPosition, const BattleHex & destHex) const;
	bool battleHasShootingPenalty(const battle::Unit * shooter, const BattleHex & destHex) const;

	BattleHex wallPartToBattleHex(EWallPart part) const override;
	EWallPart battleHexToWallPart(const BattleHex & hex) const override; //returns part of destructible wall / gate / keep under given hex or -1 if not found
	bool isWallPartPotentiallyAttackable(EWallPart wallPart) const; // returns true if the wall part is potentially attackable (independent of wall state), false if not
	bool isWallPartAttackable(EWallPart wallPart) const override; // returns true if the wall part is actually attackable, false if not
	BattleHexArray getAttackableWallParts() const;

	si8 battleMinSpellLevel(BattleSide side) const; //calculates maximum spell level possible to be cast on battlefield - takes into account artifacts of both heroes; if no effects are set, 0 is returned
	si8 battleMaxSpellLevel(BattleSide side) const; //calculates minimum spell level possible to be cast on battlefield - takes into account artifacts of both heroes; if no effects are set, 0 is returned
	/// Returns battle-adjusted mana cost. listedCostMultiplier is applied to the
	/// spell's listed cost before stack-based reductions/increases.
	int32_t battleGetSpellCost(const spells::Spell * sp, const CGHeroInstance * caster,
		int32_t listedCostMultiplier = 1) const;
	/// Read-only ordered breakdown of the same cost. The follow-up flag is explicit so
	/// ordinary card costs are not confused with an eligible Metamagic follow-up.
	SpellCostBreakdown battleGetSpellCostBreakdown(const spells::Spell * sp, const CGHeroInstance * caster,
		int32_t listedCostMultiplier = 1) const;
	ESpellCastProblem battleCanCastSpell(const spells::Caster * caster, spells::Mode mode) const; //returns true if there are no general issues preventing from casting a spell
	/// Explicit spell identity admits only its exact callback-visible environmental trigger.
	ESpellCastProblem battleCanCastSpell(const spells::Caster * caster, spells::Mode mode, SpellID requestedSpell) const;

	/// Complete, uniformly weighted random-beneficial pool, without selecting an outcome or using RNG.
	virtual std::vector<SpellID> getAvailableBeneficialSpells(const battle::Unit * caster, const battle::Unit * target) const;
	/// Target-dependent random enchantments; hostile pools require explicit bonus opt-in.
	virtual std::vector<SpellID> getAvailableRandomCreatureSpells(const battle::Unit * caster, const battle::Unit * target) const;
	SpellID getRandomCreatureSpell(vstd::RNG & rand, const battle::Unit * caster, const battle::Unit * target) const;
	SpellID getRandomBeneficialSpell(vstd::RNG & rand, const battle::Unit * caster, const battle::Unit * target) const;
	SpellID getRandomCastedSpell(vstd::RNG & rand, const CStack * caster) const; //called at the beginning of turn for Faerie Dragon

	virtual std::vector<PossiblePlayerBattleAction> getClientActionsForStack(const CStack * stack, const BattleClientInterfaceData & data);
	PossiblePlayerBattleAction getCasterAction(const CSpell * spell, const spells::Caster * caster, spells::Mode mode) const;

	//convenience methods using the ones above
	bool isInTacticRange(const BattleHex & dest) const;
	bool isInTacticRange(const BattleHex & dest, const battle::Unit & unit) const;
	si8 battleGetTacticDist() const; //returns tactic distance for calling player or 0 if this player is not in tactic phase (for ALL_KNOWING actual distance for tactic side)

	AttackableTiles getPotentiallyAttackableHexes(
		const  battle::Unit* attacker,
		const  battle::Unit* defender,
		BattleHex destinationTile,
		BattleHex attackerPos,
		BattleHex defenderPos) const; //TODO: apply rotation to two-hex attacker

	AttackableTiles getPotentiallyAttackableHexes(
		const  battle::Unit * attacker,
		BattleHex destinationTile,
		BattleHex attackerPos) const;

	AttackableTiles getPotentiallyShootableHexes(const  battle::Unit* attacker, const BattleHex & destinationTile, const BattleHex & attackerPos) const;

	/// Validated contact geometry only; authoritative positions and damage anchors stay unchanged.
	std::pair<battle::Units, bool> getAerialAttackedBattleUnits(
		const newHorizonsAerialSupremacy::Excursion & excursion) const;

	battle::Units getAttackedBattleUnits(
		const battle::Unit* attacker,
		const  battle::Unit * defender,
		BattleHex destinationTile,
		bool rangedAttack,
		BattleHex attackerPos = BattleHex::INVALID,
		BattleHex defenderPos = BattleHex::INVALID) const; //calculates range of multi-hex attacks
	
	/// Units a multi-hex attack strikes besides its primary target, in battlefield hex order, and
	/// whether a custom hit animation is to be played. Ordered rather than a set, because who is hit
	/// first decides in which order their abilities react and how the rolls of the attack are drawn.
	std::pair<battle::Units, bool> getAttackedCreatures(const CStack* attacker, const BattleHex & destinationTile, bool rangedAttack, BattleHex attackerPos = BattleHex::INVALID) const;
	/// The same for an attack on `defender` standing at `defenderPos`, whoever stands on the hexes
	/// now, with the attacker's body at `attackerPos`: an attack after a move not made yet.
	std::pair<battle::Units, bool> getAttackedCreatures(const CStack * attacker, const battle::Unit & defender,
		const BattleHex & destinationTile, bool rangedAttack, BattleHex attackerPos, BattleHex defenderPos) const;
	bool isToReverse(const battle::Unit * attacker, const battle::Unit * defender, BattleHex attackerHex = BattleHex::INVALID, BattleHex defenderHex = BattleHex::INVALID) const; //determines if attacker standing at attackerHex should reverse in order to attack defender

	ReachabilityInfo getReachability(const battle::Unit * unit) const;
	ReachabilityInfo getReachability(const ReachabilityInfo::Parameters & params) const;
	/// Adds the current controlling hero's Passing Lines traversal hexes to a
	/// custom reachability query without changing its side or Ghost Walk rules.
	virtual void configurePassingLines(const battle::Unit * mover, ReachabilityInfo::Parameters & params) const;
	virtual AccessibilityInfo getAccessibility() const;
	AccessibilityInfo getAccessibility(const battle::Unit * stack) const; //Hexes occupied by stack will be marked as accessible.
	AccessibilityInfo getAccessibility(const BattleHexArray & accessibleHexes) const; //given hexes will be marked as accessible
	/// Returns tied nearest v3 Berserk candidates without RNG, one deterministic legacy action, or empty when none is reachable/legal.
	std::vector<ForcedAction> getBerserkForcedActions(const battle::Unit * berserker) const;
	ForcedAction getBerserkForcedAction(const battle::Unit * berserker) const;
	BattleHex getClosestHexToTargetInRange(const ReachabilityInfo& cache, const battle::Unit& unit, const BattleHex& targetHex) const;

	/// find free hex suitable to place new unit. If no initial position was provided, hex located on left size (attacker) or right side (defender) will be selected
	BattleHex getAvailableHex(const Creature * creature, BattleSide side, BattleHex initialPos = {}) const override;
private:
	BattleHex ordinaryMeleeAttackSource(const battle::Unit * attacker, const BattleHex & target,
		const BattleHex::EDir & direction, bool allowLongWeapon) const;
	/// A supplied cache selects the cheapest legal source; a null cache performs
	/// availability only without another solver pass.
	BattleHex findReachAttackSource(const battle::Unit * attacker, const BattleHex & target,
		BattleHex::EDir direction, const BattleHexArray & availableHexes, const ReachabilityInfo * cache) const;

	void prepareAttackDamageContext(const BattleAttackInfo &, DamagePayloadPreparation &) const;
	/// The payload flags behind a shot's range penalties: an adjacent target and Point-Blank Shot,
	/// Target Caller and High Arc. For a physical shot or a Magic Shot; reads attackerHex and
	/// targetedRangedCommand. Returns whether Target Caller applies, whose damage the caller adds.
	bool prepareRangedPenaltyFlags(const battle::Unit & attacker, const CGHeroInstance * hero,
		const BattleHexArray & targetHexes, DamageAttackInfo & payload) const;
	/// Whether the damage calculation reduces the shot of `shooter`, at its position, at a unit on
	/// `targetHex` (`target` when a real unit stands there) for distance, walls or an adjacent target.
	bool battleRangedShotPenalised(const battle::Unit & shooter, const battle::Unit * target,
		const BattleHex & targetHex) const;
	/// The tail of ordinary shot legality shared by real and hypothetical targets: the blocked-shooter
	/// gate with its Point-Blank Shot exception, the adjacent-target restriction and Range.
	bool battleShotReaches(const battle::Unit * attacker, const BattleHexArray & targetHexes,
		bool hostileTarget, bool adjacentTarget, bool shooterFree) const;
	void preparePhysicalDamageModifiers(const BattleAttackInfo &, DamagePayloadPreparation &) const;
	void prepareDamageOrders(const BattleAttackInfo &, DamagePayloadPreparation &) const;
	void prepareAttackerDamageOrders(const BattleAttackInfo &, DamagePayloadPreparation &, const JsonNode &,
		const CGHeroInstance *, BattleSide, const std::vector<HeroOrderState> &) const;
	void prepareDefenderDamageOrders(const BattleAttackInfo &, DamagePayloadPreparation &, const JsonNode &,
		const CGHeroInstance *, const std::vector<HeroOrderState> &) const;
	AttackableTiles getPotentiallyAttackableHexes(const battle::Unit * attacker,
		const battle::Unit * defender, BattleHex destinationTile, BattleHex attackerPos,
		BattleHex defenderPos, const battle::MeleeContactFootprint * contact) const;

protected:
	/// Memoization may reuse only the pure solver result, after current visible
	/// movement inputs have been captured. Live callbacks use the ordinary solver.
	virtual battle::MovementPaths movementPaths(const AccessibilityInfo & accessibility,
		const ReachabilityInfo::Parameters & params, const BattleHexArray & stoppers,
		EGateState gateState, const std::array<std::int32_t, GameConstants::BFIELD_SIZE> & movementCosts) const;
	bool appendCreatureContinuationActions(const CStack * stack,
		std::vector<PossiblePlayerBattleAction> & actions) const;
	void finalizeDamagePayload(const BattleAttackInfo & info, DamageAttackInfo & payload, const IBattleInfo * currentBattle) const;
	/// Internal damage-calculation authority, preserving the caller's EXISTING
	/// supplied-owner decision. Does not expose concealed hero lists/policy.
	virtual int heroCommandCoefficient(const JsonNode & effect, const CGHeroInstance & hero,
		int divineMandateEfficiencyBonusPercent) const;
	static int forwardHeroCommandCoefficient(const CBattleInfoCallback & source, const JsonNode & effect,
		const CGHeroInstance & hero, int divineMandateEfficiencyBonusPercent);
	int heroOrderCoefficient(const JsonNode & formula, const CGHeroInstance * hero,
		const HeroOrderState * orderState, uint32_t recipient, bool scaleLucky = true) const;
	virtual TConstBonusListPtr visibleHeroBonuses(BattleSide side, const CSelector & selector, bool unstacked) const;
	virtual int visibleHeroMorale(BattleSide side) const;
	bool battleCanShootActionWithoutCounterBatteryRestriction(const battle::Unit * attacker, const BattleHex & dest) const;
	heroCommands::TargetRejection battleFocusFireTargetRejection(BattleSide side, HeroCommand command,
		uint32_t targetUnitId) const;
	heroCommands::TargetRejection battleOwnOrderUnitRejection(BattleSide side, const battle::Unit * unit) const;
	/// Warcasting recipients, shares and riders of a committed Order (hero with the Skill only).
	void battleCaptureWarcastOrder(BattleSide side, HeroOrderState & result) const;
	/// `chosenNow`: also what strengthens only a command that the hero gives at this moment.
	void battleCaptureHeroOrderModifiers(BattleSide side, HeroOrderState & result, bool chosenNow) const;
	/// The round's record of a stance that the hero did not choose in this round.
	HeroOrderState battleStandingStance(BattleSide side, HeroCommand stance) const;
	/// Where each stack of the army stands now, for the stances that help stacks that do not move.
	std::vector<HeroOrderAnchor> battleStancePositions(BattleSide side) const;
	/// Whether an Order for one friendly stack may be given to this one.
	heroCommands::TargetRejection battleOwnStackOrderRejection(BattleSide side, HeroCommand command,
		const battle::Unit * target) const;
	std::optional<HeroOrderState> battleFinalizeHeroOrderState(BattleSide side, HeroOrderState result) const;
	std::optional<HeroOrderState> battlePrepareHeroOrderStateImpl(BattleSide side, HeroCommand command,
		const std::vector<uint32_t> & targetUnitIds, heroCommands::TargetRejection & rejection) const;
	int32_t calculateBattleSpellCost(const spells::Spell * sp, const CGHeroInstance * caster,
		int32_t listedCostMultiplier, SpellCostBreakdown * breakdown) const;
	bool battleHeroCommandCommonAvailable(BattleSide side, HeroCommand command) const;
	ReachabilityInfo getFlyingReachability(const ReachabilityInfo::Parameters & params) const;
	ReachabilityInfo makeBFS(const AccessibilityInfo & accessibility, const ReachabilityInfo::Parameters & params) const;
	BattleHexArray getStoppers(BattleSide whichSidePerspective) const; //get hexes with stopping obstacles (quicksands)
	std::vector<std::shared_ptr<const CObstacleInstance>> getAffectedObstaclesAtPositions(
		const battle::Unit * unit, const BattleHexArray & positions, const BattleHexArray & passed) const;
	bool handleObstacleTriggersForUnitWithObstacles(ServerCallback & server, SpellCastEnvironment * nativeEnvironment,
		const battle::Unit & unit,
		const std::vector<std::shared_ptr<const CObstacleInstance>> & obstacles, bool airborneTransit = false) const;
};
