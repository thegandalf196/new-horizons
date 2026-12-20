/*
 * BattleSpellMechanics.h, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */

#pragma once
#include "ResistanceSample.h"

#include "ISpellMechanics.h"

#include "effects/Effects.h"
#include "../battle/RedemptionEvent.h"
#include <span>

struct BattleSpellCast;
struct BattleStackAttacked;

namespace battle
{
	using Units = boost::container::small_vector<const Unit *, 4>;
}

namespace spells
{

class DLL_LINKAGE BattleSpellMechanics : public BaseMechanics
{
public:
	BattleSpellMechanics(const IBattleCast * event, std::shared_ptr<effects::Effects> effects_, std::shared_ptr<IReceptiveCheck> targetCondition_);
	virtual ~BattleSpellMechanics();
	int32_t getFrailtyRecipientMultiplierBasisPoints(const battle::Unit *) const override;

	/// Effects-only forecasting must never bypass HERO/automatic completion.
	bool isFiniteCreatureForecast() const
	{
		return mode == Mode::CREATURE_ACTIVE && getUnitCaster() && !getHeroCaster()
			&& !getAutomaticHeroCast().automatic();
	}

	bool hasResolvedHeroLuck() const { return heroLuck.has_value(); }
	std::optional<newHorizonsMetamagic::OverflowPreview> metamagicOverflowReceipt() const override { return evaluatedOverflow; }
	void setMetamagicOverflowProjectionOutcome(newHorizonsMetamagic::OverflowProjectionOutcome outcome) override
	{ overflowProjectionOutcome = outcome; }
	void forEachEffect(const std::function<bool(const spells::effects::Effect &)> & fn) const override final;

	// TODO: ??? (what's the difference compared to cast?)
	void applyEffects(ServerCallback * server, const Target & targets, bool indirect, bool ignoreImmunity) const override;

	/// Returns false if spell can not be cast at all, e.g. due to not having any possible target on battlefield
	bool canBeCast(Problem & problem) const override;

	/// Returns false if spell can not be cast at specified target
	bool canBeCastAt(const Target & target) const override;
	bool canBeCastAt(const Target & target, Problem & problem) const override;

	// TODO: ??? (what's the difference compared to applyEffects?)
	void cast(ServerCallback * server, const Target & target) override final;
	// TODO: ??? (what's the difference compared to cast?)
	void castEval(ServerCallback * server, const Target & target) override final;
	std::span<const uint32_t> getResolvedHeroRecipients() const override;
	std::span<const BattleStackAttacked> getResolvedHeroInjuries() const override;
	std::optional<newHorizonsVengefulVines::ProjectionReceipt> vengefulVinesProjectionReceipt() const override
	{
		return vinesProjectionReceipt;
	}

	std::optional<newHorizonsLifeDrain::ProjectionReceipt> lifeDrainProjectionReceipt() const override
	{
		return lifeDrainReceipt;
	}

	/// Returns list of affected stack using currently configured target
	std::vector<const CStack *> getAffectedStacks(const Target & target) const override final;
	size_t getTargetedStackCount(const Target & target) const override final;
	bool isCountingSpellTargets() const override { return countingSpellTargets; }
	int64_t getTargetAwareEffectValue(const battle::Unit * target) const override;
	int32_t getTargetAwareManaCost(const Target & target) const override;
	BattleSide getEffectCasterSide() const override { return effectiveCasterSide(); }
	const newHorizonsMetamagic::CastProfile * getMetamagicCastProfile() const override
	{ return applyingRunicShare && runicOffensiveProfile ? &*runicOffensiveProfile : BaseMechanics::getMetamagicCastProfile(); }
	std::unique_ptr<Mechanics> runicReflectionView() const override;
	bool isRunicReflectionShare() const override { return applyingRunicShare; }
	int32_t getDirectCreatureActivationDamagePercent() const override
	{ return applyingRunicShare ? runicCreatureOutputPercent : BaseMechanics::getDirectCreatureActivationDamagePercent(); }
	int32_t getInspirationalLeaderCreatureDamagePercent() const override
	{ return applyingRunicShare ? runicCreatureInspirationPercent : BaseMechanics::getInspirationalLeaderCreatureDamagePercent(); }

