/*
 * ISpellMechanics.h, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */

#pragma once

#include <limits>
#include <span>
#include <map>
#include <utility>

#include <vcmi/spells/Magic.h>
#include <vcmi/ServerCallback.h>

#include "AutomaticHeroCast.h"
#include "NewHorizonsMetamagicOverflow.h"
#include "../battle/Destination.h"
#include "../battle/BattleSide.h"
#include "../battle/UnitShieldState.h"
#include "../battle/CreatureAbility.h"
#include "../battle/NewHorizonsHeroLuck.h"
#include "../int3.h"
#include "../GameConstants.h"
#include "../bonuses/Bonus.h"
#include "NewHorizonsVengefulVines.h"
#include "NewHorizonsLifeDrainProjection.h"
#include "SpellEffectScalingProfile.h"
#include "SpellDamageBonuses.h"
#include "HeroSpellCastContext.h"
#include "../entities/hero/NewHorizonsSchoolSpellcraft.h"

struct Query;
struct BattleStackAttacked;
class IBattleState;
class CreatureService;
class CMap;
class IGameInfoCallback;
class CBattleInfoCallback;
class JsonNode;
class CStack;
class CGObjectInstance;
class CGHeroInstance;
class Creature;
class IAdventureSpellEffect;
class MetaString;
namespace newHorizonsMagic { struct FrailtyAccumulation; }

namespace spells
{
class Service;
class Spell;

/// Numerical damage sources admitted by the current hero-spell pipeline.
/// Count-based creature execution is not HP damage, even if flagged offensive.
DLL_LINKAGE bool heroLuckDamageEligible(const Spell & spell, const JsonNode & savedMagicRules);
DLL_LINKAGE int64_t scaleHeroLuckDamage(int64_t damage, int32_t multiplierPercent);

/// Immutable provenance of an already-resolved effect. No casting resources or RNG.
struct DLL_LINKAGE RecipientConditionContext
{
	const Spell * const source;
	const SpellID family;
	const int32_t spellLevel;
	const bool newHorizonsV3;
	const std::optional<bool> originalCasterOpposesRecipient;
	const std::optional<int64_t> maximumTargetHealth;
};

enum class RecipientConditionResult
{
	LEGAL,
	ILLEGAL,
	UNSUPPORTED_CONDITION,
	MISSING_CASTER_PROVENANCE,
	MISSING_HEALTH_CAPTURE,
	INVALID_CONTEXT
};
	namespace effects
	{
		class Effect;
	}
}

namespace vstd
{
	class RNG;
}

namespace scripting
{
	class Service;
}

///callback to be provided by server
class DLL_LINKAGE SpellCastEnvironment : public ServerCallback
{
public:
	virtual ~SpellCastEnvironment() = default;

	virtual const CMap * getMap() const = 0;
	virtual const IGameInfoCallback * getCb() const = 0;

	virtual void createBoat(const int3 & visitablePosition, BoatId type, PlayerColor initiator) = 0;
	virtual bool moveHero(ObjectInstanceID hid, int3 dst, EMovementMode mode) = 0;	//TODO: remove
	virtual void showGarrisonDialog(ObjectInstanceID upobj, ObjectInstanceID hid, bool removableUnits, const MetaString & customTitle) = 0;

	virtual void genericQuery(Query * request, PlayerColor color, std::function<void(std::optional<int32_t>)> callback) = 0;//TODO: type safety on query, use generic query packet when implemented
	/// Prepares a per-cast completion callback. It is invoked only if the
	/// adventure spell's effects complete successfully.
	virtual std::function<void()> prepareAdventureSpellCastCompletion(const spells::Caster *, SpellID) { return {}; }
};

namespace spells
{

/// Scales an identified Spell-Power-derived numerator by an absolute
/// basis-point coefficient and Empower percentage. Fixed
/// spell bases and level-power components must stay outside the input.
DLL_LINKAGE int64_t scaleSpellPowerComponentWithCoefficientBasisPoints(int64_t numerator, int32_t divisor,
	int32_t coefficientBasisPoints, int32_t empowerSpellBonusPercent = 0,
	int32_t damageSpecialtyPercent = 0);

class DLL_LINKAGE IBattleCast
{
public:
	using Value = int32_t;
	using Value64 = int64_t;

	using OptionalValue = std::optional<Value>;
	using OptionalValue64 = std::optional<Value64>;

	virtual const CSpell * getSpell() const = 0;
	virtual Mode getMode() const = 0;
	virtual const Caster * getCaster() const = 0;
	virtual const CBattleInfoCallback * getBattle() const = 0;

	virtual OptionalValue getSpellLevel() const = 0;

