/*
 * CUnitState.h, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */

#pragma once
#include "NewHorizonsForestAmbushState.h"
#include "SylvanAmbushState.h"

#include <typeinfo>

#include "BattleUnitTurnReason.h"
#include "CUnitAmmo.h"
#include "CHealth.h"
#include "UnitStateRevision.h"
#include "NewHorizonsConfusionState.h"
#include "DreadCavalryState.h"
#include "UnitShieldState.h"
#include "TentRiderState.h"
#include "CartIgnition.h"
#include "CreatureAbility.h"
#include "Unit.h"
#include "../bonuses/BonusCache.h"
#include <vector>

class CStack;
class JsonSerializeFormat;
class JsonNode;
class UnitChanges;
class CBattleInfoCallback;
namespace vstd { class RNG; }

class ProjectedBonusView;

namespace battle
{
class CUnitState;
class PreparedStackStateTransfer;
class PreparedBattleUnitRoots;
/// Validate the typed JSON receipt, including absent legacy state.
DLL_LINKAGE bool hasVeteranCohesionState(const JsonNode & unitSnapshot);
/// Validates before mutation; missing legacy/partial JSON retains the supplied receipt.
DLL_LINKAGE int32_t petrifyingBloodRoundFromJson(const JsonNode & unitSnapshot, int32_t absent = -1);

class DLL_LINKAGE CUnitState : public Unit
{
	friend class UnitStateValueFields;
	friend class PreparedStackStateTransfer;
	friend class PreparedBattleUnitRoots;
public:
	bool cloned, defending, movedDefendStance, movedThisActivation, drainedMana, fear, hadMorale;
	/// Origin of this unit\'s current genuine activation, not its round-long Morale history.
	/// Only the captured current combat rule arms this; continuations preserve it.
	bool moraleExtraActivation = false;
	bool castSpellThisTurn;
	bool movedThisRound;
	/// Pending forced activation and battle-long Confusion result history.
	/// Ordinary round/activation boundaries do not clear this value implicitly.
	ConfusionState confusionState;
	bool demonicGateOpened = false;
	bool hasOpenedDemonicGate() const override { return demonicGateOpened; }
	DreadCavalryState dreadCavalryState;
	/// Movement still available during a Pursuit/Vanish movement-only continuation.
	/// A positive value means this unit is in the movement-only tail of its
	/// current activation; it must never grant another attack.
	int32_t pursuitMovementRemaining;
	/// Cleave may create at most one automatic follow-up strike in a genuine
	/// creature activation. Hero actions and same-activation continuations keep it.
	bool cleaveUsedThisActivation;
	/// A ranged follow-up damage multiplier, kept until used or declined: 0 (none) or a 1-100 percentage.
	int32_t rangedFollowUpDamagePercent = 0;
	/// Quartermaster Spare Parts: this Cart's or Tent's first hit of the battle removes no hit marker.
	bool sparePartReady = false;
	int32_t capacitorShredBasisPoints = 0; ///< Arcane Capacitor: MDR basis points removed by Mage shots, for the whole combat.
	/// Positive Luck earned by this actor's own still-open attack sequence (Master Gunner keeps it for the second shot).
	bool luckyOwnAttackSequence = false;
	/// Round in which this stack last used Archery's once-per-round Counterfire.
	int32_t archeryCounterfireRound = -1;
	/// Last consumed regular-Griffin aerial counter; ordinary melee allowance is unchanged.
	int32_t aerialRetaliationRound = -1;
	/// Accepted Wait arms Overwatch until the next genuine activation. Usage is
	/// independent of Counterfire and survives readiness expiry within a round.
	ForestAmbushState forestAmbush;
	SylvanAmbushState sylvanAmbush;
	int32_t battlecraftOverwatchReadyRound = -1;
	int32_t battlecraftOverwatchUsedRound = -1;
	/// Nonstacking derived retaliation: excludes the granting Morale activation.
	// Retired creature mechanic; retain fields for legacy JSON/wire compatibility.
	// Neither field now grants an extra retaliation or creature activation.
	bool heroicSpiritRetaliation = false;
	bool heroicSpiritMoralePending = false;
	/// Round in which this stack first spent Deadeye on an ordinary ranged shot.
	int32_t archeryDeadeyeRound = -1;
	/// Global activation serial in which this stack first triggered Suppression.
	int32_t archerySuppressionActivationSerial = -1;
	/// Global activation serial in which this stack spent Rain of Arrows.
	int32_t archeryRainOfArrowsActivationSerial = -1;
	/// Crossfire provenance is tracked per battle side on the damaged stack.
	/// A new round invalidates both sets lazily via archeryCrossfireRound.
	int32_t archeryCrossfireRound = -1;
	std::vector<uint32_t> archeryCrossfireAttackers;
	std::vector<uint32_t> archeryCrossfireDefenders;
	/// Number of accepted activations remaining before No Quarter's morale penalty ends.
	int32_t noQuarterMoraleActivationsRemaining;
	/// Earned personal Bloodrage percentage: historical one-increment crossing or revised two-increment first damage.
	int32_t personalBloodrageIncrement = 0;
	int32_t opportunityAttacksUsed = 0;
	/// Battle-long one-shot receipt; healing, death and round changes never rearm it.
	bool veteranCohesionEarned = false;
	int32_t ordinarySpecialtyLastRound = -1;
	/// Tenths of a hit point per creature carried between capacity-regeneration activations.
	int32_t capacityRegenerationRemainderTenths = 0;
	/// Cast-time Regeneration mark rate in millionths; 1,000,000 is 100%.
	int32_t regenerationRateMillionths;
	/// Fixed-point HP marked for Regeneration, preserving fractions across hits.
	int64_t regenerationPendingMicroHealth;
	bool summoned;
	/// Remaining round boundaries for a timed summon; zero is combat-long.
	int32_t summonRoundsRemaining = 0;
	bool natureSummoned;
	bool waiting;
	bool waitedThisTurn; //"waited()" that stays true for full turn after wait - needed as UI button hackfix
	/// Whether the one-shot Battlecraft Wait damage bonus has already been spent this round.
	/// The availability is the conjunction of waitedThisTurn and !battlecraftWaitBonusUsed.
	bool battlecraftWaitBonusUsed;
	/// Whether this accepted Wait won Battlefield Mastery's per-side round award.
	/// The normal Wait lifetime remains authoritative; this only doubles its rank term.
	bool battlecraftWaitMasteryDoubled = false;
	/// Round in which this stack received Battlecraft's Pre-emptive Strike.
	/// Unlike Bulwark's Defend-scoped marker, this is not reset by Defend.
	int32_t battlecraftPreemptiveStrikeRound = -1;
	int32_t petrifyingBloodRound = -1;
	/// Temporary Speed granted only for this unit's delayed activation after Waiting.
	/// Cleared when the authoritative Creature Activation ends; unlike a timed bonus,
	/// it does not affect initiative or later activations.
	int32_t getActivationMovementBonus() const { return activationMovementBonus; }
	void setActivationMovementBonus(int32_t value);
	void setRangedFollowUpDamagePercent(int32_t value);
	/// Creature Defense supplied by the authoritative Defend action.  This is
	/// recorded explicitly because duration alone is not provenance: another
	/// temporary effect may also use STACK_GETS_TURN.
	int32_t defensiveStanceMeleeBonus;
	int32_t defensiveStanceRangedBonus;
	/// Whether this Defend stance won Battlefield Mastery's per-side round award.
	/// It expires at the same next-activation boundary as the Defend stance.
	bool battlecraftDefendMasteryDoubled = false;
	/// A lethal retaliation was prevented by Last Stand during this activation.
	/// Turn flow consumes it to suppress remaining attacks/continuations; a real
	/// next activation clears it deterministically in BattleInfo::nextTurn.
	bool armorerLastStandEndedActivation = false;
	/// A passive Last Stand Defend stance has transient CUnitState provenance
	/// which compact binary BattleInfo stack descriptors do not preserve.
	bool armorerLastStandDefending = false;
	/// Whether this Defend stance has already spent Bulwark's first-melee-attack reaction.
	bool bulwarkPreemptiveUsed;
	/// Whether Mire Grip has already applied its activation-scoped Speed penalty.
	bool bulwarkMireGripApplied;
	/// Physical creature damage received while Defending, pending Swamp Renewal.
	/// Preserved across round boundaries until the stack's next activation.
	int64_t bulwarkDefendPhysicalDamage;
	/// Actual creature HP lost to physical creature damage since this stack's last activation.
	int64_t veteranPhysicalDamageSinceActivation = 0;
	/// Round in which this stack first received Immovable's Defend reduction.
	int32_t bulwarkImmovableRound;
	/// Round in which this stack first received Armorer Bastion's physical-attack reduction.
	int32_t armorerBastionRound;
	/// Round in which this Defending stack first reflected a melee hit for Toxic Spines.
	int32_t bulwarkToxicSpinesRound;
	/// Saved physical Poison potency and remaining real-activation ticks (not SPELL_EFFECT bonuses).
	bool equipmentPoison = false;
	int64_t physicalPoisonBaseDamage;
	int32_t physicalPoisonActivationsRemaining;
	int32_t physicalPoisonSourceStackId;
	BattleSide physicalPoisonSpellSide = BattleSide::NONE;
	creatureAbility::Descriptor physicalPoisonDescriptor;
	BattleSide physicalPoisonSpellOrigin() const override { return physicalPoisonSpellSide; }
	RedemptionShieldState redemptionShield;
	ArcaneWardShieldState arcaneWard;
	TentRiderState tentRiders;
	CartIgnitionState cartIgnition;
	bool completedActionThisRound = false;
	int64_t guardianSpiritHitPoints = 0;
	int32_t guardianSpiritRoundsRemaining = 0;