	/// Returns list of target types that can be targeted by spell
	std::vector<AimType> getTargetTypes() const override final;

	/// Returns true if spell can be cast on unit
	bool isReceptive(const battle::Unit * target) const override;
	bool isSmart() const override;

	/// Returns true if unit would resist the spell due to magic resistance
	bool wouldResist(const battle::Unit * unit) const override;
	battle::DamageContext spellDamageContext(const battle::Unit & recipient) const override;
	bool wouldResistOverflow(const battle::Unit * unit) const;
	bool isOverflowRecipientReceptive(const battle::Unit * unit) const;
	RecipientConditionResult checkOverflowRecipient(const battle::Unit * unit) const;
	void recordResistanceShare(const effects::Effect * effect, const battle::Unit * unit, size_t index) const override;
	void recordResistanceDamageShare(const effects::Effect * effect, const battle::Unit * unit, int64_t raw) const override;
	using BaseMechanics::ownerMatches;
	bool ownerMatches(const battle::Unit * unit, bool sameOwner) const override;

	/// Returns list of hexes that are affected by spell assuming cast at centralHex
	BattleHexArray rangeInHexes(const BattleHex & centralHex) const override;

	Target canonicalizeTarget(const Target & aim) const override;

	const Spell * getSpell() const override;

	bool counteringSelector(const Bonus * bonus) const;

private:
	std::vector<uint32_t> evaluatedHeroRecipients;
	std::vector<BattleStackAttacked> evaluatedHeroInjuries;
	struct RunicCasterLifetime
	{
		BattleSpellMechanics & mechanics;
		const Caster * original;
		const battle::Unit * originalUnit;
		bool paysCasts;
		explicit RunicCasterLifetime(BattleSpellMechanics &);
		~RunicCasterLifetime();
		RunicCasterLifetime(const RunicCasterLifetime &) = delete;
		void spendMana(ServerCallback *, int32_t) const;
	};
	struct RunicReadOnlyView {};
	BattleSpellMechanics(const BattleSpellMechanics & source, RunicReadOnlyView);
	bool runicReadOnly = false;
	bool runicRetiredCaster = false;
	bool canCastCure(Problem & problem, const CGHeroInstance * castingHero) const;
	void applyCureCleanse(ServerCallback * server, const Target & target, bool projection) const;
	struct ResistanceRoll
	{
		uint32_t unitId;
		int probabilityBasisPoints;
		bool resisted;
		bool resolved = false;
		ResistanceSample sample;
		bool metamagicRetried = false;
	};

	struct RunicShare
	{
		const effects::Effect * effect;
		uint32_t unitId;
		size_t index;
		int64_t capturedCount = 0;
		int64_t rawDamage = -1;
		uint32_t reflectorId = std::numeric_limits<uint32_t>::max();
	};
	std::unique_ptr<Caster> runicCreatureCaster;
	std::optional<newHorizonsMetamagic::CastProfile> runicOffensiveProfile;
	int32_t runicCreatureOutputPercent = 100;
	int32_t runicCreatureInspirationPercent = 100;
	bool applyingRunicShare = false;
	mutable std::vector<RunicShare> pendingRunicShares;
	std::vector<RunicShare> reflectedRunicShares;
	bool isRunicReflection(const battle::Unit * unit) const;
	void recordResistanceShares(const effects::Effects::EffectsToApply & prepared) const;
	const battle::Unit * chooseRunicRecipient(const std::vector<RunicShare> & shares, vstd::RNG & rng, const battle::Unit * reflector) const;
	void prepareRunicReflections(BattleSpellCast & cast, vstd::RNG & rng, bool late = false);
	void applyRunicReflections(ServerCallback * server);