	virtual OptionalValue getEffectPower() const = 0;
	virtual OptionalValue getEffectDuration() const = 0;
	/// The given duration replaces every duration that the spell computes itself.
	virtual bool isEffectDurationExact() const { return false; }
	virtual bool isConcentrated() const { return false; }
	virtual bool hasSpellcraftTargetSnapshot() const { return false; }
	virtual std::optional<newHorizonsHeroes::SpellcraftCastContext> getSpellcraftContext() const { return std::nullopt; }
	virtual std::optional<int32_t> getHerbalSurgeonRegenerationPercent() const { return std::nullopt; }
	/// Reserved historical Cure selection metadata; current casts require NONE.
	virtual SpellID getCureAffliction() const { return SpellID::NONE; }
	virtual std::string getCurePhysicalAffliction() const { return {}; }
	virtual std::string getCureProjectionKind() const { return {}; }
	virtual std::vector<std::pair<int32_t, SpellID>> getPurifyChoices() const { return {}; }
	/// Server-side passive effects such as canonical Fire Wall may explicitly
	/// target either side.  Ordinary casts retain their spell-defined smart
	/// targeting when this remains false.
	virtual bool getForceNonSmartTargeting() const { return false; }
	virtual bool getSelectiveDispel() const { return false; }
	virtual bool getMassSlow() const { return false; }
	virtual int32_t getShadowGiftSacrificePercent() const { return 0; }
	virtual AutomaticHeroCastReceipt getAutomaticHeroCast() const { return {}; }
	virtual creatureAbility::Descriptor getCreatureAbilityDescriptor() const { return {}; }
	virtual std::optional<newHorizonsHeroLuck::Receipt> getHeroLuck() const { return std::nullopt; }

	virtual OptionalValue64 getEffectValue() const = 0;

	virtual bool isForceMassive() const = 0;
};

///all parameters of particular cast event
class DLL_LINKAGE BattleCast : public IBattleCast
{
public:
	bool forceMassive = false; // force this cast to be massive regardless of the spell default

	//normal constructor
	BattleCast(const CBattleInfoCallback * cb_, const Caster * caster_, const Mode mode_, const CSpell * spell_);

	virtual ~BattleCast();


	///IBattleCast
	const CSpell * getSpell() const override;
	Mode getMode() const override;
	const Caster * getCaster() const override;
	const CBattleInfoCallback * getBattle() const override;

	OptionalValue getSpellLevel() const override;

	OptionalValue getEffectPower() const override;
	OptionalValue getEffectDuration() const override;
	bool isEffectDurationExact() const override { return effectDurationExact; }
	bool isConcentrated() const override { return concentration; }
	bool hasSpellcraftTargetSnapshot() const override { return concentrationClassified; }
	std::optional<newHorizonsHeroes::SpellcraftCastContext> getSpellcraftContext() const override { return spellcraftContext; }
	std::optional<int32_t> getHerbalSurgeonRegenerationPercent() const override { return herbalSurgeonRegenerationPercent; }
	/// One unboosted deterministic target pass precedes final numerical construction.
	std::unique_ptr<Mechanics> mechanicsForTarget(const Target & target) const;
	SpellID getCureAffliction() const override;
	std::string getCurePhysicalAffliction() const override;
	std::string getCureProjectionKind() const override;
	std::vector<std::pair<int32_t, SpellID>> getPurifyChoices() const override;
	bool getForceNonSmartTargeting() const override;
	bool getSelectiveDispel() const override;
	bool getMassSlow() const override;
	int32_t getShadowGiftSacrificePercent() const override;
	AutomaticHeroCastReceipt getAutomaticHeroCast() const override;
	creatureAbility::Descriptor getCreatureAbilityDescriptor() const override { return creatureAbilityDescriptor; }
	std::optional<newHorizonsHeroLuck::Receipt> getHeroLuck() const override;

	OptionalValue64 getEffectValue() const override;

	bool isForceMassive() const override;

	void setSpellLevel(Value value);

	void setEffectPower(Value value);
	void setEffectDuration(Value value);
	void setExactEffectDuration(Value value);
	void setCureAffliction(SpellID value);
	void setCurePhysicalAffliction(std::string value);
	/// Internal detached evaluation outcome, never a submitted action or accepted live cast option.
	void setCureProjectionKind(std::string value);
	void setPurifyChoices(std::vector<std::pair<int32_t, SpellID>> value);
	void setForceNonSmartTargeting(bool value);
	void setSelectiveDispel(bool value);
	void setMassSlow(bool value);
	void setShadowGiftSacrificePercent(int32_t value);
	void setAutomaticHeroCast(AutomaticHeroCastReceipt value);
	void setCreatureAbilityDescriptor(creatureAbility::Descriptor value);
	void setHeroLuck(const newHorizonsHeroLuck::Receipt & value);

	void setEffectValue(Value64 value);

	///only apply effects to specified targets
	void applyEffects(ServerCallback * server, const Target & target, bool indirect = false, bool ignoreImmunity = false) const;

	///normal cast
	void cast(ServerCallback * server, Target target);

	///cast evaluation
	void castEval(ServerCallback * server, Target target);

	///cast with silent check for permitted cast
	bool castIfPossible(ServerCallback * server, Target target);

private:
	///spell school level
	OptionalValue magicSkillLevel;

	///actual spell-power affecting effect values
	OptionalValue effectPower;
	///actual spell-power affecting effect duration
	OptionalValue effectDuration;
	bool effectDurationExact = false;

	bool concentration = false;
	bool concentrationClassified = false;
	std::optional<newHorizonsHeroes::SpellcraftCastContext> spellcraftContext;
	std::optional<int32_t> herbalSurgeonRegenerationPercent;
	void captureOriginalSpellSpecialties();