	CCasts casts;
	CRetaliations counterAttacks;
	CShots shots;
	///id of alive clone of this stack clone if any
	si32 cloneID;

	CUnitState();
	/// Plain-state revision; UnitStateRevision.h states exactly what changes it.
	uint64_t getStateRevision() const noexcept { return stateRevision.value(); }
	const CHealth & getHealth() const noexcept { return health; }
	HealthEdit editHealth() noexcept { return {health, stateRevision}; }
	void setHealth(const CHealth & value);
	bool isGhostPending() const noexcept { return ghostPending; }
	void setGhost(bool value) noexcept { ghost = value; stateRevision.bump(); }
	void setGhostPending(bool value) noexcept { ghostPending = value; stateRevision.bump(); }
	CUnitState(const CUnitState & other) = delete;
	CUnitState(CUnitState && other) = delete;
	CUnitState & operator= (const CUnitState & other);
	CUnitState & operator= (CUnitState && other) = delete;

	bool doubleWide() const override;

	int32_t creatureIndex() const override;
	CreatureID creatureId() const override;
	int32_t creatureLevel() const override;
	int32_t creatureCost() const override;
	int32_t creatureIconIndex() const override;

	int32_t getCasterUnitId() const override;

	int32_t getSpellSchoolLevel(const spells::Spell * spell, SpellSchool * outSelectedSchool = nullptr) const override;
	int32_t getEffectLevel(const spells::Spell * spell) const override;

