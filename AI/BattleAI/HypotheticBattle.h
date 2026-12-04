/*
 * HypotheticBattle.h, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#pragma once
#include "ForecastSideTransitions.h"
#include "ForecastSpellPayment.h"
#include "ForecastState.h"
#include "ForecastNativePreparation.h"
#include "../../lib/battle/PassiveDivineMandate.h"
#include "../../lib/battle/WisdomCombatState.h"
#include "../../lib/battle/NewHorizonsFactionSpellDamage.h"
#include "../../lib/battle/NewHorizonsCommandResources.h"
#include "../../lib/battle/NewHorizonsElementalAttunement.h"

#include <cstdint>
#include <cassert>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <span>
#include <utility>
#include <vector>

#include <vcmi/Environment.h>
#include <vcmi/ServerCallback.h>

#include "HypotheticBattleTypes.h"
#include "StackWithBonuses.h"
#include "HypotheticUnitEnvironment.h"
#include "../../lib/battle/BattleProxy.h"
#include "../../lib/battle/GraveDustEffectChanges.h"
#include "../../lib/battle/HeroActionAllowanceState.h"
#include "../../lib/battle/HeroOrderEffects.h"
#include "../../lib/battle/ReducedExtraActivationState.h"
#include "../../lib/battle/SpellResponseState.h"
#include "../../lib/battle/OverwhelmingFormulaState.h"
#include "../../lib/battle/PerfectFortuneState.h"
#include "../../lib/entities/hero/SpellPointState.h"
#include "../../lib/entities/hero/LeadershipComposition.h"
#include "../../lib/battle/NewHorizonsManaLeeches.h"

class CSpell;
struct SetMana;
class InitialExportBattleSubject;
class OwnedStackQuerySource;
class OwnedFrameEffectQueries;
class MovementQueryCache;
namespace battleSearch { class SearchBudget; }
class FlatDamageInputs;
namespace forecast { class NativeAdapter; struct NativeReadWork; }
namespace specialtyProcAI { class Opportunities; }
class ProjectedBonusRoster;
class BonusList;
class CStack;
namespace battle { class OwnedBattleFrameBatch; class OwnedUnitBonusFrame; class CommittedElementalEffects; class CommittedBonusOperations; }

class DLL_LINKAGE HypotheticBattle final : public BattleProxy, public battle::IUnitEnvironment,
	public newHorizonsGraveDust::OrderedEffectChangePreflight
{
	friend class InitialExportBattleSubject;
	friend class FlatDamageInputs;
	friend class forecast::NativeAdapter;
	friend class forecast::NativePreparation;
	std::optional<forecast::State> compactForecast;
	// Ownership capability survives native prospective replay with routing off.
	std::optional<forecast::State> compactReadSession;
	static bool forecastReadSource(const Subject &);
	friend class HypotheticUnitEnvironment;
	bool compactAdmissionAttempted = false;
	bool forecastReferenceOnly = false;
	const FlatDamageInputs * flatDamageInputs = nullptr;
	friend class ProjectedAdjacencyBonuses;
	friend class specialtyProcAI::Opportunities;
	friend class OwnedStackQuerySource;
	friend class OwnedFrameEffectQueries;
	std::shared_ptr<MovementQueryCache> movementMemo;
	battle::MovementPaths movementPaths(const AccessibilityInfo & accessibility,
		const ReachabilityInfo::Parameters & params, const BattleHexArray & stoppers,
		EGateState gateState, const std::array<std::int32_t, GameConstants::BFIELD_SIZE> & movementCosts) const override;
	const SetStackEffect * ordinaryValidatedPacket = nullptr;
	std::vector<std::shared_ptr<const SetStackEffect>> arcaneInspirationEffects;
	void completeSyntheticInspiration(BattleSide side);
	bool replayingOrdinaryEffects = false; // Private validation branch only.
	std::shared_ptr<const battle::OwnedBattleFrameBatch> ownedFrameBatch;
	std::map<uint32_t, std::shared_ptr<battle::OwnedUnitBonusFrame>> ownedFrameBases;
	const CBattleInfoCallback * ownedSourcePointer = nullptr;
	std::weak_ptr<CBattleInfoCallback> ownedSourceOwner;
	void requireOwnedFrameSource() const;
	void synchronizeOwnedFrame(const StackWithBonuses & current, battle::OwnedUnitBonusFrame & frame) const;
	std::shared_ptr<battle::OwnedUnitBonusFrame> ownedFrameFor(uint32_t id) const;
	battle::Units ownedFrameUnitsIf(const battle::UnitFilter & predicate) const;
	void inheritOwnedFrames(const HypotheticBattle & parent);
	void installOwnedRootFrames(const Subject & source, std::shared_ptr<const battle::OwnedBattleFrameBatch> batch);
	static bool ownedFrameSource(const Subject & source);
	void captureHeroActionState(const CBattleInfoCallback & source, BattleSide side);
	void captureSideCombatState(const CBattleInfoCallback & source, BattleSide side);
	void captureWarfareStats(const CBattleInfoCallback & source);
	void advanceRoundSideFacts(BattleSide side, int32_t nextRound);
	void advanceRoundObstacles();
	void captureUnitSnapshots(const CBattleInfoCallback & source, bool hasParent);
	BattleSideArray<int> orderBenefitStatValues{};
	HypotheticUnitEnvironment projectedUnitEnvironment{*this};
	void captureFortificationState(const CBattleInfoCallback & actualSource);
	int battleGetRetreatPermission(BattleSide side, BonusType permission) const override;
	void applyOwnedEffectChanges(const SetStackEffect & packet);
	HypotheticSourceBinding sourceBinding;
	SeizeInitiativeState seizeInitiative;
	using ProjectedMana = battle::spellPoints::State;
	BattleSideArray<std::optional<ProjectedMana>> manaLeechStartingPools;
	BattleSideArray<std::shared_ptr<const forecast::SideState>> sideStates;
	forecast::SpellPaymentScopes spellPaymentScopes;
	BattleSideArray<std::optional<forecast::SpellPaymentTicket>> evaluatedSpellPayments;
	BattleSideArray<std::optional<uint64_t>> nativeSpellAttemptEpochs, rejectedSpellPaymentEpochs;
	void rejectProjectedSpellEvaluation(BattleSide side) noexcept;
	void captureForecastSides(const CBattleInfoCallback & source);
	BattleSideArray<std::shared_ptr<const std::vector<SpellID>>> kindlingHistories;
	void captureKindlingHistory(const CBattleInfoCallback & source);
	bool commitForecastSide(BattleSide side, const forecast::SideReceipt & receipt);
	bool manaLeechApplied = false;
	// Conservative, nonserialized admission metadata; source markers own expiry.
	mutable bool mayContainSerpentBindings = false;
	BattleSideArray<newHorizonsNecromancy::CombatPassives> necromancyPassives;
	void captureNecromancyPassives(const CBattleInfoCallback & source);
	struct CommittedElementalFacts
	{
		std::shared_ptr<const battle::Unit> source;
		const IBonusBearer * provider = nullptr;
		CreatureID creature;
		CreatureID originalCreature;
		PlayerColor controller;
		int32_t formRevision = 0;
	};
	std::map<uint32_t, CommittedElementalFacts> committedElementalFacts;
	std::shared_ptr<const battle::CommittedElementalEffects> committedElementalEffects;
	std::shared_ptr<const battle::CommittedBonusOperations> committedBonusOperations;
	void captureCurrentBonusOperations(const Subject & source);
	void validateCurrentBonusOperationSource() const;
	TConstBonusListPtr currentBonusOperationBaseline(const CStack & native,
		const StackWithBonuses & unit, const ProjectedBonusRoster & roster,
		const BonusList & nativeBaseline) const;
	struct ForfeitedActivation
	{
		int32_t round;
		BattleUnitTurnReason reason;
		bool completed = false;
	};
	std::map<uint32_t, ForfeitedActivation> forfeitedActivations;
	void captureElementalAttunement(const Subject & source);
	bool admitsCommittedElementalFacts(const battle::Unit & unit, const CommittedElementalFacts & facts, unsigned depth = 0) const;
	battle::Units ownedExportUnitsIf(const battle::UnitFilter & predicate) const;
	int heroCommandCoefficient(const JsonNode & effect, const CGHeroInstance & hero,
		int divineMandateEfficiencyBonusPercent) const override;
	TConstBonusListPtr visibleHeroBonuses(BattleSide side, const CSelector & selector, bool unstacked) const override;
	int visibleHeroMorale(BattleSide side) const override;
	std::shared_ptr<battleSearch::SearchBudget> workBudget;
	std::shared_ptr<forecast::NativeReadWork> readWorkSink;
public:
	const auto & searchBudget() const { return workBudget; }
	const auto & forecastWorkSink() const noexcept { return readWorkSink; }
	void setForecastWorkSink(std::shared_ptr<forecast::NativeReadWork> sink)
	{
		if(compactForecast || compactReadSession) throw std::logic_error("Cannot retarget owned forecast diagnostics");
		readWorkSink = std::move(sink);
	}
	std::optional<size_t> ownedForecastSize() const noexcept;
	void setSearchBudget(std::shared_ptr<battleSearch::SearchBudget> budget)
	{
		assert(!workBudget || budget); // A finite decision cannot silently become an exact unbounded adapter.
		workBudget = std::move(budget);
	}
	const nativeDamage::PreparedUnit * preparedUnitDamageFacts(const battle::Unit & unit, bool shooting) const override;
	const newHorizonsHeroes::LeadershipComposition & getLeadershipComposition(BattleSide side) const override
	{
		return leadershipCompositions.at(side);
	}
	const auto & getArcaneInspirationEffects() const { return arcaneInspirationEffects; }
	void reverseArcaneInspirationEffects(std::span<const std::shared_ptr<const SetStackEffect>> receipts);
	bool usesOwnedFrameQueries() const;
	bool retainsOwnedFrameBatch(const std::shared_ptr<const battle::OwnedBattleFrameBatch> & batch) const;
	const std::shared_ptr<const battle::OwnedBattleFrameBatch> & sourceBatch() const;
	bool hasCanonicalDamageQuerySources(size_t remaining = 512, const BattleInfo * expected = nullptr) const override;

	bool mayHaveSerpentBindings() const noexcept { return mayContainSerpentBindings; }
	void noteSerpentBindingAdmission(const Bonus & bonus) const;
	void releaseSerpentBindings(uint32_t sourceId);
	void releaseSerpentBindingsForDeath(const battle::CUnitState & source);
	void projectSerpentBinding(uint32_t sourceId, uint32_t targetId, int64_t primaryDamage, bool admitted);
	bool stageProjectedSpellPayment(BattleSide side, SpellID spell, int32_t exactCost);
	const std::shared_ptr<const forecast::SideState> & forecastSide(BattleSide side) const { return sideStates.at(side); }
	/// Visible detached pools; unknown sides stay unknown instead of inventing Mana.
	std::optional<int64_t> getProjectedManaAvailable(BattleSide side) const;
	std::optional<newHorizonsHeroes::SpellPointState> getProjectedMana(BattleSide side) const;
	int32_t getTemporaryBufferRemaining(BattleSide side) const override;
	class ManaLeechReplay
	{
		friend class HypotheticBattle;
		BattleSideArray<std::optional<forecast::SideReceipt>> sides;
		bool changed = false;
	};
	bool hasProjectedManaLeech() const noexcept { return manaLeechApplied; }
	/// Reject a stale whole-candidate resource base before selected replay mutates units.
	std::optional<ManaLeechReplay> prepareManaLeechReplay(const HypotheticBattle & preview) const;
	/// Commit a prepared receipt after the synchronous, Mana-free selected strike replay.
	void applyManaLeechReplay(const ManaLeechReplay & receipt) noexcept;
	void projectManaLeech(const newHorizonsManaLeeches::Entitlement & rule,
		int64_t primaryDamage, bool & sequenceSpent);
	/// Null means a single-blow action; multi-blow callers share their own receipt.
	void projectManaLeech(const newHorizonsManaLeeches::Entitlement & rule,
		int64_t primaryDamage, bool * sequenceSpent);
	const SeizeInitiativeState & getSeizeInitiativeState() const override { return seizeInitiative; }
	void setSeizeInitiativeState(const SeizeInitiativeState & state) override
	{
		newHorizonsSeizeInitiative::validateReferences(*this, state);
		seizeInitiative = state;
	}
	void completeSeizeInitiativeActivation(uint32_t unitId) { seizeInitiative.complete(unitId); }
	/// Read-only admission; the private ordinary branch is discarded on every result.
	void validateOrdinaryEffectVector(const StackWithBonuses & unit, const std::vector<Bonus> & records,
		newHorizonsGraveDust::EffectOperation operation) const;
	void preflightEffectChanges(const SetStackEffect & effects) const override;
	void validateOrdinaryEffectChanges(const SetStackEffect & effects,
		const StackWithBonuses * currentOverride = nullptr) const;
	std::map<uint32_t, std::shared_ptr<StackWithBonuses>> stackStates;

	const Environment * env;

	HypotheticBattle(const Environment * ENV, Subject realBattle);
	/// Pure-query storage only; inherited by descendants, never attached to the live battle.
	const std::shared_ptr<MovementQueryCache> & movementQueryCache() const { return movementMemo; }
	void setMovementQueryCache(std::shared_ptr<MovementQueryCache> cache) { movementMemo = std::move(cache); }
	/// Caller retains its actual source lease through construction. Session owns
	/// controller/activation freshness; historical Batch is data, not authority.
	HypotheticBattle(const Environment * ENV, Subject realBattle,
		std::shared_ptr<const battle::OwnedBattleFrameBatch> batch);
	HypotheticBattle(const Environment * ENV, Subject realBattle,
		std::shared_ptr<const battle::OwnedBattleFrameBatch> batch,
		std::shared_ptr<battleSearch::SearchBudget> budget);
	const IBattleInfo * getBattle() const override { requireOwnedFrameSource(); return this; }
	std::optional<PlayerColor> getPlayerID() const override { requireOwnedFrameSource(); return BattleProxy::getPlayerID(); }
	int32_t getActivationSerial() const override;
	DamageEstimation calculateDmgRange(const BattleAttackInfo & info) const override;
	bool referenceForecastOnly() const noexcept { return forecastReferenceOnly; }
	void useReferenceForecast()
	{
		if(compactForecast || compactReadSession) throw std::logic_error("Reference route must precede compact mutation");
		forecastReferenceOnly = true;
		compactAdmissionAttempted = true;
	}
	const forecast::State * forecastState() const { return compactForecast ? &*compactForecast : nullptr; }
	bool battleCanTargetEmptyHex(const battle::Unit * attacker) const override;
	void configurePassingLines(const battle::Unit * mover, ReachabilityInfo::Parameters & params) const override;
	std::vector<SpellID> getAvailableBeneficialSpells(const battle::Unit * caster, const battle::Unit * target) const override;
	std::vector<SpellID> getAvailableRandomCreatureSpells(const battle::Unit * caster, const battle::Unit * target) const override;
	int battleGetSurrenderCost(const PlayerColor & player) const override;
	std::vector<PossiblePlayerBattleAction> getClientActionsForStack(const CStack * stack, const BattleClientInterfaceData & data) override;
	const std::map<CreatureID, TQuantity> & getDemonicReserve(BattleSide side) const override;
	VisibleHeroPolicy battleGetVisibleHeroPolicy(BattleSide side) const override;
	PlayerColor getSidePlayer(BattleSide side) const override;
	using CBattleInfoCallback::getAccessibility;
	AccessibilityInfo getAccessibility() const override;
	int32_t getBloodrageRank(BattleSide side) const override { return bloodrageRanks.at(side); }
	std::shared_ptr<InitialExportBattleSubject> initialExportSubject() const;

	bool unitHasAmmoCart(const battle::Unit * unit) const override;
	int unitWarfareStatBonus(const battle::Unit * unit) const override;
	const battle::IUnitEnvironment * unitEnvironment() const { return &projectedUnitEnvironment; }
	PlayerColor unitEffectiveOwner(const battle::Unit * unit) const override;
	int unitSylvanTacticsSpeed(const battle::Unit * unit, int turn = 0) const override { return battleSylvanTacticsSpeed(unit, turn); }
	int unitSylvanTacticsInitiativePercent(const battle::Unit * unit) const override { return battleSylvanTacticsInitiativePercent(unit); }
	int unitFortuneSpeed(const battle::Unit * unit) const override { return battleFortuneSpeed(unit); }
	int unitSpeedBonus(const battle::Unit * unit) const override { return battleBloodrageSpeed(unit); }
	newHorizonsCartEffects::UnitPassives unitCartPassives(const battle::Unit * unit) const override;
	bool unitSlowAffectsSpeed(const battle::Unit * unit) const override;
	newHorizonsNecromancy::CombatPassives unitNecromancyPassives(const battle::Unit * unit) const override;
	newHorizonsElementalAttunement::UnitPassives unitElementalAttunement(const battle::Unit * unit) const override;
	const newHorizonsElementalAttunement::Profile & getElementalAttunementProfile(BattleSide side) const override
	{ return forecastSide(side)->attunement; }
	uint8_t getElementalAttunementMask(BattleSide side) const override { return forecastSide(side)->attunementMask; }
	void setElementalAttunementMask(BattleSide side, uint8_t mask) override;
	int unitBloodragePainIncrement(const battle::Unit * unit) const override;
	bool unitHasVeteranCohesion(const battle::Unit * unit) const override;
	std::optional<int> unitMagicResistance(const battle::Unit * unit) const override;
	std::optional<std::pair<int32_t, int32_t>> unitMoraleLimits(const battle::Unit * unit) const override;
	int unitAdditionalRetaliations(const battle::Unit * unit) const override
	{
		return battleBloodrageRetaliations(unit)
			+ newHorizonsPassiveDivineMandate::activeOrderRiders(*this, unit).extraRetaliations;
	}

	std::shared_ptr<StackWithBonuses> getForUpdate(uint32_t id);
	/// Invocation-local certificate only; does not skip or alter any cast mutation.
	bool beginLifeDrainFriendlyObservation(uint32_t id) noexcept;
	bool finishLifeDrainFriendlyObservation() noexcept;
	void cancelLifeDrainFriendlyObservation() noexcept;

	BattleID getBattleID() const override;
	ui8 getTacticDist() const override;
	BattleSide getTacticsSide() const override;
	const BattleDeploymentState & getDeploymentState() const override { return deploymentState; }
	void setDeploymentState(const BattleDeploymentState & state) override;
	const RapidResponseState & getRapidResponseState(BattleSide side) const override;
	void setRapidResponseState(BattleSide side, const RapidResponseState & state) override;
	/// Forecast a real completion, not Wait/continuations. Caller retains earned extras ahead of queue.
	void completeRapidResponseActivation(uint32_t unitId);
	const newHorizonsCartEffects::State & getCartEffectState(BattleSide side) const override { return cartEffectStates.at(side); }
	void setCartEffectState(BattleSide side, const newHorizonsCartEffects::State & state) override
	{
		state.validate();
		cartEffectStates.at(side) = state;
	}
	const ReducedExtraActivationState & getReducedExtraActivationState(BattleSide side) const override;
	void setReducedExtraActivationState(BattleSide side, const ReducedExtraActivationState & state) override;
	const newHorizonsCrossSchoolFormula::State & getCrossSchoolFormulaState(BattleSide side) const override
	{
		static const newHorizonsCrossSchoolFormula::State empty;
		return side == BattleSide::ATTACKER || side == BattleSide::DEFENDER ? crossSchoolFormulaStates.at(side) : empty;
	}
	void setCrossSchoolFormulaState(BattleSide side, const newHorizonsCrossSchoolFormula::State & state) override;
	const SpellResponseState & getSpellResponseState(BattleSide side) const override;
	int32_t getExtendSpellLastRound(BattleSide side) const override { return extendSpellRounds.at(side); }
	void consumeExtendSpell(BattleSide side) override;
	void setSpellResponseState(BattleSide side, const SpellResponseState & state) override;
	const OverwhelmingFormulaState & getOverwhelmingFormulaState(BattleSide side) const override;
	void setOverwhelmingFormulaState(BattleSide side, const OverwhelmingFormulaState & state) override;
	std::optional<bool> heroOrderDamageStatePresence() const override;
	std::vector<HeroOrderState> getHeroOrderStates(BattleSide side) const override;
	std::shared_ptr<const std::vector<HeroOrderState>> preparedHeroOrderStates(BattleSide side) const override;
	const std::vector<HeroOrderState> & localHeroOrderStates(BattleSide side) const;
	std::optional<HeroOrderState> getHeroOrderState(BattleSide side, HeroCommand command) const override;
	std::optional<HeroOrderState> getHeroOrderState(BattleSide side) const override;
	std::vector<HeroOrderState> battleGetHeroOrderStates(BattleSide side) const override;
	std::optional<HeroOrderState> battleGetHeroOrderState(BattleSide side, HeroCommand command) const override;
	std::optional<HeroOrderState> battleGetHeroOrderState(BattleSide side) const override;
	HeroCommand getActiveOrder(BattleSide side) const override;
	const RelentlessAssaultState & battleGetRelentlessAssaultState(BattleSide side) const override;
	const RelentlessAssaultState & getRelentlessAssaultState(BattleSide side) const override;
	void setRelentlessAssaultState(BattleSide side, const RelentlessAssaultState & state) override;
	void recordRelentlessAssaultAttack(BattleSide side, uint32_t targetUnitId) override;
	/// Consume the copied Protect state immediately after hypothetical redirection, before effects resolve.
	bool consumeHeroOrderProtectInterception(uint32_t wardUnitId, uint32_t protectorUnitId);
	const HeroActionAllowanceState & getHeroActionAllowances(BattleSide side) const override;
	const newHorizonsCommand::ResourceState & getCommandResources(BattleSide side) const override
	{
		if(!commandResources.at(side)) throw std::logic_error("Projected Command resource observation unavailable");
		return *commandResources.at(side);
	}
	bool hasCommandResourceObservation(BattleSide side) const { return commandResources.at(side).has_value(); }
	void setCommandResources(BattleSide side, const newHorizonsCommand::ResourceState & state) override
	{
		if(!commandResources.at(side)) throw std::logic_error("Cannot replace an unavailable Command resource observation");
		state.validate(); commandResources.at(side) = state;
	}
	const newHorizonsCrisisCommand::State & getCrisisCommandState() const override { return crisisCommand; }
	void setCrisisCommandState(const newHorizonsCrisisCommand::State & state) override
	{
		state.validate(*this);
		const auto seize = state.seizeContextAfterTransition(crisisCommand, seizeInitiative);
		const bool returning = state.returns.size() < crisisCommand.returns.size();
		const auto originalActor = returning ? crisisCommand.returns.back().originalActor : activeUnitId;
		crisisCommand = state;
		seizeInitiative = seize;
		if(returning) activeUnitId = originalActor;
	}
	const MetamagicDoubleCastState & getMetamagicDoubleCastState(BattleSide side) const override
	{
		return subject->getBattle()->getMetamagicDoubleCastState(side);
	}
	const DoubleCommandState & getDoubleCommandState(BattleSide side) const override
	{
		return doubleCommandStates.at(side);
	}
	const PreCombatOrderState & getPreCombatOrderState(BattleSide side) const override
	{
		return preCombatOrderStates.at(side);
	}
	void setPreCombatOrderState(BattleSide side, const PreCombatOrderState & state) override;
	bool hasCompletedHeroSpellCast(BattleSide side) const override
	{ const auto & state = forecastSide(side); return state->ledger && state->ledger->completedHeroCast; }
	bool hasCompletedHeroSpellLevel(BattleSide side, int32_t level) const override;
	int32_t getCastSpells(BattleSide side) const override
	{ const auto & state = forecastSide(side); return state->ledger && state->ledger->completedCastCount
		? *state->ledger->completedCastCount : 0; }
	bool getChainGateArmed(BattleSide side) const override { return chainGateArmedStates.at(side); }
	bool getMasterGateUsed(BattleSide side) const override { return masterGateUsedStates.at(side); }
	uint8_t getPassiveDivineMandateUses(BattleSide side) const override { return passiveDivineMandateUses.at(side); }
	void setPassiveDivineMandateUses(BattleSide side, uint8_t uses) override;
	const WisdomCombatState & getWisdomCombatState(BattleSide side) const override;
	using ProjectedActionReceipt = HypotheticProjectedActionReceipt;
	struct ProjectedSpellAllowance
	{
		ProjectedActionReceipt action;
		HeroActionAllowanceState allowancesBefore;
		HeroActionAllowanceState allowancesAfter;
		SpellID spell;

		bool operator==(const ProjectedSpellAllowance &) const = default;
	};
	struct ProjectedOrderAllowance
	{
		ProjectedActionReceipt action;
		HeroActionAllowanceState allowancesBefore;
		HeroActionAllowanceState allowancesAfter;
		newHorizonsCommand::ResourceState commandResourcesBefore;

		bool operator==(const ProjectedOrderAllowance &) const = default;
	};
	std::optional<ProjectedSpellAllowance> prepareHeroSpellAllowance(BattleSide side, SpellID spell) const;
	std::optional<ProjectedOrderAllowance> prepareHeroOrderAllowance(BattleSide side) const;
	bool beginProjectedHeroAction(BattleSide side, const ProjectedSpellAllowance & prepared);
	bool beginProjectedHeroAction(BattleSide side, const ProjectedOrderAllowance & prepared);
	/// Captures and binds the canonical effects to this branch immediately before cleanup.
	std::optional<heroCommands::PreparedOrderEffects> beginProjectedHeroOrder(BattleSide side,
		HeroCommand command, const std::vector<uint32_t> & targets, const ProjectedOrderAllowance & prepared);
	/// Saved noncanonical Orders bind only their legacy command/target/mark before cleanup.
	bool beginProjectedLegacyHeroOrder(BattleSide side, HeroCommand command,
		const std::vector<uint32_t> & targets, const ProjectedOrderAllowance & prepared);
	bool projectAcceptedHeroSpell(BattleSide side, SpellID spell, uint32_t target,
		const ProjectedSpellAllowance & prepared, const std::vector<uint32_t> & affectedRecipients = {});
	bool projectAcceptedHeroOrder(BattleSide side, const ProjectedOrderAllowance & prepared);
	bool projectAcceptedHeroOrder(BattleSide side, HeroCommand command,
		const std::vector<uint32_t> & commandTargets, const ProjectedOrderAllowance & prepared);
	bool projectAcceptedHeroOrder(BattleSide side, const heroCommands::PreparedOrderEffects & effects,
		const ProjectedOrderAllowance & prepared);
	struct ProjectedOrderContinuation
	{
		enum class Kind { CURRENT_ACTOR, SECOND_WIND_ACTOR, REQUIRES_PROJECTION };
		Kind kind = Kind::REQUIRES_PROJECTION;
		std::optional<uint32_t> actor;
		/// Same unit-exchange horizon as spells; later Hero choices remain intact.
		bool futureHeroChoicesUnvalued = false;
		/// Deterministic mainline only; no Luck/Morale distribution was evaluated.
		bool orderRandomOutcomesUnvalued = false;
		/// Existing activation rules ran; native obstacle/Rebirth outcomes remain unvalued.
		bool activationEffectsUnvalued = false;
	};
	/// Call once after accepted Order effects, before evaluating the continuation.
	ProjectedOrderContinuation projectOrderContinuation(BattleSide side,
		const ProjectedOrderAllowance & prepared, const heroCommands::PreparedOrderEffects & effects);
	bool projectHeroSpellAllowance(BattleSide side, SpellID spell, uint32_t target);
	bool projectHeroOrderAllowance(BattleSide side);
	void setHeroOrderStates(BattleSide side, const std::vector<HeroOrderState> & states) override;
	void setHeroOrderState(BattleSide side, const std::optional<HeroOrderState> & state) override;
	std::optional<FocusFireState> getFocusFireState(BattleSide side) const override;
	void setFocusFireState(BattleSide side, const FocusFireState & state);
	ObstacleCList getAllObstacles() const override;
	bool hasObstacleChanges() const { return obstacleChanges; }
	bool hasWallChanges() const { return wallChanges; }
	EWallState getWallState(EWallPart part) const override;
	int32_t getWallStructuralHP(EWallPart part) const override;
	int32_t getWallStructuralMaximumHP(EWallPart part) const override;
	EGateState getGateState() const override;
	/// The existing intact defender gate opens before a committed flying return.
	void openGateForReturn();

	int32_t getActiveStackID() const override;
	int32_t getRound() const override;
	int32_t getMoraleExtraDamagePercent() const override { return subject->getBattle()->getMoraleExtraDamagePercent(); }
	int32_t getBattlecraftMasteryAwardRound(BattleSide side) const override;
	void awardBattlecraftMastery(BattleSide side, uint32_t unitId, int32_t round,
		BattlecraftMasteryAction action) override;
	bool armorerLastStandUsed(BattleSide side) const override;
	ArmorerDefiantState getArmorerDefiantState(BattleSide side) const override;
	const CGHeroInstance * getSideHero(BattleSide side) const override;
	void setArmorerDefiantState(BattleSide side, const ArmorerDefiantState & state) override;
	void consumeArmorerLastStand(BattleSide side) override;
	void applyArmorerLastStandDefend(uint32_t unitId);
	int32_t getBloodrageDamagePercent(BattleSide side) const override;
	int32_t getBloodrageCapPercent(BattleSide side) const override;
	int32_t getBloodrageSpeedBonus(BattleSide side) const override;
	int32_t getBloodrageAdditionalRetaliations(BattleSide side) const override;
	int32_t getBloodrageLowHealthIncrement(BattleSide side) const override;
	int32_t getBloodragePainIncrement(BattleSide side) const override;
	SylvanLuckState getSylvanLuckState(BattleSide side) const override { return fortuneStates.at(side); }
	SylvanLuckDamageFlags getSylvanLuckDamageFlags(BattleSide side) const override { return fortuneStates.at(side).damageFlags(); }
	PerfectFortuneState getPerfectFortuneState(BattleSide side) const override { return perfectFortuneStates.at(side); }
	LuckSerendipityState getLuckSerendipityState(BattleSide side) const override { return luckSerendipityStates.at(side); }
	void setLuckSerendipityState(BattleSide side, const LuckSerendipityState & state) override
	{
		state.validateTransitionFrom(luckSerendipityStates.at(side), getRound());
		luckSerendipityStates.at(side) = state;
	}
	void setPerfectFortuneState(BattleSide side, const PerfectFortuneState & state) override
	{
		state.validate();
		perfectFortuneStates.at(side) = state;
	}
	void setSylvanLuckState(BattleSide side, const SylvanLuckState & state) { fortuneStates.at(side) = state; }
	AdverseCombatRerollState getAdverseCombatRerollState(BattleSide side) const override
	{
		return adverseRerollStates.at(side);
	}
	void setAdverseCombatRerollState(BattleSide side, const AdverseCombatRerollState & state) override
	{
		if(state.used && !state.enabled)
			throw std::runtime_error("Adverse combat reroll expenditure without an enabled perk");
		adverseRerollStates.at(side) = state;
	}
	void endFortuneActivation()
	{
		for(auto side : {BattleSide::ATTACKER, BattleSide::DEFENDER})
			fortuneStates.at(side).endActivation();
		if(activeUnitId >= 0)
		{
			const auto unitId = static_cast<uint32_t>(activeUnitId);
			if(stackStates.contains(unitId) || subject->battleGetUnitByID(unitId))
				getForUpdate(unitId)->setActivationMovementBonus(0);
		}
	}
	/// A completed forecast action, not WAIT or a same-activation continuation.
	void completeNormalActivation(uint32_t unitId);
	MoraleSuppressionState getMoraleSuppressionState(BattleSide side) const override
	{
		return moraleSuppressionStates.at(side);
	}
	void setMoraleSuppressionState(BattleSide side, const MoraleSuppressionState & state) override
	{
		state.validate();
		moraleSuppressionStates.at(side) = state;
	}
	/// Bounded expected activation delta: the first available suppression protects one prospective event,
	/// not every stack or every round in the evaluated spell's duration.
	float projectMoraleActivationDelta(const battle::Unit * original, const battle::Unit * projected,
		float before, float after, float horizon);
	LuckRollRules getLuckRollRules() const override { return fortuneRollRules; }
	bool getRawFinalDirectPhysicalLuckPolicy() const override { return fortuneRollRules.finalDirectPhysicalMultiplier; }

	/// Apply Luck history in an isolated or selected branch, never live state.
	/// Record-only mode expires one-strike modifiers before subsequent blows;
	/// post-hit aftermath is applied separately once using the captured outcome.
	bool fortuneStrikeIsCertain(const BattleAttackInfo & attack) const;
	ProjectedLuckOutcome captureFortuneStrikeOutcome(const BattleAttackInfo & attack) const;
	/// Deterministic post-hit cleansing only; stochastic Freezing Touch is valued,
	/// never materialized as a guaranteed marker in a forecast.
	void projectFrozenShatter(const BattleAttackInfo & attack,
		const std::vector<std::pair<uint32_t, int64_t>> & hits);
	void projectFortuneStrike(const BattleAttackInfo & attack,
		const std::vector<std::pair<uint32_t, int64_t>> & hits,
		battle::CUnitState * attackerState, bool enemyStackKilled,
		std::optional<ProjectedLuckOutcome> resolvedLuck = std::nullopt, bool applyAftermath = true,
		std::optional<bool> capturedPerfectFortune = std::nullopt,
		BattleSide capturedPerfectFortuneSide = BattleSide::NONE,
		BattleSide capturedLuckSerendipitySide = BattleSide::NONE,
		std::optional<bool> capturedLuckSerendipityOrdinaryAttack = std::nullopt);
	/// Project only New Horizons Hex of Pain's registered AFTER_ATTACK trigger.
	/// Other COMBAT_EVENT_TRIGGER effects are intentionally outside this model.
	int64_t projectHexOfPainStrike(const BattleAttackInfo & attack,
		const std::vector<std::pair<uint32_t, int64_t>> & hits, int32_t attackIndex = 0);

	battle::Units getUnitsIf(const battle::UnitFilter & predicate) const override;
	const battle::Unit * battleGetUnitByID(uint32_t id) const override;

	void nextRound() override;
	void nextRound(HypotheticLifecycleTiming * timing);
	void nextTurn(uint32_t unitId, BattleUnitTurnReason reason) override;
	void nextTurn(uint32_t unitId, BattleUnitTurnReason reason, HypotheticLifecycleTiming * timing);
	bool wasCurrentActivationForfeited(uint32_t unitId) const;
	bool currentForfeitCompleted(uint32_t unitId) const;
	void completeForfeitedActivation(uint32_t unitId);
	void finishProjectedActivation(uint32_t unitId);
	void nextTurnPreservingForfeit(uint32_t unitId, BattleUnitTurnReason reason,
		HypotheticLifecycleTiming * timing = nullptr);
	/// Compatibility entry for existing Frozen callers; same typed forfeit path.
	void nextTurnPreservingFrozenForfeit(uint32_t unitId, BattleUnitTurnReason reason,
		HypotheticLifecycleTiming * timing = nullptr);
	/// Explicit accepted positive-Morale projection, not an RNG or reason-based grant.
	bool projectEarnedMoraleActivation(uint32_t unitId);

	void addUnit(uint32_t id, const JsonNode & data) override;
	void updateUnit(uint32_t id, const JsonNode & data, int64_t healthDelta) override;
	void moveUnit(uint32_t id, const BattleHex & destination) override;
	/// Explicit ordinary movement only: spell/forced moveUnit callers never react.
	std::vector<ProjectedOverwatchHit> projectVoluntaryMovement(uint32_t id, const BattleHex & destination,
		bool ownsMovementHistoryReceipt = true);
	void removeUnit(uint32_t id) override;
	void recordBloodrageTransition(const std::shared_ptr<StackWithBonuses> & unit, bool wasAlive);

	void addUnitBonus(uint32_t id, const std::vector<Bonus> & bonus) override;
	std::vector<Bonus> getLocalSpellEffects(uint32_t id) const override;
	battle::BattleEffectSnapshot captureBattleEffects(uint32_t id) const override;
	void exchangeBattleEffects(const battle::BattleEffectExchange & exchange) override;
	void updateUnitBonus(uint32_t id, const std::vector<Bonus> & bonus) override;
	void removeUnitBonus(uint32_t id, const std::vector<Bonus> & bonus) override;

	void setWallState(EWallPart partOfWall, EWallState state) override;
	void setWallStructuralHP(EWallPart partOfWall, int32_t hp) override;

	void addObstacle(const ObstacleChanges & changes) override;
	void updateObstacle(const ObstacleChanges& changes) override;
	void removeObstacle(uint32_t id) override;

	uint32_t nextUnitId() const override;
	bool hasReadyNativeRebirth(const battle::Unit * unit) const;
	const std::vector<ProjectedPlagueHit> & getProjectedPlagueHits() const { return projectedPlagueHits; }

	int64_t getActualDamage(const DamageRange & damage, int32_t attackerCount, vstd::RNG & rng) const override;
	std::vector<SpellID> getUsedSpells(BattleSide side) const override;
	uint8_t getStaffbreakerStacks(BattleSide side) const override;
	int64_t getResidualLifeDamage(BattleSide side) const override;
	int3 getLocation() const override;
	BattleLayout getLayout() const override;

	int32_t getTreeVersion() const;

	void makeWait(const battle::Unit * activeStack);

	void resetActiveUnit()
	{
		activeUnitId = -1;
	}


	ServerCallback * getServerCallback();
	const scripting::Pool & getScriptContextPool() const override;

private:
	void nextTurnImpl(uint32_t unitId, BattleUnitTurnReason reason, bool deferFrozenThaw,
		HypotheticLifecycleTiming * timing);
	void applyProjectedPoison(const std::shared_ptr<StackWithBonuses> & unit);
	void applyProjectedActivationStartEffects(uint32_t unitId,
		const std::shared_ptr<StackWithBonuses> & unit, BattleUnitTurnReason reason,
		HypotheticLifecycleTiming * timing);
	std::optional<HypotheticLifeDrainFriendlyObservation> lifeDrainFriendlyObservation;
	// Private prospective accepted replay only; never inherited or serialized.
	std::set<uint32_t> * acceptedReplayAcquisitions = nullptr;
	std::shared_ptr<StackWithBonuses> getForUpdateImpl(uint32_t id);
	void invalidateLifeDrainFriendlyObservation(uint32_t id) noexcept;
	newHorizonsCrisisCommand::State crisisCommand;
	/// AI-only finalized injury receipts; immutable targets are copied with branches.
	std::vector<ProjectedPlagueHit> projectedPlagueHits;
	BattleDeploymentState deploymentState;
	BattleSideArray<RapidResponseState> rapidResponseStates;
	BattleSideArray<ReducedExtraActivationState> reducedExtraActivationStates;
	BattleSideArray<newHorizonsCartEffects::State> cartEffectStates;
	/// Newest Order is last; updates by command preserve this issuance order.
	bool canonicalHeroOrderStates = false;
	BattleSideArray<std::shared_ptr<const std::vector<HeroOrderState>>> heroOrderStates;
	BattleSideArray<std::optional<newHorizonsCommand::ResourceState>> commandResources;
	BattleSideArray<newHorizonsHeroes::LeadershipComposition> leadershipCompositions;
	BattleSideArray<DoubleCommandState> doubleCommandStates;
	BattleSideArray<PreCombatOrderState> preCombatOrderStates;
	/// Branch-local per-side round stamp for Battlefield Mastery's first Wait/Defend award.
	BattleSideArray<int32_t> battlecraftMasteryAwardRounds;
	/// Branch-local once-per-combat consumption for Armorer's first qualifying Last Stand.
	BattleSideArray<bool> armorerLastStandUsedStates;
	BattleSideArray<ArmorerDefiantState> armorerDefiantStates;
	BattleSideArray<bool> chainGateArmedStates;
	BattleSideArray<bool> masterGateUsedStates;
	BattleSideArray<uint8_t> passiveDivineMandateUses;
	void restoreProjectedNormalMana(const SetMana & packet);
	BattleSideArray<uint64_t> projectedActionEpochs{};
	BattleSideArray<std::optional<ProjectedSpellAllowance>> begunProjectedSpellAllowances{};
	BattleSideArray<std::optional<uint64_t>> recordedWisdomActionEpochs{};
	BattleSideArray<std::optional<ProjectedOrderAllowance>> begunProjectedOrderAllowances{};
	struct BoundProjectedOrderEffects
	{
		const HypotheticBattle * owner = nullptr;
		heroCommands::PreparedOrderEffects effects;
		std::vector<uint32_t> targets;
	};
	BattleSideArray<std::optional<BoundProjectedOrderEffects>> begunProjectedOrderEffects{};
	struct BoundProjectedLegacyOrder
	{
		const HypotheticBattle * owner = nullptr;
		HeroCommand command = HeroCommand::NONE;
		std::vector<uint32_t> targets;
		std::optional<FocusFireState> focusFire;
	};
	BattleSideArray<std::optional<BoundProjectedLegacyOrder>> begunProjectedLegacyOrders{};
	void applyProjectedLegacyHeroOrder(BattleSide side);
	bool commitProjectedHeroOrder(BattleSide side, const heroCommands::PreparedOrderEffects * effects,
		const ProjectedOrderAllowance & prepared, HeroCommand legacyCommand = HeroCommand::NONE);
	bool isCurrentPreparedSpellAction(BattleSide side, const ProjectedSpellAllowance & prepared,
		bool requireBegun) const;
	bool isCurrentPreparedOrderAction(BattleSide side, const ProjectedOrderAllowance & prepared,
		bool requireBegun) const;
	void beginProjectedHeroAction(BattleSide side, const ProjectedActionReceipt & receipt);
	void finishProjectedHeroAction(BattleSide side, const ProjectedSpellAllowance & prepared);
	void finishProjectedHeroAction(BattleSide side, const ProjectedOrderAllowance & prepared);
	std::map<BattleSide, std::optional<FocusFireState>> focusFireStates;
	BattleSideArray<RelentlessAssaultState> relentlessAssaultStates;
	BattleSideArray<newHorizonsCrossSchoolFormula::State> crossSchoolFormulaStates;
	BattleSideArray<int32_t> extendSpellRounds;
	BattleSideArray<int32_t> bloodrageRanks;
	BattleSideArray<int32_t> bloodrageDamagePercents;
	BattleSideArray<int32_t> bloodrageCaps;
	BattleSideArray<int32_t> bloodrageSpeedBonuses;
	BattleSideArray<int32_t> bloodrageAdditionalRetaliations;
	BattleSideArray<int32_t> bloodrageLowHealthIncrements;
	BattleSideArray<int32_t> bloodragePainIncrements;
	std::set<uint32_t> bloodrageDestroyedUnits;
	bool bloodrageFirstBloodUsed = false;
	BattleSideArray<SylvanLuckState> fortuneStates;
	BattleSideArray<PerfectFortuneState> perfectFortuneStates;
	BattleSideArray<LuckSerendipityState> luckSerendipityStates;
	BattleSideArray<AdverseCombatRerollState> adverseRerollStates;
	BattleSideArray<MoraleSuppressionState> moraleSuppressionStates;
	LuckRollRules fortuneRollRules;

	class HypotheticServerCallback : public ServerCallback
	{
	public:
		HypotheticServerCallback(HypotheticBattle * owner_);

		uint64_t beginSpellEvaluation(SpellEvaluationKind, BattleSide, const SpellID &) override;
		void admitSpellEvaluation(uint64_t, int32_t, bool) override;
		void allowSpellEvaluationDelegation(uint64_t) override;
		void endSpellEvaluation(uint64_t, bool) noexcept override;
		void complain(const std::string & problem) override;
		bool describeChanges() const override;
		void recordCrossSchoolFormulaCast(BattleSide side, const newHorizonsCrossSchoolFormula::Receipt & receipt) override;
		void recordArcaneInspirationEffects(const SetStackEffect & packet) override;
		void recordCompletedWisdomSpellCast(BattleSide side, const SpellID & spell, int32_t round, bool automatic) override;
		void recordCompletedHeroSpellCast(BattleSide side) override;
		void recordExtendSpellCast(BattleSide side) override { owner->consumeExtendSpell(side); }
		void recordCompletedHeroSpellCast(BattleSide side, int32_t spellLevel) override;
		void recordCompletedAutomaticHeroSpellCast(BattleSide side, const SpellID & spell,
			const spells::AutomaticHeroCastReceipt & receipt) override;

		vstd::RNG * getRNG() override;
		bool rollCombatAbility(const IBattleInfoCallback & battle, const battle::Unit & actor, int percentageChance) override;
		bool rollHostileCombatAbility(const IBattleInfoCallback & battle, const battle::Unit & actor,
			const battle::Unit & recipient, int percentageChance) override;
		bool resolveAdverseCombatRoll(const BattleID & battleID, BattleSide side,
			bool stochastic, bool adverseOnTrue, const std::function<bool()> & draw) override;

		void apply(CPackForClient & pack) override;

		void apply(BattleLogMessage & pack) override;
		void apply(BattleStackMoved & pack) override;
		void apply(BattleUnitsChanged & pack) override;
		void apply(SetStackEffect & pack) override;
		void apply(StacksInjured & pack) override;
		void apply(BattleObstaclesChanged & pack) override;
		void apply(CatapultAttack & pack) override;
	private:
		HypotheticBattle * owner;
		RNGStub rngStub;
	};

	class HypotheticEnvironment : public Environment
	{
	public:
		HypotheticEnvironment(HypotheticBattle * owner_, const Environment * upperEnvironment);
		void closeNativeSource() noexcept { env = nullptr; }

		const Services * services() const override;
		const BattleCb * battle(const BattleID & battleID) const override;
		const GameCb * game() const override;

	private:
		HypotheticBattle * owner;
		const Environment * env;
	};

	int32_t bonusTreeVersion;
	int32_t activeUnitId;
	int32_t projectedRound;
	ObstacleCList projectedObstacles;
	bool obstacleChanges = false;
	std::map<EWallPart, EWallState> projectedWalls;
	std::map<EWallPart, int32_t> projectedStructuralHP;
	std::map<EWallPart, int32_t> projectedStructuralMaximumHP;
	bool canonicalStructuralHP = false;
	EGateState initialGateState = EGateState::NONE;
	bool wallChanges = false;
	mutable uint32_t nextId;

	std::unique_ptr<HypotheticServerCallback> serverCallback;
	std::unique_ptr<HypotheticEnvironment> localEnvironment;
};