	///for Archangel-like casting
	OptionalValue64 effectValue;
	/// Reserved historical Cure source selection, retained for wire compatibility.
	SpellID cureAffliction = SpellID::NONE;
	std::string curePhysicalAffliction;
	std::string cureProjectionKind;
	std::vector<std::pair<int32_t, SpellID>> purifyChoices;
	bool forceNonSmartTargeting = false;
	bool selectiveDispel = false;
	bool massSlow = false;
	int32_t shadowGiftSacrificePercent = 0;
	AutomaticHeroCastReceipt automaticHeroCast;
	creatureAbility::Descriptor creatureAbilityDescriptor;
	std::optional<newHorizonsHeroLuck::Receipt> heroLuck;

	Mode mode;
	const CSpell * spell;
	const CBattleInfoCallback * cb;
	const Caster * caster;
};

class DLL_LINKAGE ISpellMechanicsFactory
{
public:
	virtual ~ISpellMechanicsFactory();

	virtual std::unique_ptr<Mechanics> create(const IBattleCast * event) const = 0;
	virtual RecipientConditionResult checkRecipient(const RecipientConditionContext &, const battle::Unit *) const
	{
		return RecipientConditionResult::UNSUPPORTED_CONDITION;
	}

	static std::unique_ptr<ISpellMechanicsFactory> get(const CSpell * s);

protected:
	const CSpell * spell;

	ISpellMechanicsFactory(const CSpell * s);
};

class DLL_LINKAGE Mechanics : public scripting::ApiRawPointer<Mechanics>
{
public:
	/// A resolved cast outcome only; no RNG. Count-based executions deliberately
	/// do not use this numerical HP-damage operation.
	virtual int32_t getHeroLuckDamageMultiplierPercent() const { return 100; }
	int64_t scaleHeroLuckDamage(int64_t damage) const;
	virtual ~Mechanics();

	virtual void forEachEffect(const std::function<bool(const effects::Effect &)> & fn) const
	{ }

	template<class T>
	const T * findEffect() const
	{
		const T * found = nullptr;
		forEachEffect([&found](const effects::Effect & e)
		{
			if(auto p = dynamic_cast<const T *>(&e))
			{
				found = p;
				return true;
			}
			return false;
		});
		return found;
	}

	virtual bool adaptProblem(ESpellCastProblem source, Problem & target) const = 0;
	virtual bool adaptGenericProblem(Problem & target) const = 0;

	virtual BattleHexArray rangeInHexes(const BattleHex & centralHex) const = 0;
	virtual std::vector<const CStack *> getAffectedStacks(const Target & target) const = 0;
	virtual size_t getTargetedStackCount(const Target &) const { return 0; }
	virtual bool isCountingSpellTargets() const { return false; }
	virtual int64_t getTargetAwareEffectValue(const battle::Unit *) const { return getEffectValue(); }
	/// Immutable genuine-Hero facts captured once; recipient marks remain live
	/// in the actual/detached UnitState supplied to this mechanics instance.
	virtual bool isGenuineHeroCast() const { return false; }
	/// Overwhelming Formula: this direct hero cast ignores the additional points, or would
	/// if it were cast now. The cast and every forecast ask this one question.
	virtual bool carriesOverwhelmingFormula() const { return false; }
	/// The accepted cast that competes for the side's claim; 0 for a forecast.
	virtual uint64_t getOverwhelmingFormulaToken() const { return 0; }
	virtual battle::DamageContext spellDamageContext(const battle::Unit & recipient) const;
	virtual std::optional<newHorizonsMetamagic::OverflowPreview> metamagicOverflowReceipt() const { return {}; }
	virtual void setMetamagicOverflowProjectionOutcome(newHorizonsMetamagic::OverflowProjectionOutcome)
	{ throw std::logic_error("Custom mechanics cannot certify an Overflow projection outcome"); }
	virtual const newHorizonsMetamagic::CastProfile * getMetamagicCastProfile() const { return nullptr; }
	virtual int32_t getTargetAwareManaCost(const Target & target) const;
	Target getHandOfFateCollateralPool(const battle::Unit * primary) const;
	int64_t adjustMetamagicMagnitude(int64_t ordinary, const battle::Unit * recipient) const;
	int32_t adjustMetamagicDuration(int32_t ordinary, const battle::Unit * recipient) const;
	int32_t adjustMetamagicBonus(int32_t ordinary, const battle::Unit * recipient) const;

	virtual bool canBeCast(Problem & problem) const = 0;
	virtual bool canBeCastAt(const Target & target) const = 0;
	virtual bool canBeCastAt(const Target & target, Problem & problem) const = 0;

	virtual void applyEffects(ServerCallback * server, const Target & targets, bool indirect, bool ignoreImmunity) const = 0;

	virtual void cast(ServerCallback * server, const Target & target) = 0;

	virtual void castEval(ServerCallback * server, const Target & target) = 0;

	/// No receipt is supplied by unsupported mechanics or incomplete forecasts.
	virtual std::optional<newHorizonsVengefulVines::ProjectionReceipt> vengefulVinesProjectionReceipt() const
	{
		return std::nullopt;
	}

	virtual std::optional<newHorizonsLifeDrain::ProjectionReceipt> lifeDrainProjectionReceipt() const
	{
		return std::nullopt;
	}

	virtual bool isReceptive(const battle::Unit * target) const = 0;
	virtual bool wouldResist(const battle::Unit * target) const = 0;