	int64_t getSpellBonus(const spells::Spell * spell, int64_t base, const Unit * affectedStack) const override;
	int64_t getSpecificSpellBonus(const spells::Spell * spell, int64_t base) const override;

	int32_t getEffectPower(const spells::Spell * spell) const override;
	int32_t getEnchantPower(const spells::Spell * spell) const override;
	int64_t getEffectValue(const spells::Spell * spell) const override;
	int64_t getEffectRange(const spells::Spell * spell) const override;

	PlayerColor getCasterOwner() const override;
	const CGHeroInstance * getHeroCaster() const override;
	std::string getCasterNameTextID() const override;
	void getCastDescription(const spells::Spell * spell, const battle::Units & attacked, MetaString & text) const override;
	int32_t manaLimit() const override;

	bool ableToRetaliate() const override;
	bool alive() const override;
	bool isGhost() const final { return ghost; }
	bool isFrozen() const override;
	bool isNewHorizonsFrozen() const;
	int32_t frozenLastAppliedRound() const;
	/// Restore a validated binary receipt without attempting a new application.
	void restoreFrozenApplicationRound(int32_t round);
	/// Record successful application before publishing its physical marker.
	void recordFrozenApplication(int32_t round);
	/// Commit only the prevalidated recipient-local application stamp.
	void commitPreparedFrozenApplication(const CUnitState & prepared) noexcept;
	bool isValidTarget(bool allowDead = false) const override;

	bool isHypnotized() const override;
	bool isInvincible() const override;

	bool isClone() const override;
	bool hasClone() const override;

	bool canCast() const override;
	bool isCaster() const override;
	bool canShootBlocked() const override;
	bool canShoot() const override;
	bool isShooter() const override;