	std::optional<BattleCast> eventSnapshot;
	mutable bool countingSpellTargets = false;
	std::optional<newHorizonsMetamagic::OverflowPreview> evaluatedOverflow;
	newHorizonsMetamagic::OverflowProjectionOutcome overflowProjectionOutcome = newHorizonsMetamagic::OverflowProjectionOutcome::Nominal;
	std::shared_ptr<effects::Effects> effects;
	std::shared_ptr<IReceptiveCheck> targetCondition;

	battle::Units affectedUnits;
	mutable std::map<uint32_t, battle::VowCasualtyQuota> spellCasualtyQuotas;
	mutable battle::RedemptionEvent spellRedemption;
	mutable int64_t witheringHexPrimary = -1;
	mutable std::set<uint32_t> resistantUnitIds; // ids of units that would resist the spell (used in chain lightning computation)
	mutable std::vector<ResistanceRoll> resistanceRolls;
	ServerCallback * activeResistanceServer = nullptr;
	vstd::RNG * activeResistanceRng = nullptr;
	effects::Effects::EffectsToApply effectsToApply;
	std::optional<newHorizonsVengefulVines::ProjectionReceipt> vinesProjectionReceipt;
	std::optional<newHorizonsLifeDrain::ProjectionReceipt> lifeDrainReceipt;
	struct PreparedProjectionReceipts
	{
		std::optional<newHorizonsVengefulVines::ProjectionReceipt> vines;
		std::optional<newHorizonsLifeDrain::ProjectionReceipt> lifeDrain;
	};
	PreparedProjectionReceipts prepareProjectedEffects(const Target & target, bool completedHeroProjection);
	bool delegateConcentratedProjection(ServerCallback * server, const Target & target, uint64_t evaluationToken);

	struct CompoundMirrorEffect
	{
		Mode sourceMode;
		effects::Effects::EffectsToApply effects;
	};

	bool usesCompoundMirror() const;
	bool prepareCompoundMirror(ServerCallback * server, BattleSpellCast & sc, vstd::RNG & rng,
		const Target & target, std::vector<CompoundMirrorEffect> & result);
	BattleSide effectiveCasterSide() const;
	void prepareResistanceRolls(vstd::RNG & rng, const Target & target, const Target & spellTarget,
		bool naturesWrath, bool realityWarp, const battle::Units & wrathConductors);
	void beforeCast(ServerCallback * server, BattleSpellCast & sc, vstd::RNG & rng, const Target & target);
	void beforeCast(ServerCallback * server, BattleSpellCast & sc, vstd::RNG & rng, const Target & target,
		std::vector<CompoundMirrorEffect> * compoundMirrorEffects);
	bool isReflected(ServerCallback * server, const battle::Unit * unit, vstd::RNG & rng);
	bool wouldResistOrdinary(const battle::Unit * unit) const;
	void reflect(ServerCallback * server, BattleSpellCast & sc, vstd::RNG & rng, const battle::Unit * unit);
	const battle::Unit * getRandomUnit(vstd::RNG & rng, const BattleSide & side);
	const battle::Unit * getRandomUnitForOwner(vstd::RNG & rng, PlayerColor owner);

	battle::Units collectTargets() const;

	void doRemoveEffects(ServerCallback * server, const battle::Units & targets, const CSelector & selector);

	BattleHexArray spellRangeInHexes(const BattleHex & centralHex) const;

	Target transformSpellTarget(const Target & aimPoint) const;
	Target transformOrdinarySpellTarget(const Target & aimPoint) const;
	battle::Units transformedRecipients(const Target & aim, bool prospectiveCost) const;

	bool canCastAtTarget(const battle::Unit * target) const;
};

/// True when a non-massive, single-creature spell directly selects an opposing Sanctified stack.
/// Multi-target spell identities, location casts, and secondary effects remain unaffected.
DLL_LINKAGE bool targetsSanctifiedStackDirectly(const Mechanics & mechanics, const Target & target);

}