	virtual std::vector<AimType> getTargetTypes() const = 0;

	virtual const Spell * getSpell() const = 0;

	//Cast event facade

	virtual IBattleCast::Value getEffectLevel() const = 0;
	virtual IBattleCast::Value getRangeLevel() const = 0;

	virtual IBattleCast::Value getEffectPower() const = 0;
	/// Serializable cast-local MDR contributors for delayed spell markers.
	virtual JsonNode getCapturedMdrPenetration() const;
	virtual int32_t getPlaguePropagationLimit() const { return 1; }
	virtual int32_t getEffectPowerDivisor() const { return 1; }
	/// Effective saved-rules school-rank coefficient for this spell and caster.
	int32_t getSchoolRankPowerCoefficientPercent() const;
	int32_t getTheChosenNominalDuration() const;
	int32_t getTheChosenDuration() const;
	int32_t getTheChosenJoustingPercent() const;
	/// Effective saved-rules School × Spellcraft coefficient, in basis points.
	virtual int32_t getSpellPowerCoefficientBasisPoints() const;
	virtual int32_t getHerbalSurgeonRegenerationPercent() const { return 0; }
	virtual int32_t getDamageSpellPowerCoefficientBasisPoints() const { return getSpellPowerCoefficientBasisPoints(); }
	/// Direct damage only: does not strengthen a mixed spell's control/duration terms.
	virtual int32_t getDirectDamageSpellPowerCoefficientBasisPoints() const
	{ return getSpellPowerCoefficientBasisPoints(); }
	/// The coefficient of direct damage as a product, whatever the rules say of the bonuses to spell damage.
	/// Healing by a damage spell keeps it.
	virtual int32_t multipliedDirectDamageCoefficientBasisPoints() const
	{ return getDirectDamageSpellPowerCoefficientBasisPoints(); }
	/// Damage whose Spell Power part takes the coefficient of statuses: Poison and Pandemonium.
	virtual int32_t getStatusDamageSpellPowerCoefficientBasisPoints() const
	{ return getSpellPowerCoefficientBasisPoints(); }
	/// Recipient-specific second-action Crown multiplier, captured before payment.
	virtual int32_t getCrownAndAltarBonusPercent(const battle::Unit * target) const { return 0; }
	int64_t scaleRecipientSpellPowerComponent(int64_t numerator, int64_t divisor, const battle::Unit * target) const;
	/// Composes the recipient modifier and an SP-only specialty before the component floor.
	int64_t scaleRecipientSpellPowerComponentWithSpecialty(int64_t numerator, int64_t divisor,
		const battle::Unit * target, int32_t specialtyPercent) const;
	virtual IBattleCast::Value64 getRecipientEffectValue(const battle::Unit * target) const { return getEffectValue(); }
	/// Arcane Focus percentage snapshotted for this hero-cast context. Non-hero
	/// casts and casts after a completed hero spell return zero.
	virtual int32_t getArcaneFocusBonusPercent() const { return 0; }
	/// Combined cast-specific multiplier above the ordinary School × Spellcraft
	/// coefficient. Existing Mechanics implementations retain Arcane Focus only.
	virtual int32_t getCastSpellPowerComponentBonusPercent() const { return getArcaneFocusBonusPercent(); }
	/// Saved-v3 Quicksand's authoritative patch count, or zero for legacy rules
	/// and every other spell.
	int32_t getNewHorizonsQuicksandPatchCount() const;
	bool usesNewHorizonsEarthquake() const;
	int32_t getNewHorizonsEarthquakeParameter(const std::string & name) const;
	int32_t getNewHorizonsEarthquakeSectionCount() const;
	/// Saved-v3 Meteor Shower/Armageddon structural effect gate.
	bool usesNewHorizonsHavocStructures() const;
	/// Exact coefficient-aware structural damage to fortifications, capped to packet range.
	int32_t getNewHorizonsHavocStructuralDamage() const;
	bool destroysNewHorizonsHavocMagicalObstacles() const;
	/// New Horizons Land Mine's authoritative selected-hex count, or zero
	/// outside the New Horizons Land Mine profile. Pre-v3 snapshots retain raw
	/// Spell Power; v3 uses the composed saved coefficient.
	int32_t getNewHorizonsLandMinePatchCount() const;
	/// Empower Spell's +25% applies only to the power-derived term.
	int32_t getEmpowerSpellBonusPercent() const;
	/// Resolves a configured chain-effect target count against the saved battle
	/// profile, shared by authoritative casts and target previews/evaluators.
	int32_t getEffectiveChainLength(int32_t configuredLength) const;
	/// Returns saved-v3 ordinary Chain Lightning's retention from the first hit
	/// for a zero-based target index, or -1 otherwise.
	int32_t getNewHorizonsChainLightningRetentionPercent(int32_t targetIndex) const;
	virtual IBattleCast::Value getEffectDuration() const = 0;
	/// Rounds that an item or other source fixed for this cast, instead of the spell's own rule.
	virtual std::optional<int32_t> getExactEffectDuration() const { return std::nullopt; }
	/// Applies cast-specific modifiers to a script-supplied fixed duration.
	virtual IBattleCast::Value adjustEffectDuration(IBattleCast::Value baseDuration) const { return baseDuration; }
	virtual int32_t getExtendSpellBonusRounds() const { return 0; }
	virtual bool isSelectiveDispel() const { return false; }
	virtual bool isNewHorizonsCure() const { return false; }
	virtual bool isNewHorizonsResurrection() const { return false; }
	virtual SpellID getCureAffliction() const { return SpellID::NONE; }
	virtual std::string getCurePhysicalAffliction() const { return {}; }
	virtual std::string getCureProjectionKind() const { return {}; }
	virtual std::vector<std::pair<int32_t, SpellID>> getPurifyChoices() const { return {}; }
	virtual bool isMassSlow() const { return false; }
	/// Selected Shadow Gift tier and shared preview calculations. Invalid or
	/// legacy casts return zero and cannot acquire the saved-v3 mechanic.
	virtual int32_t getShadowGiftSacrificePercent() const { return 0; }
	int32_t getShadowGiftSacrificeCostBasisPoints() const;
	int32_t getShadowGiftDamageBonusBasisPoints() const;
	/// True only for a saved v3 Storm of Daggers spell entry.
	virtual bool isNewHorizonsStormOfDaggers() const { return false; }
	/// Sets the selected stack count for shared cast/preview calculations. Returns
	/// false when this is not the saved spell or the count is outside 1..5.
	virtual bool setStormOfDaggersTargetCount(int32_t) { return false; }
	/// Shared raw pool projections, before per-target resistance or mitigation.
	virtual int64_t getStormOfDaggersDamagePerTarget(int32_t) const { return 0; }
	virtual int64_t getStormOfDaggersTotalDamage(int32_t) const { return 0; }
	virtual AutomaticHeroCastReceipt getAutomaticHeroCast() const { return {}; }
	virtual creatureAbility::Descriptor getCreatureAbilityDescriptor() const { return {}; }
	virtual std::span<const uint32_t> getResolvedHeroRecipients() const { return {}; }
	virtual std::span<const BattleStackAttacked> getResolvedHeroInjuries() const { return {}; }
	virtual bool usesNewHorizonsMagic() const { return false; }
	/// True only for a saved New Horizons magic-rules v3 battle.
	virtual bool usesNewHorizonsMagicV3() const { return false; }
	/// Ordinary Dispel's explicitly captured temporary-magical-only policy.
	virtual bool usesNewHorizonsTemporaryMagicDispel() const { return false; }
	/// True only when the saved v3 Quicksand row opts into selected placement.
	virtual bool usesNewHorizonsQuicksandSelectedPlacement() const { return false; }
	/// True only when the saved spell roster contains the Holy Armor feature marker.
	virtual bool usesNewHorizonsMultiplicativeMDR() const { return false; }
	/// True only when resolving the effect target selected by ordinary Magic Mirror.
	virtual bool isMagicMirror() const { return false; }