	int32_t getKilled() const override;
	/// Magical casualties that remain part of the casualty total, including
	/// those temporarily restored for one battle.
	int32_t getMagicalCasualties() const;
	bool hasCasualtyProvenanceState() const;
	int32_t getCount() const override;
	int32_t getCurrentOriginalCreatureCount() const override;
	int32_t getFirstHPleft() const override;
	bool hasSparePart() const override { return sparePartReady; }
	int32_t magicalProtectionShredBasisPoints() const override { return capacitorShredBasisPoints; }
	BattleHex burningIgnitionHex() const override { return cartIgnition.hex; }
	std::optional<int64_t> maximumBodyDamageForCasualties(int32_t casualties) const override;
	int32_t getUnusableRemains() const override;
	int32_t getPersonalBloodrageIncrement() const override { return personalBloodrageIncrement; }
	int64_t getAvailableHealth() const override;
	int64_t getSurvivingMissingHealth() const override;
	int64_t getTotalHealth() const override;
	int64_t getShadowGiftCurrentHealth() const override;
	int64_t getShadowGiftMaximumHealth() const override;
	int64_t getShadowGiftMaximumHealthLost() const override;
	int64_t getPhantomIntegrity() const override;
	int64_t getPhantomInitialIntegrity() const override;
	int32_t getPhantomRoundsRemaining() const { return phantomRoundsRemaining; }
	int64_t getGuardianSpiritHitPoints() const override;
	int64_t getRedemptionShieldHitPoints() const override;
	int64_t getRedemptionShieldCapacity() const override;
	int64_t getArcaneWardHitPoints() const override { return alive() ? arcaneWard.remaining : 0; }
	int64_t getArcaneWardCapacity() const override { return alive() ? arcaneWard.capacity : 0; }
	bool hasCompletedActionThisRound() const override { return completedActionThisRound; }
	void synchronizeRedemptionShield();
	int64_t gainRedemptionShield(int64_t lostMaximumHP, int conversionBasisPoints, bool alliedHalfRate);
	void damageWithContext(int64_t & amount, bool destroyRemains, DamageProvenance provenance,
		DamageContext context, int64_t * postShieldBeforeCasualties = nullptr,
		bool bypassTemporaryHitPoints = false);
	int32_t getGuardianSpiritRoundsRemaining() const override;
	int32_t magicResistance() const override;
	newHorizonsCartEffects::UnitPassives cartPassives() const override;
	int32_t intrinsicMagicalDamageReductionPercent() const override;
	int32_t intrinsicPhysicalDamageReductionPercent() const override;
	newHorizonsNecromancy::CombatPassives necromancyCombatPassives() const override;
	newHorizonsElementalAttunement::UnitPassives elementalAttunementPassives() const override;
	uint32_t getMaxHealth() const override;

	/// Install the transient Phantom Army durability profile after the stack has
	/// completed normal battlefield initialization.
	void initializePhantomProfile(int64_t integrity, int32_t duration);

	/// True while a replacement creature form is active.
	bool hasBattleForm() const;
	/// Remaining form lifetime; zero after reversion. Time Stop pauses this value.
	int32_t getBattleFormRoundsRemaining() const { return battleFormRoundsRemaining; }
	bool isBattleFormRestorationPending() const { return battleFormRestorationPending; }
	void deferBattleFormRestoration();
	/// Effective battle creature, falling back to the stable source species.
	CreatureID battleFormCreature() const;
	/// Original source creature identity, retained after form expiry.
	CreatureID battleFormOriginalCreature() const;
	/// True when this state has form/provenance payload requiring the new save contract.
	bool hasBattleFormState() const;
	void beginBattleForm(CreatureID creature, int32_t rounds);
	void endBattleForm();
	/// Synchronous invalidation hook for effective creature bonuses and caches.
	virtual void onBattleFormChanged();
	int32_t getBattleFormViewRevision() const;

	BattleHex getPosition() const final { return position; }
	void setPosition(const BattleHex & hex) final { position = hex; stateRevision.bump(); }
	int32_t getInitiative(int turn = 0) const override;
	uint8_t getRangedFullDamageDistance() const;
	uint8_t getShootingRangeDistance() const;

	ui32 getMovementRange(int turn) const override;
	ui32 getMovementRange() const override;

	bool canMove(int turn = 0) const override;
	bool defended(int turn = 0) const override;
	bool holding(int turn = 0) const override;
	bool hasMovedThisActivation() const override { return movedThisActivation; }
	bool moved(int turn = 0) const override;
	bool willMove(int turn = 0) const override;
	bool waited(int turn = 0) const override;
	bool battlecraftWaitBonusAvailable() const override;