	virtual IBattleCast::Value64 getEffectValue() const = 0;

	virtual PlayerColor getCasterColor() const = 0;
	virtual BattleSide getCasterSide() const { return casterSide; };
	/// Effect provenance includes native reflection; original Hero identity stays separate.
	virtual BattleSide getEffectCasterSide() const { return casterSide; }
	virtual const CGHeroInstance * getHeroCaster() const = 0;
	virtual const battle::Unit * getUnitCaster() const = 0;

	//Spell facade
	virtual int32_t getSpellIndex() const = 0;
	virtual SpellID getSpellId() const = 0;
	virtual std::string getSpellName() const = 0;
	virtual std::string getCasterNameTextID() const = 0;
	virtual int32_t getSpellLevel() const = 0;
	/// Returns the effective max health of a hypothetical temporary summoned stack,
	/// evaluated with the normal creature/hero bonus and limiter graph without
	/// attaching a live child to either source node.
	int32_t getSummonedCreatureMaxHealth(const Creature * creature, bool natureSummoned) const;
	/// Terrain-selected temporary creature shared with Elemental Rebirth.
	const Creature * getElementalConvergenceCreature() const;
	Target getNaturesWrathRoute(const battle::Unit * first) const;
	int64_t getNaturesWrathHopPower(int32_t hopIndex) const;
	int64_t getNaturesWrathDamage(const battle::Unit * recipient, int32_t hopIndex) const;
	Target getPandemoniumTargets() const;
	int64_t getPandemoniumDebuffCount(const battle::Unit * recipient) const;
	int64_t getPandemoniumDamage(const battle::Unit * recipient, int64_t capturedCount) const;
	/// Transient per-cast counts, captured before effect cleanup or damage.
	void capturePandemoniumDebuffs();
	void clearPandemoniumDebuffs();

	virtual bool isSmart() const = 0;
	virtual bool isMassive() const = 0;
	virtual bool alwaysHitFirstTarget() const = 0;
	virtual bool requiresClearTiles() const = 0;

	virtual bool isNegativeSpell() const = 0;
	virtual bool isPositiveSpell() const = 0;
	virtual bool isNeutralSpell() const = 0;
	virtual bool isMagicalEffect() const = 0;

	virtual int64_t adjustEffectValue(const battle::Unit * target) const = 0;
	/// Damage of this spell on the target that Magic Resistance kept out (not
	/// Spell Grounding). Zero without the Resistance rules.
	virtual int64_t magicResistancePreventedDamage(const battle::Unit * target) const { return 0; }
	/// Only creature-active direct damage inherits Morale or an active Second Wind output.
	virtual int32_t getDirectCreatureActivationDamagePercent() const { return 100; }
	/// Exact producer-scoped multiplier, independent of Morale/Second Wind output.
	virtual int32_t getInspirationalLeaderCreatureDamagePercent() const { return 100; }
	/// Final HP-only adjustment; callers must exclude indirect damage effects.
	int64_t adjustDirectCreatureActivationDamage(int64_t damage) const;
	/// Applies only recipient damage modifiers to an already resolved raw hit.
	/// Does not repeat the caster's power, offensive bonuses, or execution rules.
	int64_t adjustRecipientDamage(const battle::Unit * target, int64_t rawDamage) const;
	/// Returns target-adjusted damage before an execute-style threshold override.
	/// Mechanics without such an override use their ordinary adjusted value.
	virtual int64_t adjustEffectValueBeforeExecution(const battle::Unit * target) const
	{
		return adjustEffectValue(target);
	}
	virtual int64_t applySpellBonus(int64_t value, const battle::Unit * target) const = 0;
	virtual int64_t applySpecificSpellBonus(int64_t value) const = 0;
	/// getEffectValue() of a damage spell with applySpellBonus(), by the rule for the bonuses to spell damage.
	virtual int64_t spellBonusedEffectValue() const { return applySpellBonus(getEffectValue(), nullptr); }
	virtual int64_t calculateRawEffectValue(int32_t basePowerMultiplier, int32_t levelPowerMultiplier) const = 0;
	/// Scales an explicitly Spell-Power-derived numerator before applying its divisor.
	/// Fixed base terms must be added by the caller after this calculation.
	int64_t scaleSpellPowerComponent(int64_t numerator, int32_t divisor = 1) const;
	int64_t scaleSpellPowerComponentWithCoefficient(int64_t numerator, int32_t divisor,
		int32_t coefficientPercent) const;
	int64_t scaleSpellPowerComponentWithCoefficientBasisPoints(int64_t numerator, int32_t divisor,
		int32_t coefficientBasisPoints) const;
	int64_t scaleDamageSpellPowerComponentWithCoefficientBasisPoints(int64_t numerator, int32_t divisor,
		int32_t coefficientBasisPoints, int32_t damageSpecialtyPercent) const;
	/// Complete per-cast Frailty loss in basis points, before its cumulative cap.
	int32_t getFrailtyDefenseLossBasisPoints() const;
	virtual int32_t getFrailtyRecipientMultiplierBasisPoints(const battle::Unit *) const { return 10000; }
	int64_t getHexOfPainFlatDamage() const;
	/// Hex of Pain and Plague: the damage that the status keeps, with the bonuses that count when it is cast.
	newHorizonsSpellDamage::StatusDamage getStatusDamage() const;
	int64_t getDivineRetributionCap(const battle::Unit * recipient) const;
	int64_t getRecipientDivineRetributionCap(const battle::Unit * recipient) const;
	std::optional<int32_t> getRecipientDivineRetributionPayoutBasisPoints(const battle::Unit * recipient) const;
	newHorizonsMagic::FrailtyAccumulation getRecipientFrailtyPlan(const battle::Unit * recipient) const;
	int64_t getRecipientHexOfPainDamageSharePercent(const battle::Unit * recipient) const;
	int32_t getRecipientSoulChainEchoBasisPoints(const battle::Unit * recipient) const;
	int64_t getPlagueTickDamage() const;
	int64_t getPhantomArmyIntegrity(const battle::Unit * source) const;
	/// Guardian Spirit pool after SP-only modifiers, Healer and whole-pool Guardian.
	int64_t getGuardianSpiritHitPoints(const battle::Unit * target = nullptr) const;
	virtual Target canonicalizeTarget(const Target & aim) const = 0;

	//Battle facade
	virtual bool ownerMatches(const battle::Unit * unit) const = 0;
	virtual bool ownerMatches(const battle::Unit * unit, bool sameOwner) const = 0;

	//Global environment facade
	virtual const CreatureService * creatures() const = 0;
	virtual const scripting::Service * scripts() const = 0;
	virtual const Service * spells() const = 0;

	virtual const CBattleInfoCallback * battle() const = 0;
	virtual BattleID getBattleID() const = 0;

	const Caster * caster;

	BattleSide casterSide;

protected:
	Mechanics();

private:
	bool pandemoniumDebuffsCaptured = false;
	std::map<uint32_t, size_t> pandemoniumDebuffCounts;
};

class DLL_LINKAGE BaseMechanics : public Mechanics
{
public:
	bool isGenuineHeroCast() const override { return mode == Mode::HERO && getHeroCaster(); }
	bool carriesOverwhelmingFormula() const override;
	uint64_t getOverwhelmingFormulaToken() const override { return overwhelmingFormulaToken; }
	const newHorizonsMetamagic::CastProfile * getMetamagicCastProfile() const override
	{
		return ((mode == Mode::HERO && metamagicCastProfile.hero)
			|| (mode == Mode::PASSIVE && metamagicCastProfile.perks.wisdomEffectivenessBonus > 0))
			? &metamagicCastProfile : nullptr;
	}
	int32_t getSpellPowerCoefficientBasisPoints() const override;
	int32_t getHerbalSurgeonRegenerationPercent() const override { return herbalSurgeonRegenerationPercent; }
	int32_t getDamageSpellPowerCoefficientBasisPoints() const override;
	int32_t getDirectDamageSpellPowerCoefficientBasisPoints() const override;
	int32_t getStatusDamageSpellPowerCoefficientBasisPoints() const override;
	int32_t multipliedDirectDamageCoefficientBasisPoints() const override
	{ return spellcraftCoefficient(newHorizonsHeroes::SpellcraftComponent::DIRECT_DAMAGE); }
	int32_t getHeroLuckDamageMultiplierPercent() const override;
	virtual ~BaseMechanics();