	std::shared_ptr<Unit> acquire() const override;
	std::shared_ptr<CUnitState> acquireState() const override;

	BattlePhases::Type battleQueuePhase(int turn) const override;

	int getTotalAttacks(bool ranged) const override;

	int getMinDamage(bool ranged) const override;
	int getMaxDamage(bool ranged) const override;

	int getAttack(bool ranged) const override;
	int getDefense(bool ranged) const override;
	int getDefenseIgnoringDefensiveStance(bool ranged) const override;

	JsonNode save() override;
	void load(const JsonNode & data) override;

	void damage(int64_t & amount) override;
	void damage(int64_t & amount, bool destroyRemains);
	/// Optional ephemeral receipt: amount after native shields, before HP/casualties.
	void damage(int64_t & amount, bool destroyRemains, DamageProvenance provenance,
		int64_t * postShieldBeforeCasualties = nullptr);
	void damageShadowGiftSacrifice(int64_t & amount);
	void addShadowGiftMaximumHealthLoss(int64_t amount);
	HealInfo heal(int64_t & amount, EHealLevel level, EHealPower power) override;
	/// Casualty-only equipment recovery preserves every surviving wound.
	int64_t casualtyRestorationCapacity(int64_t requested, EHealPower power) const;
	HealInfo restoreCasualties(int64_t & amount, EHealPower power);
	int64_t healingCapacity(int64_t requested, EHealLevel level, EHealPower power) const override;
	/// Native Rebirth recreates a body; never exported as a Lua healing bypass.
	HealInfo recreateAfterNativeRebirth(int64_t & amount);
	HealInfo reanimateForEternalServitude(int64_t & amount);

	void localInit(const IUnitEnvironment * env_);
	/// Bind copied/prepared state to its environment without resetting values.
	void bindStateEnvironment(const IUnitEnvironment * env_) noexcept;
	/// Binds this copy to the environment `other` is bound to, without exposing it.
	void bindStateEnvironmentOf(const CUnitState & other) noexcept { bindStateEnvironment(other.env); }
	/// Identity only; does not expose, acquire or change the environment.
	bool usesStateEnvironment(const IUnitEnvironment & expected) const noexcept { return env == &expected; }

	void serializeJson(JsonSerializeFormat & handler);
	void serializeWaitActionState(JsonSerializeFormat & handler);
	void serializeJsonRoundReceipts(JsonSerializeFormat & handler);

	FactionID getFactionID() const override;

	/// Finalize ammunition/retaliation use after an attack.  Physical attacks also
	/// spend the one-shot Battlecraft Wait bonus, if this stack earned it.
	void afterAttack(bool ranged, bool counter, bool physical = true);

	/// Record the authoritative Wait action and arm Battlecraft's one-shot bonus.
	void afterWait();

	void afterNewRound(bool isFirstRound = false, bool deferBattleFormRestoration = false);

	void afterGetsTurn(BattleUnitTurnReason reason);

	/// Non-mutating near-term Regeneration forecast, clamped to wounds plus restorable casualties.
	int64_t regenerationProjectedHeal() const;
	/// Preserve current creature HP when a per-creature health capacity is raised.
	/// Rear survivors become grouped health cohorts; this never heals or resurrects.
	void preserveCreatureHealthOnCapacityIncrease();
	/// Normalize tracked health after a capacity bonus changes or expires.
	void normalizeCapacityHealth();
	/// Commit recipient-local capacity projection without allocating or loading
	/// packet-provided health. All validation occurred on the detached projection.
	void commitPreparedCapacityHealth(CUnitState & prepared) noexcept;
	/// Exact aggregate HP the next genuine capacity-regeneration activation would restore.
	int64_t capacityRegenerationProjectedHeal() const;
	/// Apply the same projected capacity-regeneration tick and advance its tenths carry.
	int64_t consumeCapacityRegeneration();
	/// Original max HP captured for an active capacity effect, or current max when inactive.
	int32_t getCapacityHealthReferenceMax() const;
	/// Clear the non-compounding max-health baseline after its source effects are gone.
	void clearCapacityHealthReference();
	/// Mark the saved rate of creature HP lost, casualties included, while Regeneration is active.
	void markRegenerationDamage(int64_t creatureHealthLost);
	/// Spend all marks at activation start: wounds first, then eligible casualties under Cure's rules.
	HealInfo spendRegenerationMarks();

	bool archeryCrossfireAvailable(BattleSide side, uint32_t currentShooter, int32_t round) const;
	void archeryRecordCrossfireDamage(BattleSide side, uint32_t shooter, int32_t round);

	void makeGhost();

	void onRemoved();

private:
	void serializeJsonActivationState(JsonSerializeFormat & handler);
	void serializeJsonDefenseState(JsonSerializeFormat & handler);
	void serializeJsonRecoveryState(JsonSerializeFormat & handler);
	void serializeJsonBodyState(JsonSerializeFormat & handler);
	void clearDeadUnitTransientState();
	int64_t rawHealingCapacity(int64_t requested, EHealLevel level, EHealPower power, bool healSurvivingWounds = true) const;
	HealInfo applyHealing(int64_t & amount, EHealLevel level, EHealPower power, bool receivedBenefit, bool healSurvivingWounds = true);
	void constrainVowDamage(int64_t & amount, const DamageContext * context, bool bypassTemporaryHitPoints) const;
	void absorbShields(int64_t & amount, DamageProvenance provenance, bool bypassTemporaryHitPoints,
		const DamageContext * context);
	void damageInternal(int64_t & amount, bool destroyRemains, bool bypassTemporaryHitPoints,
		DamageProvenance provenance = DamageProvenance::OTHER, int64_t * postShieldBeforeCasualties = nullptr,
		const DamageContext * context = nullptr);
	std::pair<int32_t, int32_t> getMoraleLimits() const override;
	std::pair<int32_t, int32_t> getLuckLimits() const override;
protected:
	const CCreature * stateCreature(CreatureID id) const;
private:
	CreatureID decodeStateCreature(const std::string & key) const;
	void validateOwnedFormIdentifiers(const JsonNode & data) const;
	bool validStateCreature(CreatureID id) const;
	void serializeStateCreature(JsonSerializeFormat & handler, const std::string & field, CreatureID & id) const;
	const IUnitEnvironment * env = nullptr;
	UnitStateRevision stateRevision; // Runtime only: never copied, exchanged or saved.
	CHealth health;
	///position on battlefield; -2 - keep, -3 - lower tower, -4 - upper tower
	BattleHex position;
	bool ghost, ghostPending;
	/// Environment identity only: rebound with env, never copied as gameplay state.
	const CBattleInfoCallback * warfareContext = nullptr;
	int warfareStatBonus() const;
	int32_t activationMovementBonus = 0;
	int32_t frozenAppliedRound = -1;
	int64_t phantomInitialIntegrity = 0, phantomIntegrity = 0;
	void setPhantomIntegrity(int64_t value) noexcept { phantomIntegrity = value; stateRevision.bump(); }
	int32_t phantomRoundsRemaining = 0;
	int64_t phantomShadowGiftMaximumHealthLost = 0;
	int32_t capacityHealthReferenceMax = 0;
	CHealth battleFormOriginalHealth;
	HealthEdit editOriginalHealth() noexcept { return {battleFormOriginalHealth, stateRevision}; }
	CreatureID battleFormCreatureId = CreatureID(-1), battleFormOriginalCreatureId = CreatureID(-1);
	int32_t battleFormRoundsRemaining = 0;
	bool battleFormRestorationPending = false;
	int32_t battleFormOriginalMaxHealth = 0;
	int32_t battleFormOriginalCount = 0;
	int32_t battleFormInitiativeSnapshot = 0;
	bool battleFormInitiativeSnapshotActive = false;
	int32_t battleFormOriginalCapacityHealthReferenceMax = 0;
	int32_t battleFormOriginalCapacityRegenerationRemainderTenths = 0;
	int32_t battleFormViewRevision = 0;

	BonusCachePerTurn initiativeBasePerTurn, initiativeBasePresencePerTurn, initiativePercentPerTurn, initiativeFlatPerTurn;
	BonusCachePerTurn stackSpeedPerTurn, initiativeSpeedWithoutSlowPerTurn, movementRangePerTurn, immobilizedPerTurn;
	UnitBonusValuesProxy bonusCache;