	bool adaptProblem(ESpellCastProblem source, Problem & target) const override;
	bool adaptGenericProblem(Problem & target) const override;

	int32_t getSpellIndex() const override;
	SpellID getSpellId() const override;
	std::string getSpellName() const override;
	std::string getCasterNameTextID() const override;
	int32_t getSpellLevel() const override;

	IBattleCast::Value getEffectLevel() const override;
	IBattleCast::Value getRangeLevel() const override;
	IBattleCast::Value getEffectPower() const override;
	int32_t getEffectPowerDivisor() const override;
	int32_t getArcaneFocusBonusPercent() const override;
	int32_t getConsecratedCastingBonusPercent() const;
	int32_t getCastSpellPowerComponentBonusPercent() const override;
	IBattleCast::Value getEffectDuration() const override;
	std::optional<int32_t> getExactEffectDuration() const override { return exactEffectDuration; }
	IBattleCast::Value adjustEffectDuration(IBattleCast::Value baseDuration) const override;
	int32_t getExtendSpellBonusRounds() const override { return extraDurationRounds; }
	IBattleCast::Value64 getEffectValue() const override;
	SpellID getCureAffliction() const override;
	std::string getCurePhysicalAffliction() const override;
	std::string getCureProjectionKind() const override;
	std::vector<std::pair<int32_t, SpellID>> getPurifyChoices() const override;
	bool isSelectiveDispel() const override;
	bool isNewHorizonsCure() const override;
	bool isNewHorizonsResurrection() const override;
	bool isMassSlow() const override;
	int32_t getShadowGiftSacrificePercent() const override;
	bool isNewHorizonsStormOfDaggers() const override;
	bool setStormOfDaggersTargetCount(int32_t selectedTargetCount) override;
	int64_t getStormOfDaggersDamagePerTarget(int32_t selectedTargetCount) const override;
	int64_t getStormOfDaggersTotalDamage(int32_t selectedTargetCount) const override;
	AutomaticHeroCastReceipt getAutomaticHeroCast() const override;
	creatureAbility::Descriptor getCreatureAbilityDescriptor() const override { return creatureAbilityDescriptor; }
	JsonNode getCapturedMdrPenetration() const override;
	int32_t getPlaguePropagationLimit() const override;
	bool usesNewHorizonsMagic() const override;
	bool usesNewHorizonsMagicV3() const override;
	bool usesNewHorizonsTemporaryMagicDispel() const override;
	bool usesNewHorizonsQuicksandSelectedPlacement() const override;
	bool usesNewHorizonsMultiplicativeMDR() const override;
	bool isMagicMirror() const override;

	PlayerColor getCasterColor() const override;
	const CGHeroInstance * getHeroCaster() const override;
	const battle::Unit * getUnitCaster() const override;

	bool isSmart() const override;
	bool isMassive() const override;
	bool requiresClearTiles() const override;
	bool alwaysHitFirstTarget() const override;

	bool isNegativeSpell() const override;
	bool isPositiveSpell() const override;
	bool isNeutralSpell() const override;
	bool isMagicalEffect() const override;

	int64_t adjustEffectValue(const battle::Unit * target) const override;
	int64_t magicResistancePreventedDamage(const battle::Unit * target) const override;
	int32_t getDirectCreatureActivationDamagePercent() const override;
	int32_t getInspirationalLeaderCreatureDamagePercent() const override;
	int64_t adjustEffectValueBeforeExecution(const battle::Unit * target) const override;
	int32_t getCrownAndAltarBonusPercent(const battle::Unit * target) const override;
	IBattleCast::Value64 getRecipientEffectValue(const battle::Unit * target) const override;
	int64_t applySpellBonus(int64_t value, const battle::Unit * target) const override;
	int64_t applySpecificSpellBonus(int64_t value) const override;
	int64_t spellBonusedEffectValue() const override;
	int64_t calculateRawEffectValue(int32_t basePowerMultiplier, int32_t levelPowerMultiplier) const override;
	Target canonicalizeTarget(const Target & aim) const override;

	bool ownerMatches(const battle::Unit * unit) const override;
	bool ownerMatches(const battle::Unit * unit, bool sameOwner) const override;

	std::vector<AimType> getTargetTypes() const override;

	const CreatureService * creatures() const override;
	const scripting::Service * scripts() const override;
	const Service * spells() const override;