	void reset();
};

/// Check a serialized Unit::save() snapshot for nonlegacy magical casualty
/// provenance before forwarding it through an older wire format.
DLL_LINKAGE bool hasCasualtyProvenanceState(const JsonNode & unitSnapshot);
/// Validates raw Overwatch round markers without modifying a unit. Missing
/// legacy fields mean inactive; noninteger/out-of-range markers are rejected.
DLL_LINKAGE bool hasEternalServitudeState(const JsonNode & unitSnapshot);
DLL_LINKAGE bool hasOverwatchState(const JsonNode & unitSnapshot);
DLL_LINKAGE bool hasMoraleActivationState(const JsonNode & unitSnapshot);
DLL_LINKAGE bool hasHeroicSpiritState(const JsonNode & unitSnapshot);

class DLL_LINKAGE CUnitStateDetached final : public CUnitState
{
	friend class CUnitState;
public:
	explicit CUnitStateDetached(const IUnitInfo * unit_, const IBonusBearer * bonus_);

	CUnitStateDetached & operator= (const CUnitState & other);
	CUnitStateDetached & operator= (const CUnitStateDetached & other);
	void onBattleFormChanged() override;
	bool usesBonusProvider(const IBonusBearer & expected) const noexcept;
	bool mayHaveBonusType(BonusType type) const override;
	bool usesUnitInfo(const IUnitInfo & expected) const noexcept;
	/// Identity check only; caller must retain the actual source/loan owners.
	bool hasUnitInfoAncestor(const IUnitInfo & expected) const;
	bool hasBonusProviderAncestor(const IBonusBearer & expected) const;
	/// Metadata-only borrowed provenance, not a query route or a source lease.
	/// Caller retains the actual wrapper/info/provider owners; unknown/mismatched ancestry refuses.
	const IBonusBearer * sourceLocalEffectProvider() const;
	TConstBonusListPtr ownedNativeFormBonuses(const CUnitState & form, const CSelector & selector, bool unstacked) const override;
	const IBonusBearer * getBonusBearer() const override;

	TConstBonusListPtr getAllBonuses(const CSelector & selector, const std::string & cachingStr = "") const override;
	TConstBonusListPtr getUnstackedBonuses(const CSelector & selector) const override;
	TConstBonusListPtr getBonusesBeforeCreatureAbilitySuppression(
		const CSelector & selector, const std::string & cachingStr = std::string(), bool unstacked = false) const override;

	int32_t getTreeVersion() const override;
	bool isBonusCacheable() const override;

	uint32_t unitId() const override;
	BattleSide unitSide() const override;

	const CCreature * unitType() const override;
	const UnitCreatureResolver * unitCreatureResolver() const override;
	PlayerColor unitOwner() const override;

	SlotID unitSlot() const override;

	int32_t unitBaseAmount() const override;
	std::optional<UnitPreparationHealthBasis> unitPreparationHealthBasis() const override;
	int64_t getBattleStartMaximumAggregateHP() const override;
	int64_t getRebirthOriginalAggregateHP() const override;

	void spendMana(ServerCallback * server, const int spellCost) const override;

private:
	// Opt in only after the provider is available for ordinary queries. The
	// dynamic-type guard keeps construction/destruction transitions on fallback.
	void captureBonusProviderDispatch();
	const ProjectedBonusView * projectedBonusProvider() const;
	const Unit * unitBonusProvider() const;
	bool hasCurrentBonusProviderDispatch() const;
	const Unit * completeOwnedFormSource() const;
	const CStack * plainNativeCountRoot() const;
	TConstBonusListPtr nativeCountBonuses(const CStack & root, const CSelector & selector, bool unstacked) const;
	void resetNativeCountQuery() const { nativeCountKey.reset(); nativeCountLists.reset(); }
	struct NativeCountKey
	{
		const IBonusBearer * provider;
		const CStack * root;
		int32_t sourceVersion, rootVersion, count, formRevision;
		bool form, cohesion;
		bool operator==(const NativeCountKey &) const = default;
	};
	struct NativeCountLists;
	mutable std::optional<NativeCountKey> nativeCountKey;
	mutable std::shared_ptr<NativeCountLists> nativeCountLists;
	mutable int32_t nativeCountRevision = 0; // Target-local; never copied or serialized.

	const IUnitInfo * unit;
	const IBonusBearer * bonus;
	const std::type_info * bonusDispatchType = nullptr;
	const ProjectedBonusView * bonusDispatchProjected = nullptr;
	const Unit * bonusDispatchUnit = nullptr;
};

}