	const CBattleInfoCallback * battle() const override;
	BattleID getBattleID() const override;

protected:
	const CSpell * owner;
	std::optional<newHorizonsHeroLuck::Receipt> heroLuck;
	Mode mode;
	newHorizonsMetamagic::CastProfile metamagicCastProfile;
	/// Register only at an accepted execution seam, never during UI prediction.
	void registerOverwhelmingFormulaCast(ServerCallback * server);
	/// `prevented` receives what Magic Resistance kept out of the hit, when asked.
	int64_t adjustEffectValueImpl(const battle::Unit * target, bool applyExecution, int64_t * prevented = nullptr) const;
	bool forceNonSmartTargeting = false;
	bool usesNewHorizonsBerserkTargeting() const;
	bool usesNewHorizonsDispelRules() const;
	int32_t resolvedConcentrationBonusPercent() const { return concentrationBonusPercent; }

	BaseMechanics(const IBattleCast * event);

private:
	void initializeEffectDuration(const IBattleCast * event);
	newHorizonsHeroes::SpellcraftCastContext spellcraftContext;
	std::optional<int32_t> exactEffectDuration;
	int32_t herbalSurgeonRegenerationPercent = 0;
	void captureOriginalSpellSpecialties(const IBattleCast * event);
	void initializeHeroCastContext(const IBattleCast * event);
	void initializeCastPower(const IBattleCast * event);
	void initializeEffectValue(const IBattleCast * event);
	int32_t spellcraftCoefficient(newHorizonsHeroes::SpellcraftComponent component) const;
	int32_t damageCoefficient(newHorizonsHeroes::SpellcraftComponent component) const;
	newHorizonsMagic::HeroSpellCastContext castContext() const;
	/// The part of getEffectValue() that bonuses of the caster added, for rules where they add.
	int64_t effectValueBonusPart() const;
    IBattleCast::Value rangeLevel;
	IBattleCast::Value effectLevel;

	///actual spell-power affecting effect values
	IBattleCast::Value effectPower;
	/// First-cast Arcane Focus captured before BattleSpellCast marks completion.
	int32_t arcaneFocusBonusPercent = 0;
	int32_t crossSchoolFormulaBonusPercent = 0;
	int32_t kindlingBonusBasisPoints = 0;
	int32_t concentrationBonusPercent = 0;
	int32_t extraDurationRounds = 0; // Extend Spell and items
	/// Consecrated Casting's Spell Power component bonus captured for this cast.
	int32_t consecratedCastingBonusPercent = 0;
	std::vector<uint32_t> crownAndAltarRecipientUnitIds;
	/// Counterpressure's ready response captured before this hero cast consumes it.
	int32_t counterpressureBonusPercent = 0;
	/// Grand Formula's 150% component multiplier, or 100% when unavailable.
	int32_t grandFormulaMultiplierPercent = 100;
	///actual spell-power affecting effect duration
	IBattleCast::Value effectDuration;

	///raw damage/heal amount
	IBattleCast::Value64 effectValue;
	/// The value without the perk percentage, the part that a perk against a kind of target adds to.
	std::optional<int64_t> effectValueWithoutPerks;
	int64_t effectValueCounted = 0;
	bool effectValueWasOverridden = false;
	int32_t stormOfDaggersTargetCount = 0;
	SpellID cureAffliction = SpellID::NONE;
	std::string curePhysicalAffliction;
	std::string cureProjectionKind;
	std::vector<std::pair<int32_t, SpellID>> purifyChoices;
	bool selectiveDispel = false;
	bool massSlow = false;
	int32_t shadowGiftSacrificePercent = 0;
	AutomaticHeroCastReceipt automaticHeroCast;
	creatureAbility::Descriptor creatureAbilityDescriptor;
	bool overwhelmingFormulaEligible = false;
	uint64_t overwhelmingFormulaToken = 0;

	bool forceMassive = false;

	const CBattleInfoCallback * cb;
};

class DLL_LINKAGE IReceptiveCheck
{
public:
	virtual ~IReceptiveCheck() = default;

	virtual bool isReceptive(const Mechanics * m, const battle::Unit * target) const = 0;
};

}// namespace spells

class DLL_LINKAGE AdventureSpellCastParameters
{
public:
	const spells::Caster * caster;
	int3 pos;
};

class DLL_LINKAGE IAdventureSpellMechanics
{
public:
	IAdventureSpellMechanics(const CSpell * s);
	virtual ~IAdventureSpellMechanics() = default;

	virtual bool canBeCast(spells::Problem & problem, const IGameInfoCallback * cb, const spells::Caster * caster) const = 0;
	virtual bool canBeCastAt(spells::Problem & problem, const IGameInfoCallback * cb, const spells::Caster * caster, const int3 & pos) const = 0;
	virtual bool adventureCast(SpellCastEnvironment * env, const AdventureSpellCastParameters & parameters) const = 0;
	virtual int getCastsLimit(const spells::Caster * caster, const int3 & mapSize) const = 0;
	virtual int getCastsAlreadyPerformed(const spells::Caster * caster) const = 0;

	static std::unique_ptr<IAdventureSpellMechanics> createMechanics(const CSpell * s);

	virtual bool givesBonus(const spells::Caster * caster, BonusType which) const = 0;

	template<typename EffectType>
	const EffectType * getEffectAs(const spells::Caster * caster) const
	{
		return dynamic_cast<const EffectType *>(getEffect(caster));
	}
protected:
	virtual const IAdventureSpellEffect * getEffect(const spells::Caster * caster) const = 0;

	const CSpell * owner;
};
