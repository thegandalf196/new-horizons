/*
 * BattleSpellMechanics.cpp, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#include "StdInc.h"
#include "../entities/hero/NewHorizonsNecropolisCombatSpecialties.h"
#include "../networkPacks/NecropolisSpecialtyPacks.h"
#include "NewHorizonsMindtap.h"
#include "../battle/NewHorizonsIronAndShadow.h"
#include "../battle/QuickStudySpecialty.h"
#include "../battle/NewHorizonsFrostMantle.h"
#include "../battle/NewHorizonsSylvanTacticsV2.h"
#include "SpellEffectScalingProfile.h"
#include "SpellBonusProvenance.h"
#include "NewHorizonsMetamagicCompletion.h"
#include "MetamagicDoubleCastCompletion.h"
#include "NewHorizonsMetamagicCore.h"
#include "NewHorizonsMetamagicEnchantments.h"
#include "NewHorizonsMetamagicOverflow.h"
#include "NewHorizonsMetamagicArea.h"
#include "NewHorizonsMagicalMemory.h"
#include "../battle/NewHorizonsSpecialtyProcs.h"
#include "AutomaticHeroCast.h"
#include "../battle/PassiveDivineMandate.h"
#include "../entities/hero/NewHorizonsGenieSage.h"
#include "../battle/NewHorizonsForestAmbush.h"

#include "BattleSpellMechanics.h"
#include "ItemSpellRules.h"
#include "BonusCaster.h"
#include "../bonuses/BonusCustomTypes.h"
#include "../bonuses/BonusSelector.h"
#include "ArcaneInspirationCompletion.h"
#include "../battle/PassiveDivineMandateInspiration.h"
#include "CurePhysicalAffliction.h"
#include "../battle/HealingReceipt.h"
#include "../battle/tentActions/WitchHutSpells.h"
#include "NewHorizonsRegeneration.h"
#include "../battle/NewHorizonsSerpentsEmbrace.h"
#include "NewHorizonsSpellcraft.h"

#include "Problem.h"
#include "CSpell.h"
#include "NewHorizonsSpellAvailability.h"
#include "NewHorizonsMagic.h"
#include "../battle/NewHorizonsElementalAttunement.h"
#include "NewHorizonsCrossSchoolFormula.h"
#include "NewHorizonsInfernoSpecialties.h"
#include "NewHorizonsBlink.h"
#include "NewHorizonsNaturesWrath.h"
#include "NewHorizonsPandemonium.h"
#include "NewHorizonsRealityWarp.h"
#include "NewHorizonsSorcery.h"
#include "NewHorizonsSorcerySpells.h"
#include "NewHorizonsVengefulVines.h"
#include "NewHorizonsOverwhelmingFormula.h"
#include "TargetCondition.h"

#include "../battle/IBattleState.h"
#include "../battle/CBattleInfoCallback.h"
#include "../battle/CUnitState.h"
#include "../battle/NewHorizonsDivineMandate.h"
#include "../battle/NewHorizonsFrozen.h"
#include "../battle/NewHorizonsSoulChain.h"
#include "../battle/NewHorizonsPuppetMaster.h"
#include "../battle/Unit.h"
#include "../bonuses/BonusParameters.h"
#include "../bonuses/Updaters.h"
#include "../mapObjects/CGHeroInstance.h"
#include "../networkPacks/PacksForClientBattle.h"
#include "../networkPacks/SetStackEffect.h"
#include "../ScopeGuard.h"
#include "../CStack.h"

#include <vstd/RNG.h>

namespace spells
{

namespace
{

constexpr std::string_view NEW_HORIZONS_SUMMON_TROLLS_SPELL = "new-horizons:summonTrolls";
constexpr std::string_view NEW_HORIZONS_VERDANT_PRISON_SPELL = "new-horizons:verdantPrison";
constexpr std::string_view NEW_HORIZONS_HYDRAS_VITALITY_SPELL = "new-horizons:hydrasVitality";

bool hasCounterpressurePerk(const CGHeroInstance * hero)
{
	return hero && hero->hasActivePerk(std::string(newHorizonsMagic::SPELLCRAFT_SKILL),
		std::string(newHorizonsMagic::SPELLCRAFT_COUNTERPRESSURE));
}

/// A harmful spell has reached a side that an item protects from the first one.
void spendFirstHostileSpell(ServerCallback & server, const CBattleInfoCallback & battle,
	const battle::Units & recipients, PlayerColor caster)
{
	const auto waits = [&battle, caster](const battle::Unit * unit)
	{
		return battle.battleGetOwner(unit) != caster && unit->mayHaveBonusType(BonusType::FIRST_HOSTILE_SPELL)
			&& itemSpellRules::firstHostileSpellWaits(*unit->getBonusBearer());
	};
	if(std::none_of(recipients.begin(), recipients.end(), waits))
		return;
	SetStackEffect spent;
	spent.battleID = battle.getBattle()->getBattleID();
	for(const auto * unit : battle.battleGetUnitsIf(waits))
		spent.toAdd.emplace_back(unit->unitId(), std::vector<Bonus>{itemSpellRules::firstHostileSpellSpent()});
	server.apply(spent);
}

/// An item lets the damaging spells of an element Slow the enemies that they hurt.
void slowHurtEnemies(ServerCallback & server, const CBattleInfoCallback & battle, const battle::Units & recipients,
	const CGHeroInstance & hero, const CSpell & spell)
{
	const auto element = spell.getDamageElement();
	if(element == SpellDamageElement::NONE || !spell.isDamage() || !hero.hasBonusOfType(BonusType::ELEMENT_SPELL_SLOW))
		return;
	const auto item = hero.getFirstBonus(Selector::typeSubtype(BonusType::ELEMENT_SPELL_SLOW,
		BonusSubtypeID(BonusCustomSubtype(static_cast<int>(element)))));
	if(!item)
		return;
	for(const auto * recipient : recipients)
	{
		const auto * unit = battle.battleGetUnitByID(recipient->unitId());
		if(!unit || !unit->alive() || battle.battleGetOwner(unit) == hero.getOwner())
			continue;
		const BonusCaster slower(&hero, item);
		BattleCast cast(&battle, &slower, Mode::PASSIVE, SpellID(SpellID::SLOW).toSpell());
		cast.setSpellLevel(1);
		cast.setExactEffectDuration(item->val);
		cast.castIfPossible(&server, Target{Destination(unit)});
	}
}

bool isLivingPhysicalPoisonTarget(const battle::Unit * unit)
{
	return curePhysical::livingTarget(unit);
}

bool isNewHorizonsLifeDrainSpell(const CSpell * spell, const JsonNode & savedRules)
{
	return spell && spell->getJsonKey() == newHorizonsMagic::SHADOW_LIFE_DRAIN_SPELL
		&& newHorizonsMagic::spellAllowedBySavedRoster(savedRules, spell->getId());
}

bool isNewHorizonsBlinkSpell(const CSpell * spell)
{
	return spell && spell->getJsonKey() == newHorizonsBlink::SPELL_ID;
}

bool isNewHorizonsSoulChainSpell(const CSpell * spell, const JsonNode & savedRules)
{
	return spell && spell->getJsonKey() == newHorizonsSoulChain::SPELL_ID
		&& newHorizonsSoulChain::isEnabled(savedRules);
}

bool isNewHorizonsVengefulVinesSpell(const CSpell * spell, const JsonNode & savedRules)
{
	return spell && newHorizonsVengefulVines::enabled(savedRules, spell->getId());
}

class EffectPacketRecorder final : public ServerCallback
{
private:
	struct EffectState
	{
		SpellID spell;
		std::vector<Bonus> bonuses;
	};

public:
	enum class ChangeKind
	{
		ADDED,
		UPDATED,
		REMOVED
	};

	struct EffectChange
	{
		uint32_t unitId;
		SpellID spell;
		ChangeKind kind;
		std::optional<int32_t> turns;
	};

	struct HealingChange
	{
		uint32_t unitId;
		CreatureID creature;
		int32_t countBefore = 0;
		int32_t countAfter = 0;
		int64_t healthRestored = 0;
	};

	struct AddedUnit
	{
		uint32_t unitId;
		CreatureID creature;
		int32_t count;
		int64_t availableHealth;
		bool natureSummoned;
		bool clone;
		int64_t phantomInitialIntegrity;
		int64_t phantomIntegrity;
		int32_t phantomDuration;
	};

	EffectPacketRecorder(ServerCallback & delegate, const CBattleInfoCallback & battle,
		const Mechanics & mechanics, PlayerColor casterOwner, SpellID castSpellId, SpellID effectSpellId,
		bool captureArmyChanges, bool captureMetamagic = false,
		newHorizonsMetamagic::OverflowState overflow = newHorizonsMetamagic::OverflowState(),
		newHorizonsMetamagic::OverflowProjectionOutcome overflowOutcome = newHorizonsMetamagic::OverflowProjectionOutcome::Nominal)
		: delegate(delegate)
		, battle(battle)
		, mechanics(mechanics)
		, overflow(std::move(overflow))
		, overflowOutcome(overflowOutcome)
		, casterOwner(casterOwner)
		, castSpellId(castSpellId)
		, effectSpellId(effectSpellId)
		, captureArmyChanges(captureArmyChanges)
		, captureResolvedRecipients(mechanics.isGenuineHeroCast()
			|| mechanics.getAutomaticHeroCast().inspiringDuration > 0)
		, metamagicSnapshots(captureMetamagic ? newHorizonsMetamagic::captureRecipients(battle, mechanics)
			: newHorizonsMetamagic::RecipientSnapshots{})
	{
		if(captureResolvedRecipients)
			for(const auto * unit : battle.getBattle()->getUnitsIf([](const battle::Unit *) { return true; }))
				if(unit)
				{
					if(captureResolvedRecipients)
						preexistingRecipientIds.insert(unit->unitId());
				}
	}

	uint64_t beginSpellEvaluation(SpellEvaluationKind kind, BattleSide side, const SpellID & spell) override
	{ return delegate.beginSpellEvaluation(kind, side, spell); }
	void admitSpellEvaluation(uint64_t token, int32_t cost, bool admitted) override
	{ delegate.admitSpellEvaluation(token, cost, admitted); }
	void allowSpellEvaluationDelegation(uint64_t token) override
	{ delegate.allowSpellEvaluationDelegation(token); }
	void endSpellEvaluation(uint64_t token, bool completed) noexcept override
	{ delegate.endSpellEvaluation(token, completed); }

	void recordMetamagicOverflowPrimary(const newHorizonsMetamagic::OverflowPrimaryDamage & damage) override
	{
		// Reflected Runic/compound components share this recorder but are never
		// another original cast or a source of excess.
		if(mechanics.isGenuineHeroCast()) overflow.observe(damage);
	}
	const std::optional<newHorizonsMetamagic::OverflowPreview> & overflowReceipt() const { return overflowPreview; }
	void recordResolvedSpellRecipient(uint32_t id) override
	{
		if(captureResolvedRecipients && mechanics.isGenuineHeroCast()
			&& preexistingRecipientIds.contains(id) && battle.battleGetUnitByID(id))
			resolvedRecipientIds.insert(id);
	}

	std::vector<uint32_t> resolvedSpellRecipientIds() const
	{
		return {resolvedRecipientIds.begin(), resolvedRecipientIds.end()};
	}

	void publishResolvedHeroEffects(std::optional<BattleSide> acceptedManualCaster = std::nullopt) const
	{
		if(!acceptedManualCaster && !mechanics.isGenuineHeroCast())
			publishDelayedHeroDamage();
		overflowPreview = newHorizonsMetamagic::completeOverflow(delegate, battle, mechanics, overflow, overflowOutcome);
		if(!residualLifePublished && mechanics.isGenuineHeroCast()
			&& residualLifeDamage > 0 && newHorizonsHeroes::residualLifeThreshold(mechanics.getHeroCaster()) > 0)
		{
			RecordResidualLife receipt;
			receipt.battleID = battle.getBattle()->getBattleID();
			receipt.side = mechanics.getCasterSide();
			receipt.damage = residualLifeDamage;
			delegate.apply(receipt);
			residualLifePublished = true;
		}
		const auto resolved = resolvedSpellRecipientIds();
		newHorizonsIronAndShadow::markRecipients(delegate, battle, mechanics, resolved);
		newHorizonsMetamagic::applyGuaranteedCompletion(delegate, battle, mechanics, resolved, originalHeroInjuries);
		arcaneInspiration::publishCompletedSpell(delegate, battle, mechanics, originalHeroInjuries, acceptedManualCaster);
		if(!captureResolvedRecipients)
			return;
		const auto automatic = mechanics.getAutomaticHeroCast();
		if(automatic.inspiringDuration > 0)
		{
			auto inspiration = newHorizonsPassiveDivineMandate::inspiringSpeedEffects(
				battle, mechanics.getCasterSide(), automatic, resolved);
			if(!inspiration.toAdd.empty())
				delegate.apply(inspiration);
		}
	}

	void publishDelayedHeroDamage() const
	{
		arcaneInspiration::publishDelayedSpellDamage(delegate, battle, mechanics, recordedInjuries);
	}
	newHorizonsMetamagic::CompletionReceipt completeMetamagic()
	{
		if(metamagicCompleted)
			return {};
		metamagicCompleted = true;
		return newHorizonsMetamagic::completeCast(delegate, battle, mechanics, metamagicSnapshots,
			resolvedSpellRecipientIds(), originalHeroInjuries);
	}

	void setCasterOwner(PlayerColor owner) { casterOwner = owner; }

	void complain(const std::string & problem) override { delegate.complain(problem); }
	bool describeChanges() const override { return delegate.describeChanges(); }
	vstd::RNG * getRNG() override { return delegate.getRNG(); }
	bool rollCombatAbility(const IBattleInfoCallback & battle, const battle::Unit & actor, int percentageChance) override
	{
		return delegate.rollCombatAbility(battle, actor, percentageChance);
	}
	bool rollHostileCombatAbility(const IBattleInfoCallback & battle, const battle::Unit & actor,
		const battle::Unit & recipient, int percentageChance) override
	{
		return delegate.rollHostileCombatAbility(battle, actor, recipient, percentageChance);
	}
	bool resolveAdverseCombatRoll(const BattleID & battleID, BattleSide affectedSide,
		bool stochastic, bool adverseOnTrue, const std::function<bool()> & draw) override
	{
		return delegate.resolveAdverseCombatRoll(battleID, affectedSide, stochastic, adverseOnTrue, draw);
	}

	void apply(CPackForClient & pack) override
	{
		if(auto * effects = dynamic_cast<SetStackEffect *>(&pack))
		{
			record(*effects);
			return;
		}
		if(auto * units = dynamic_cast<BattleUnitsChanged *>(&pack))
		{
			record(*units);
			return;
		}
		if(auto * moved = dynamic_cast<BattleStackMoved *>(&pack))
		{
			apply(*moved);
			return;
		}
		if(auto * injured = dynamic_cast<StacksInjured *>(&pack))
		{
			applyInjuries(*injured);
			return;
		}
		delegate.apply(pack);
	}
	void apply(BattleLogMessage & pack) override { delegate.apply(pack); }
	void apply(BattleStackMoved & pack) override
	{
		recordResolvedSpellRecipient(pack.stack);
		const auto before = armySnapshot(pack.stack);
		delegate.apply(pack);
		recordArmyChange(before);
	}
	void apply(BattleUnitsChanged & pack) override { record(pack); }
	void apply(SetStackEffect & pack) override { record(pack); }
	void apply(StacksInjured & pack) override
	{
		applyInjuries(pack);
	}
	void apply(BattleObstaclesChanged & pack) override { delegate.apply(pack); }
	void apply(CatapultAttack & pack) override { delegate.apply(pack); }

	const std::vector<BattleStackAttacked> & injuries() const { return recordedInjuries; }
	const std::vector<BattleStackAttacked> & heroInjuries() const { return originalHeroInjuries; }
	const std::vector<HealingChange> & healingChanges() const { return recordedHealingChanges; }
	std::vector<AddedUnit> addedUnits() const
	{
		std::vector<AddedUnit> result;
		result.reserve(addedUnitIds.size());
		for(const auto unitId : addedUnitIds)
		{
			const auto * unit = battle.battleGetUnitByID(unitId);
			if(!unit || !unit->alive() || unit->isGhost())
				continue;
			const auto duration = std::ranges::find_if(addedUnitDurations, [unitId](const auto & entry)
			{
				return entry.first == unitId;
			});
			const auto state = unit->acquireState();
			result.push_back({unitId, unit->creatureId(), unit->getCount(), unit->getAvailableHealth(),
				state && state->natureSummoned, unit->isClone(),
				unit->getPhantomInitialIntegrity(), unit->getPhantomIntegrity(),
				duration == addedUnitDurations.end() ? 0 : duration->second});
		}
		return result;
	}

	bool touchedStackEffects() const { return stackEffectsTouched; }
	bool changedArmy(BattleSide side) const
	{
		if(actualArmyChanges.count(side) != 0)
			return true;
		// Timed effects may implement an identical refresh as remove + add.
		// Finalize bonus semantics once after all effects of this cast have applied;
		// intermediate transport absence is not a lasting effect on the army.
		for(const auto & [unitId, before] : initialArmyStates)
		{
			const auto after = armySnapshot(unitId);
			if((before.exists && before.side == side) || (after.exists && after.side == side))
				if(!sameArmyBonuses(before, after))
					return true;
		}
		return false;
	}
	const std::vector<EffectChange> & effectChanges()
	{
		if(effectChangesFinalized)
			return recordedEffectChanges;

		recordedEffectChanges.clear();
		for(const auto & [unitId, oldStates] : initialEffectStates)
		{
			const auto newStates = snapshot(unitId);
			std::vector<SpellID> spells;
			for(const auto & state : oldStates)
				spells.push_back(state.spell);
			for(const auto & state : newStates)
				if(!vstd::contains(spells, state.spell))
					spells.push_back(state.spell);

			for(const auto spell : spells)
			{
				const auto oldState = std::ranges::find(oldStates, spell, &EffectState::spell);
				const auto newState = std::ranges::find(newStates, spell, &EffectState::spell);
				const auto * oldEffect = oldState == oldStates.end() ? nullptr : &*oldState;
				const auto * newEffect = newState == newStates.end() ? nullptr : &*newState;
				if(oldEffect && newEffect && sameEffectState(*oldEffect, *newEffect))
					continue;

				ChangeKind kind = ChangeKind::UPDATED;
				if(!oldEffect)
					kind = ChangeKind::ADDED;
				else if(!newEffect)
					kind = ChangeKind::REMOVED;
				recordedEffectChanges.push_back({unitId, spell, kind,
					kind == ChangeKind::REMOVED ? duration(oldEffect) : duration(newEffect)});
			}
		}
		effectChangesFinalized = true;
		return recordedEffectChanges;
	}

private:
	ServerCallback & delegate;
	const CBattleInfoCallback & battle;
	const Mechanics & mechanics;
	mutable newHorizonsMetamagic::OverflowState overflow;
	int64_t residualLifeDamage = 0;
	mutable bool residualLifePublished = false;
	newHorizonsMetamagic::OverflowProjectionOutcome overflowOutcome;
	mutable std::optional<newHorizonsMetamagic::OverflowPreview> overflowPreview;
	PlayerColor casterOwner;
	SpellID castSpellId;
	SpellID effectSpellId;
	std::vector<BattleStackAttacked> recordedInjuries;
	std::vector<BattleStackAttacked> originalHeroInjuries;
	std::vector<HealingChange> recordedHealingChanges;
	std::vector<uint32_t> addedUnitIds;
	std::vector<std::pair<uint32_t, int32_t>> addedUnitDurations;
	std::vector<EffectChange> recordedEffectChanges;
	std::vector<std::pair<uint32_t, std::vector<EffectState>>> initialEffectStates;
	bool effectChangesFinalized = false;
	bool stackEffectsTouched = false;
	std::map<uint32_t, int32_t> resistanceAtCastStart;
	bool captureArmyChanges;
	bool captureResolvedRecipients;
	std::set<uint32_t> preexistingRecipientIds;
	std::set<uint32_t> resolvedRecipientIds;
	std::set<BattleSide> actualArmyChanges;
	newHorizonsMetamagic::RecipientSnapshots metamagicSnapshots;
	bool metamagicCompleted = false;

	struct ArmySnapshot
	{
		uint32_t unitId;
		bool exists = false;
		BattleSide side = BattleSide::NONE;
		CreatureID creature;
		BattleHex position;
		int32_t count = 0;
		int64_t health = 0;
		JsonNode state;
		std::vector<JsonNode> bonuses;
	};
	std::map<uint32_t, ArmySnapshot> initialArmyStates;

	ArmySnapshot armySnapshot(uint32_t unitId) const
	{
		ArmySnapshot result;
		result.unitId = unitId;
		if(!captureArmyChanges)
			return result;
		const auto * unit = battle.battleGetUnitByID(unitId);
		if(!unit)
			return result;
		result.exists = true;
		result.side = unit->unitSide();
		result.creature = unit->creatureId();
		result.position = unit->getPosition();
		result.count = unit->getCount();
		result.health = unit->getAvailableHealth();
		if(auto state = unit->acquireState())
			result.state = state->save(); // Includes health, count, position and unit-owned state.
		const auto bonuses = unit->getBonuses(Selector::all);
		for(const auto & bonus : *bonuses)
		{
			if(!bonus)
				continue;
			// Attribution/icon bookkeeping alone is not an effect on the army.
			// Keep gameplay provenance (including appliedByEnemy and parameters).
			auto semantic = bonus->toJsonNode();
			semantic.Struct().erase("spellCasterOwner");
			semantic.Struct().erase("description");
			semantic.Struct().erase("hidden");
			semantic["bonusOwner"].Integer() = bonus->bonusOwner.getNum();
			if(bonus->propagationUpdater)
				semantic["propagationUpdater"] = bonus->propagationUpdater->toJsonNode();
			// Snapshot values now: shared limiter/parameter pointers may later mutate.
			result.bonuses.push_back(std::move(semantic));
		}
		return result;
	}

	static bool sameArmyBonuses(const ArmySnapshot & before, const ArmySnapshot & after)
	{
		if(before.bonuses.size() != after.bonuses.size())
			return false;
		std::vector<bool> matched(after.bonuses.size(), false);
		for(const auto & bonus : before.bonuses)
		{
			size_t index = 0;
			for(; index < after.bonuses.size(); ++index)
				if(!matched[index] && bonus == after.bonuses[index])
					break;
			if(index == after.bonuses.size())
				return false;
			matched[index] = true;
		}
		return true;
	}

	void recordArmyChange(const ArmySnapshot & before)
	{
		if(!captureArmyChanges)
			return;
		initialArmyStates.try_emplace(before.unitId, before);
		const auto after = armySnapshot(before.unitId);
		if(before.exists == after.exists && before.side == after.side
			&& before.creature == after.creature && before.position == after.position
			&& before.count == after.count && before.health == after.health
			&& before.state == after.state)
			return;
		// Sticky per applied packet: a later reversal does not erase an actual
		// effect of this cast. Retain the old side even if the unit was removed.
		if(before.exists)
			actualArmyChanges.insert(before.side);
		if(after.exists)
			actualArmyChanges.insert(after.side);
	}

	void applyInjuries(StacksInjured & pack)
	{
		std::map<uint32_t, int64_t> bodyBefore;
		if(mechanics.isGenuineHeroCast()
			&& newHorizonsHeroes::residualLifeThreshold(mechanics.getHeroCaster()) > 0)
			for(const auto & injury : pack.stacks)
				if(const auto * unit = battle.battleGetUnitByID(injury.stackAttacked); unit && unit->getPhantomInitialIntegrity() <= 0)
					bodyBefore.emplace(unit->unitId(), unit->acquireState()->getHealth().getCreatureHealthAvailable());
		std::vector<ArmySnapshot> before;
		for(const auto & injury : pack.stacks)
			before.push_back(armySnapshot(injury.stackAttacked));
		record(pack);
		delegate.apply(pack);
		for(const auto & [id, health] : bodyBefore)
		{
			const auto * unit = battle.battleGetUnitByID(id);
			const auto remaining = unit ? unit->acquireState()->getHealth().getCreatureHealthAvailable() : 0;
			const auto loss = std::max<int64_t>(0, health - remaining);
			residualLifeDamage += std::min<int64_t>(loss, std::numeric_limits<int64_t>::max() - residualLifeDamage);
		}
		for(const auto & previous : before)
			recordArmyChange(previous);
	}

	void record(const StacksInjured & pack)
	{
		const auto * spell = dynamic_cast<const CSpell *>(mechanics.getSpell());
		if(mechanics.carriesOverwhelmingFormula())
			if(auto claim = overwhelmingFormulaClaim(battle, spell, mechanics.getCasterSide(),
				mechanics.getOverwhelmingFormulaToken(), pack.stacks))
				delegate.apply(*claim);
		for(const auto & injury : pack.stacks)
			recordResolvedSpellRecipient(injury.stackAttacked);
		recordedInjuries.insert(recordedInjuries.end(), pack.stacks.begin(), pack.stacks.end());
		if(mechanics.isGenuineHeroCast())
			originalHeroInjuries.insert(originalHeroInjuries.end(), pack.stacks.begin(), pack.stacks.end());
	}

	void record(BattleUnitsChanged & pack)
	{
		std::vector<ArmySnapshot> armyBefore;
		std::map<uint32_t, JsonNode> recipientStates;
		for(const auto & change : pack.changedStacks)
		{
			if(change.operation == UnitChanges::EOperation::UPDATE)
				if(const auto * unit = battle.battleGetUnitByID(change.id))
					if(const auto state = unit->acquireState())
						recipientStates.emplace(change.id, state->save());
			armyBefore.push_back(armySnapshot(change.id));
		}
		struct UnitState
		{
			uint32_t unitId;
			CreatureID creature;
			int32_t count;
			int64_t health;
		};
		std::vector<UnitState> before;
		before.reserve(pack.changedStacks.size());
		std::vector<uint32_t> updatedUnits;
		for(const auto & change : pack.changedStacks)
		{
			if(change.operation == UnitChanges::EOperation::ADD
				&& !vstd::contains(addedUnitIds, change.id))
			{
				battle::UnitInfo addedUnit;
				addedUnit.load(change.id, change.data);
				addedUnitIds.push_back(change.id);
				addedUnitDurations.emplace_back(change.id, addedUnit.phantomDuration);
			}
			if(change.operation != UnitChanges::EOperation::UPDATE || change.healthDelta <= 0
				|| vstd::contains(updatedUnits, change.id))
				continue;
			updatedUnits.push_back(change.id);
			const auto * unit = battle.battleGetUnitByID(change.id);
			if(unit)
				before.push_back({change.id, unit->creatureId(), unit->getCount(), unit->getAvailableHealth()});
		}

		// The wrapped callback remains the sole authority that applies the packet.
		// Outcomes below are derived from the resulting battle state, never from a
		// speculative copy of the spell effect.
		delegate.apply(pack);
		for(const auto & [id, previous] : recipientStates)
			if(const auto * unit = battle.battleGetUnitByID(id))
				if(const auto state = unit->acquireState(); state && state->save() != previous)
					recordResolvedSpellRecipient(id);
		for(const auto & previous : armyBefore)
			recordArmyChange(previous);

		for(const auto unitId : updatedUnits)
		{
			const auto * unit = battle.battleGetUnitByID(unitId);
			if(!unit)
				continue;
			const auto previous = std::ranges::find(before, unitId, &UnitState::unitId);
			if(previous == before.end())
				continue;
			const auto restored = std::max<int64_t>(0, unit->getAvailableHealth() - previous->health);
			if(restored <= 0)
				continue;

			const auto existing = std::ranges::find(recordedHealingChanges, unitId, &HealingChange::unitId);
			if(existing == recordedHealingChanges.end())
				recordedHealingChanges.push_back({unitId, previous->creature,
					previous->count, unit->getCount(), restored});
			else
			{
				existing->countAfter = unit->getCount();
				existing->healthRestored += restored;
			}
		}
	}

	static bool sameBonusState(const Bonus & left, const Bonus & right)
	{
		const auto samePropagationUpdater = [&]()
		{
			if(static_cast<bool>(left.propagationUpdater) != static_cast<bool>(right.propagationUpdater))
				return false;
			return !left.propagationUpdater
				|| left.propagationUpdater->toJsonNode() == right.propagationUpdater->toJsonNode();
		};
		// Bonus::toJsonNode covers every gameplay field exposed by content (including
		// parameters, limiter, updater and propagator).  The remaining serialized
		// state is compared explicitly so a packet-only refresh is never mistaken for
		// a no-op merely because its visible value stayed the same.
		return left.toJsonNode() == right.toJsonNode()
			&& samePropagationUpdater()
			&& left.customIconPath == right.customIconPath
			&& left.bonusOwner == right.bonusOwner
			&& left.spellCasterOwner == right.spellCasterOwner
			&& left.appliedByEnemy == right.appliedByEnemy;
	}

	static bool sameEffectState(const EffectState & left, const EffectState & right)
	{
		if(left.bonuses.size() != right.bonuses.size())
			return false;

		std::vector<bool> matched(right.bonuses.size(), false);
		for(const auto & leftBonus : left.bonuses)
		{
			size_t found = right.bonuses.size();
			for(size_t index = 0; index < right.bonuses.size(); ++index)
			{
				if(!matched[index] && sameBonusState(leftBonus, right.bonuses[index]))
				{
					found = index;
					break;
				}
			}
			if(found == right.bonuses.size())
				return false;
			matched[found] = true;
		}
		return true;
	}

	std::vector<EffectState> snapshot(uint32_t unitId) const
	{
		std::vector<EffectState> result;
		const auto * unit = battle.battleGetUnitByID(unitId);
		if(!unit)
			return result;

		const auto bonuses = unit->getBonuses(Selector::sourceType()(BonusSource::SPELL_EFFECT));
		for(const auto & bonus : *bonuses)
		{
			if(!bonus)
				continue;
			if(!bonus->sid.as<SpellID>().hasValue())
				continue;
			const SpellID spell = bonus->sid.as<SpellID>();
			auto state = std::ranges::find(result, spell, &EffectState::spell);
			if(state == result.end())
				state = result.emplace(result.end(), EffectState{spell, {}});
			state->bonuses.push_back(*bonus);
		}
		return result;
	}
	EffectState recipientBonuses(uint32_t unitId) const
	{
		EffectState result{SpellID::NONE, {}};
		if(const auto * unit = battle.battleGetUnitByID(unitId))
		{
			const auto bonuses = unit->getUnstackedBonuses(Selector::all);
			for(const auto & bonus : *bonuses)
				result.bonuses.push_back(*bonus);
		}
		return result;
	}

	static std::optional<int32_t> duration(const EffectState * state)
	{
		if(!state)
			return std::nullopt;
		std::optional<int32_t> result;
		for(const auto & bonus : state->bonuses)
		{
			if(!Bonus::NTurns(&bonus))
				continue;
			result = std::max(result.value_or(bonus.turnsRemain), static_cast<int32_t>(bonus.turnsRemain));
		}
		return result;
	}

	void record(SetStackEffect & pack)
	{
		stackEffectsTouched = true;
		newHorizonsSylvanTacticsV2::adjustAppliedBonuses(mechanics, pack);
		if(pack.exchange)
			for(const auto & endpoint : pack.exchange->endpoints)
				recordResolvedSpellRecipient(endpoint.id);
		captureHypnotizeCeiling(pack);
		noteResistanceAtCastStart(battle, pack, resistanceAtCastStart);
		stampSpellEffectOrigins(mechanics, battle, casterOwner, castSpellId, effectSpellId, pack, &resistanceAtCastStart);
		if(mechanics.isGenuineHeroCast())
			newHorizonsMetamagic::enchantmentCapabilities(mechanics.getHeroCaster(), battle, castSpellId, effectSpellId, pack);
		newHorizonsMetamagic::filterNewBonuses(battle, pack);
		infernoSpellSpecialties::preserveRefreshChronology(battle, pack);

		std::vector<uint32_t> touched;
		const auto collect = [&touched](const auto & changes)
		{
			for(const auto & [unitId, bonuses] : changes)
				if(!vstd::contains(touched, unitId))
					touched.push_back(unitId);
		};
		collect(pack.toAdd);
		collect(pack.toUpdate);
		collect(pack.toRemove);
		std::vector<ArmySnapshot> armyBefore;
		std::map<uint32_t, EffectState> recipientsBefore;
		for(const auto unitId : touched)
		{
			armyBefore.push_back(armySnapshot(unitId));
			recipientsBefore.emplace(unitId, recipientBonuses(unitId));
		}

		for(const auto unitId : touched)
		{
			if(std::ranges::none_of(initialEffectStates, [unitId](const auto & entry)
			{
				return entry.first == unitId;
			}))
				initialEffectStates.emplace_back(unitId, snapshot(unitId));
		}

		delegate.apply(pack);
		for(const auto & [id, previous] : recipientsBefore)
			if(!sameEffectState(previous, recipientBonuses(id)))
				recordResolvedSpellRecipient(id);
		for(const auto & previous : armyBefore)
			recordArmyChange(previous);
		effectChangesFinalized = false;
	}

	void captureHypnotizeCeiling(SetStackEffect & pack)
	{
		static const SpellID hypnotizeSpell(SpellID::decode("core:hypnotize"));
		if(castSpellId != hypnotizeSpell && effectSpellId != hypnotizeSpell)
			return;

		const auto capture = [this](auto & changes)
		{
			for(auto & [unitId, bonuses] : changes)
			{
				const auto * recipient = battle.battleGetUnitByID(unitId);
				if(!recipient)
					continue;

				for(auto & bonus : bonuses)
				{
					if(bonus.type != BonusType::HYPNOTIZED
						|| bonus.source != BonusSource::SPELL_EFFECT
						|| (bonus.sid != BonusSourceID(castSpellId)
							&& bonus.sid != BonusSourceID(effectSpellId)))
						continue;

					const int64_t maximumTargetHealth = mechanics.applySpellBonus(
						mechanics.getEffectValue(), recipient);
					if(maximumTargetHealth < 0)
						throw std::runtime_error("Hypnotize produced a negative captured health ceiling");

					JsonNode parameters;
					if(bonus.parameters)
					{
						try
						{
							parameters = bonus.parameters->template toCustom<JsonNode>();
						}
						catch(const std::exception &)
						{
							throw std::runtime_error("Hypnotize bonus has incompatible non-JSON parameters");
						}

						if(!parameters.isStruct())
							throw std::runtime_error("Hypnotize bonus parameters must be a named object");

						const auto & existingCeiling = parameters["maximumTargetHealth"];
						if(!existingCeiling.isNull()
							&& (existingCeiling.getType() != JsonNode::JsonType::DATA_INTEGER
								|| existingCeiling.Integer() != maximumTargetHealth))
							throw std::runtime_error("Hypnotize bonus has an incompatible captured health ceiling");
					}

					parameters["maximumTargetHealth"].Integer() = maximumTargetHealth;
					bonus.parameters = std::make_shared<BonusParameters>(parameters);
				}
			}
		};

		capture(pack.toAdd);
		capture(pack.toUpdate);
	}
};

bool hasCounterpressureEffect(const EffectPacketRecorder & recorder, BattleSide victimSide)
{
	return recorder.changedArmy(victimSide);
}

struct ProjectionCompletionContext
{
	const IBattleInfo & battle;
	const BattleSide casterSide;
	const int32_t round;
	const bool originalHeroCast;
	const bool consumeResponse;
	const SpellResponseState & responseAfterCast;
};

void completeHeroProjection(const BaseMechanics & mechanics, ServerCallback & server,
	const ProjectionCompletionContext & completion, const EffectPacketRecorder * effectRecorder)
{
	if(effectRecorder)
		effectRecorder->publishResolvedHeroEffects(completion.originalHeroCast ? std::optional(completion.casterSide) : std::nullopt);

	if(mechanics.getAutomaticHeroCast().automatic())
		server.recordCompletedAutomaticHeroSpellCast(completion.casterSide, mechanics.getSpellId(), mechanics.getAutomaticHeroCast());
	else
		server.recordCompletedHeroSpellCast(completion.casterSide, mechanics.battle()->battleGetSpellLevel(mechanics.getSpellId()));
	if(completion.consumeResponse)
	{
		SetSpellResponseState consumedResponse;
		consumedResponse.battleID = completion.battle.getBattleID();
		consumedResponse.side = completion.casterSide;
		consumedResponse.state = completion.responseAfterCast;
		server.apply(consumedResponse);
	}

	if(completion.originalHeroCast && effectRecorder)
	{
		const auto victimSide = mechanics.battle()->otherSide(completion.casterSide);
		if(hasCounterpressureEffect(*effectRecorder, victimSide))
		{
			const auto * recipientHero = completion.battle.getSideHero(victimSide);
			if(hasCounterpressurePerk(recipientHero))
			{
				auto armed = completion.battle.getSpellResponseState(victimSide);
				const auto previous = armed;
				armed.armAt(completion.round);
				if(armed != previous)
				{
					SetSpellResponseState response;
					response.battleID = completion.battle.getBattleID();
					response.side = victimSide;
					response.state = armed;
					server.apply(response);
				}
			}
		}
	}
}

}

namespace SRSLPraserHelpers
{
	static int XYToHex(int x, int y)
	{
		return x + GameConstants::BFIELD_WIDTH * y;
	}

	static int XYToHex(std::pair<int, int> xy)
	{
		return XYToHex(xy.first, xy.second);
	}

	static int hexToY(int battleFieldPosition)
	{
		return battleFieldPosition/GameConstants::BFIELD_WIDTH;
	}

	static int hexToX(int battleFieldPosition)
	{
		int pos = battleFieldPosition - hexToY(battleFieldPosition) * GameConstants::BFIELD_WIDTH;
		return pos;
	}

	static std::pair<int, int> hexToPair(int battleFieldPosition)
	{
		return std::make_pair(hexToX(battleFieldPosition), hexToY(battleFieldPosition));
	}

	//moves hex by one hex in given direction
	//0 - left top, 1 - right top, 2 - right, 3 - right bottom, 4 - left bottom, 5 - left
	static std::pair<int, int> gotoDir(int x, int y, int direction)
	{
		switch(direction)
		{
		case 0: //top left
			return std::make_pair((y%2) ? x-1 : x, y-1);
		case 1: //top right
			return std::make_pair((y%2) ? x : x+1, y-1);
		case 2:  //right
			return std::make_pair(x+1, y);
		case 3: //right bottom
			return std::make_pair((y%2) ? x : x+1, y+1);
		case 4: //left bottom
			return std::make_pair((y%2) ? x-1 : x, y+1);
		case 5: //left
			return std::make_pair(x-1, y);
		default:
			throw std::runtime_error("Disaster: wrong direction in SRSLPraserHelpers::gotoDir!\n");
		}
	}

	static std::pair<int, int> gotoDir(std::pair<int, int> xy, int direction)
	{
		return gotoDir(xy.first, xy.second, direction);
	}

	static bool isGoodHex(std::pair<int, int> xy)
	{
		return xy.first >=0 && xy.first < GameConstants::BFIELD_WIDTH && xy.second >= 0 && xy.second < GameConstants::BFIELD_HEIGHT;
	}

	//helper function for rangeInHexes
	static std::set<ui16> getInRange(unsigned int center, int low, int high)
	{
		std::set<ui16> ret;
		if(low == 0)
		{
			ret.insert(center);
		}

		std::pair<int, int> mainPointForLayer[6]; //A, B, C, D, E, F points
		for(auto & elem : mainPointForLayer)
			elem = hexToPair(center);

		for(int it=1; it<=high; ++it) //it - distance to the center
		{
			for(int b=0; b<6; ++b)
				mainPointForLayer[b] = gotoDir(mainPointForLayer[b], b);

			if(it>=low)
			{
				std::pair<int, int> curHex;

				//adding lines (A-b, B-c, C-d, etc)
				for(int v=0; v<6; ++v)
				{
					curHex = mainPointForLayer[v];
					for(int h=0; h<it; ++h)
					{
						if(isGoodHex(curHex))
							ret.insert(XYToHex(curHex));
						curHex = gotoDir(curHex, (v+2)%6);
					}
				}

			} //if(it>=low)
		}

		return ret;
	}
}

BattleSpellMechanics::BattleSpellMechanics(const IBattleCast * event,
										   std::shared_ptr<effects::Effects> effects_,
										   std::shared_ptr<IReceptiveCheck> targetCondition_):
	BaseMechanics(event),
	eventSnapshot(dynamic_cast<const BattleCast *>(event)
		? std::make_optional(*dynamic_cast<const BattleCast *>(event)) : std::nullopt),
	effects(std::move(effects_)),
	targetCondition(std::move(targetCondition_))
{}

std::span<const uint32_t> BattleSpellMechanics::getResolvedHeroRecipients() const
{
	return evaluatedHeroRecipients;
}

std::span<const BattleStackAttacked> BattleSpellMechanics::getResolvedHeroInjuries() const
{
	return evaluatedHeroInjuries;
}

void BattleSpellMechanics::forEachEffect(const std::function<bool (const spells::effects::Effect &)> & fn) const
{
	if (!effects)
		return;

	effects->forEachActiveEffect(this, [&](const spells::effects::Effect * eff, bool & stop)
	{
		if(!eff)
			return;

		if(fn(*eff))
			stop = true;
	});
}

BattleSpellMechanics::~BattleSpellMechanics() = default;

void BattleSpellMechanics::applyEffects(ServerCallback * server, const Target & targets, bool indirect, bool ignoreImmunity) const
{
	spellCasualtyQuotas.clear();
	spellRedemption = battle::RedemptionEvent{};
	Target unlockedTargets = targets;
	const bool naturesWrath = newHorizonsNaturesWrath::enabled(*this);
	const auto * battleState = battle() ? battle()->getBattle() : nullptr;
	if(battleState && newHorizonsRegenerationEffects::isMassSpell(owner, battleState->getMagicRules()))
		vstd::erase_if(unlockedTargets, [](const Destination & destination)
		{
			return !newHorizonsRegenerationEffects::eligible(destination.unitValue);
		});


	auto callback = [&](const effects::Effect * effect, bool & stop)
	{
		if(indirect == effect->indirect)
		{
			if(ignoreImmunity)
			{
				effect->apply(server, this, unlockedTargets);
			}
			else
			{
				Target filtered = effect->filterTarget(this, unlockedTargets);
				effect->apply(server, this, filtered);
			}
		}
	};

	effects->forEachEffect(getEffectLevel(), callback);
	if(server) spellRedemption.complete(*battle(), *server);
}

bool BattleSpellMechanics::canBeCast(Problem & problem) const
{
	// Cure chooses its outcome only after an accepted cast. Submitted selections
	// remain reserved wire fields and cannot influence eligibility or probability.
	if(getCureAffliction() != SpellID::NONE || !getCurePhysicalAffliction().empty())
		return adaptGenericProblem(problem);

	// The shared Hero Action ledger is payload-aware: Divine Mandate's typed
	// Spell grant may pay only for a Light spell. Keep this in the authoritative
	// mechanics path so forged StartAction/cast metadata cannot spend a grant.
	if(mode == Mode::HERO && !getAutomaticHeroCast().automatic() && battle()->battleUsesHeroCommands()
		&& !battle()->battleGetSpellActionAllowance(casterSide, owner->getId()))
		return adaptGenericProblem(problem);

	if(!newHorizonsMagic::spellAllowedByBattleRoster(*battle(), owner->getId()))
		return adaptGenericProblem(problem);
	if(owner->getJsonKey() == newHorizonsRealityWarp::SPELL_KEY
		&& (mode != Mode::HERO || !getHeroCaster() || !usesNewHorizonsMagicV3()))
		return adaptGenericProblem(problem);
	// The mixed route/power contract belongs to saved-v3 rules. A legacy cast
	// must fail before costs, rather than paying for the Lua guard's empty route.
	if(owner->getJsonKey() == newHorizonsNaturesWrath::SPELL_KEY
		&& !newHorizonsNaturesWrath::enabled(*this))
		return adaptGenericProblem(problem);
	if(owner->getJsonKey() == newHorizonsPandemonium::SPELL_KEY
		&& !newHorizonsPandemonium::enabled(*this))
		return adaptGenericProblem(problem);
	// Blink's target geometry and School-scaled radius are defined by the saved
	// v3 snapshot. Do not let a legacy-profile cast spend resources as a no-op.
	if(isNewHorizonsBlinkSpell(owner) && !usesNewHorizonsMagicV3())
		return adaptGenericProblem(problem);
	// Vengeful Vines exists only in the saved v3 roster. Reject stale requests
	// before any mana or hero-action state can be committed.
	const auto * battleState = battle()->getBattle();
	const auto & savedRules = battleState->getMagicRules();
	if(owner->getJsonKey() == newHorizonsVengefulVines::SPELL_KEY
		&& !newHorizonsVengefulVines::enabled(savedRules, owner->getId()))
		return adaptGenericProblem(problem);
	// Entangle's movement-only duration contract belongs to saved-v3 rules.
	// Reject stale requests before spending resources, rather than allowing
	// the Lua effect's defensive version guard to turn a cast into a no-op.
	if(owner->getJsonKey() == "new-horizons:entangle" && !usesNewHorizonsMagicV3())
		return adaptGenericProblem(problem);
	// Summon Trolls uses the saved-v3 School-rank Spell Power formula and
	// temporary Nature-summon state. Reject stale requests before resources or a
	// Hero Action can be spent; its Lua guard alone would only prevent the effect.
	if(owner->getJsonKey() == NEW_HORIZONS_SUMMON_TROLLS_SPELL && !usesNewHorizonsMagicV3())
		return adaptGenericProblem(problem);
	// Verdant Prison's shared pool, Warden bonus, and legal spawn ring are
	// defined by the saved-v3 snapshot. Reject stale casts before any resources
	// or Hero Action can be spent.
	if(owner->getJsonKey() == NEW_HORIZONS_VERDANT_PRISON_SPELL && !usesNewHorizonsMagicV3())
		return adaptGenericProblem(problem);
	// Hydra's Vitality relies on the saved-v3 max-health basis and compact
	// survivor ledger. Reject legacy snapshots before any resource/action cost.
	if(owner->getJsonKey() == NEW_HORIZONS_HYDRAS_VITALITY_SPELL && !usesNewHorizonsMagicV3())
		return adaptGenericProblem(problem);
	if(owner->getJsonKey() == newHorizonsMagic::SHADOW_SOUL_REAPER_SPELL
		&& !newHorizonsMagic::soulReaperEnabled(battle()->getBattle()->getMagicRules(), owner->getId()))
		return adaptGenericProblem(problem);
	if(owner->getJsonKey() == newHorizonsMagic::SHADOW_DOOM_SPELL
		&& !newHorizonsMagic::doomRulesEnabled(battle()->getBattle()->getMagicRules(), owner->getId()))
		return adaptGenericProblem(problem);

	// Overcharge is an action parameter, not a client-side damage hint.  Keep
	// the legality gate in the authoritative mechanics path so malformed or
	// stale requests cannot spend a hero action/mana with a different effect.
	const auto & chargeRules = battle()->getBattle()->getMagicRules();
	if(!newHorizonsMagic::magicArrowSelectionValid(chargeRules, owner->getId(),
		dynamic_cast<const CGHeroInstance *>(caster), getEffectPower(), getOvercharge(),
		mode == Mode::HERO && !getAutomaticHeroCast().automatic()))
		return adaptGenericProblem(problem);

	const bool selectiveDispel = isSelectiveDispel();
	const bool massSlow = isMassSlow();
	const auto * castingHero = dynamic_cast<const CGHeroInstance *>(caster);
	const bool newHorizonsRegeneration = newHorizonsRegenerationEffects::isSpell(owner,
		battle()->getBattle()->getMagicRules());
	const bool newHorizonsHydrasVitality = owner->getJsonKey() == NEW_HORIZONS_HYDRAS_VITALITY_SPELL;
	const bool newHorizonsLifeDrain = isNewHorizonsLifeDrainSpell(owner,
		battle()->getBattle()->getMagicRules());
	const bool newHorizonsSoulChain = isNewHorizonsSoulChainSpell(owner,
		battle()->getBattle()->getMagicRules());
	if(selectiveDispel && (mode != Mode::HERO || owner->getId() != SpellID::DISPEL || !castingHero
		|| !castingHero->hasActivePerk("new-horizons:sorceryMagic", "new-horizons:sorceryMagic.selectiveDispel")))
		return adaptGenericProblem(problem);
	if(massSlow && (newHorizonsMagic::hasDistinctMassSlow(savedRules)
		|| mode != Mode::HERO || owner->getId() != SpellID::SLOW || !castingHero
		|| !castingHero->hasActivePerk("new-horizons:sorceryMagic", "new-horizons:sorceryMagic.temporalField")
		|| casterSide == BattleSide::NONE || battle()->battleWasTemporalFieldUsed(casterSide)))
		return adaptGenericProblem(problem);

	const auto automatic = getAutomaticHeroCast();
	if(automatic.automatic() && (mode != Mode::HERO
		|| !automaticHeroCastAllowed(*battle(), castingHero, owner, automatic)))
		return adaptGenericProblem(problem);
	// Triggered HERO casts retain native effects and immunities, but have no
	// discretionary action allowance. CREATURE_ACTIVE preserves BLOCK_ALL_MAGIC
	// while bypassing only the HERO allowance checks in the common permission gate.
	auto genProblem = battle()->battleCanCastSpell(caster,
		automatic.automatic() ? Mode::CREATURE_ACTIVE : mode, owner->getId());
	// Orb of Inhibition (BLOCK_ALL_MAGIC) must not block level-0 creature abilities (stone gaze, death stare, ...)
	if(genProblem == ESpellCastProblem::MAGIC_IS_BLOCKED && getSpellLevel() <= 0)
		genProblem = ESpellCastProblem::OK;
	if(genProblem != ESpellCastProblem::OK)
		return adaptProblem(genProblem, problem);

	switch(mode)
	{
	case Mode::HERO:
		{
			//todo: unify hero|creature spell cost
			if(!castingHero)
			{
				logGlobal->debug("CSpell::canBeCast: invalid caster");
				genProblem = ESpellCastProblem::NO_HERO_TO_CAST_SPELL;
			}
			else if(!automatic.automatic() && !castingHero->getArt(ArtifactPosition::SPELLBOOK))
				genProblem = ESpellCastProblem::NO_SPELLBOOK;
			else if(!automatic.automatic() && !castingHero->canCastThisSpell(owner)
				&& !(battle() && quickStudySpecialty::canCopy(*battle(), *castingHero, owner->getId())))
				genProblem = ESpellCastProblem::HERO_DOESNT_KNOW_SPELL;
			else
			{
				int requiredMana = automatic.automatic() ? 0 : battle()->battleGetSpellCost(owner, castingHero,
					massSlow ? 3 : 1);
				if(!automatic.automatic())
				{
					const auto chargedCost = newHorizonsMagic::magicArrowManaCost(chargeRules, owner->getId(),
						requiredMana, getOvercharge());
					if(!chargedCost)
						return adaptGenericProblem(problem);
					requiredMana = *chargedCost;
				}
				if(castingHero->getManaAvailable() < requiredMana) // target selection validates the exact fraction
					genProblem = ESpellCastProblem::NOT_ENOUGH_MANA;
			}
		}
		break;
	}

	if(genProblem != ESpellCastProblem::OK)
		return adaptProblem(genProblem, problem);

	if(!owner->isCombat())
		return adaptProblem(ESpellCastProblem::ADVMAP_SPELL_INSTEAD_OF_BATTLE_SPELL, problem);

	const PlayerColor player = caster->getCasterOwner();
	const BattleSide side = battle()->playerToSide(player);

	if(side == BattleSide::NONE)
		return adaptProblem(ESpellCastProblem::INVALID, problem);

	//Cursed Ground blocks magic of creatures - their active casts as well as passively triggered abilities
	bool castByCreature = (mode == Mode::CREATURE_ACTIVE || mode == Mode::ENCHANTER || mode == Mode::PASSIVE) && !caster->getHeroCaster();

	if(castByCreature && owner->isMagical())
	{
		const auto * unitCaster = battle()->battleGetUnitByID(caster->getCasterUnitId());

		if(unitCaster && unitCaster->hasBonusOfType(BonusType::BLOCK_CREATURE_MAGIC))
			return adaptProblem(ESpellCastProblem::MAGIC_IS_BLOCKED, problem);
	}

	//effect like Recanter's Cloak. Blocks also passive casting.
	//TODO: check any possible caster

	if(battle()->battleMaxSpellLevel(side) < getSpellLevel() || battle()->battleMinSpellLevel(side) > getSpellLevel())
		return adaptProblem(ESpellCastProblem::SPELL_LEVEL_LIMIT_EXCEEDED, problem);

	if(mode == Mode::HERO && castingHero && !automatic.automatic() && itemSpellRules::castAlready(*castingHero, *owner, *battle()))
	{
		MetaString text = MetaString::createFromTextID("new-horizons.combat.spell.onceInBattle");
		text.replaceName(owner->getId());
		problem.add(std::move(text), spells::Problem::NORMAL);
		return false;
	}

	if(newHorizonsRegeneration)
	{
		if(!tentActions::heroItemOrWitchHutCast(*battle(), mode, caster, castingHero))
			return adaptGenericProblem(problem);
		const bool availableTarget = std::ranges::any_of(battle()->battleGetAllUnits(false), [this](const battle::Unit * unit)
		{
			return newHorizonsRegenerationEffects::eligible(unit) && ownerMatches(unit, true)
				&& isReceptive(unit);
		});
		return availableTarget ? true : adaptProblem(ESpellCastProblem::NO_APPROPRIATE_TARGET, problem);
	}

	if(isNewHorizonsBlinkSpell(owner))
	{
		if(mode != Mode::HERO || !castingHero || casterSide == BattleSide::NONE)
			return adaptGenericProblem(problem);

		const bool availableTarget = std::ranges::any_of(battle()->battleGetAllUnits(false), [this](const battle::Unit * unit)
		{
			return unit && unit->alive() && unit->isValidTarget(false)
				&& !unit->isInvincible() && isReceptive(unit)
				&& newHorizonsBlink::preview(*this, unit).has_value();
		});
		return availableTarget ? true : adaptProblem(ESpellCastProblem::NO_APPROPRIATE_TARGET, problem);
	}

	if(newHorizonsHydrasVitality)
	{
		if(!tentActions::heroItemOrWitchHutCast(*battle(), mode, caster, castingHero))
			return adaptGenericProblem(problem);
		const bool availableTarget = std::ranges::any_of(battle()->battleGetAllUnits(false), [this](const battle::Unit * unit)
		{
			return newHorizonsRegenerationEffects::eligible(unit) && ownerMatches(unit, true)
				&& isReceptive(unit);
		});
		return availableTarget ? true : adaptProblem(ESpellCastProblem::NO_APPROPRIATE_TARGET, problem);
	}

	if(newHorizonsLifeDrain)
	{
		if(mode != Mode::HERO || !castingHero || casterSide == BattleSide::NONE)
			return adaptGenericProblem(problem);
		bool availableEnemy = false;
		bool availableFriend = false;
		for(const auto * unit : battle()->battleGetAllUnits(false))
		{
			if(!unit || !unit->alive() || !unit->isValidTarget(false)
				|| !isReceptive(unit))
				continue;
			if(battle()->battleGetOwner(unit) == battle()->sideToPlayer(battle()->otherSide(casterSide)) && !unit->isInvincible())
				availableEnemy = true;
			else if(battle()->battleGetOwner(unit) == getCasterColor())
				availableFriend = true;
		}
		return availableEnemy && availableFriend
			? true : adaptProblem(ESpellCastProblem::NO_APPROPRIATE_TARGET, problem);
	}

	if(newHorizonsSoulChain)
	{
		if(mode != Mode::HERO || !castingHero || casterSide == BattleSide::NONE)
			return adaptGenericProblem(problem);

		const auto availableTarget = std::ranges::any_of(battle()->battleGetAllUnits(false), [this](const battle::Unit * unit)
		{
			return unit && unit->alive() && isReceptive(unit)
				&& newHorizonsSoulChain::validEnemyTargetSet(*battle(), casterSide,
					Target{Destination(unit)});
		});
		return availableTarget ? true : adaptProblem(ESpellCastProblem::NO_APPROPRIATE_TARGET, problem);
	}

	if(isNewHorizonsStormOfDaggers())
	{
		if(mode != Mode::HERO || !castingHero)
			return adaptGenericProblem(problem);

		const auto availableTarget = std::ranges::any_of(battle()->battleGetAllUnits(false), [this](const battle::Unit * unit)
		{
			return unit && unit->alive() && unit->isValidTarget(false) && !unit->isInvincible()
				&& battle()->battleGetOwner(unit) == battle()->sideToPlayer(battle()->otherSide(casterSide))
				&& isReceptive(unit);
		});
		return availableTarget ? true : adaptProblem(ESpellCastProblem::NO_APPROPRIATE_TARGET, problem);
	}

	if(isNewHorizonsVengefulVinesSpell(owner, savedRules))
	{
		if(mode != Mode::HERO || !castingHero || casterSide == BattleSide::NONE)
			return adaptGenericProblem(problem);

		const auto enemySide = battle()->otherSide(casterSide);
		const bool availableTarget = std::ranges::any_of(battle()->battleGetAllUnits(false),
			[this, enemySide](const battle::Unit * unit)
		{
			return unit && unit->alive() && unit->isValidTarget(false) && !unit->isInvincible()
				&& unit->unitSide() == enemySide && isReceptive(unit);
		});
		return availableTarget ? true : adaptProblem(ESpellCastProblem::NO_APPROPRIATE_TARGET, problem);
	}

	// Spellbook/target-picker availability cannot know the eventual Cure choice.
	// Accept the spell when some friendly living unit can be healed or has a
	// supported affliction; canBeCastAt below validates the submitted selection
	// against the exact target before the server spends anything.
	if(isNewHorizonsCure()) return canCastCure(problem, castingHero);

	return effects->applicable(problem, this);
}

bool BattleSpellMechanics::canCastAtTarget(const battle::Unit * target) const
{
	if(mode == Mode::HERO)
		return true;

	if(!target)
		return true;

	auto spell = getSpell();
	int range = caster->getEffectRange(spell);

	if(range <= 0)
		return true;

	auto casterStack = battle()->battleGetStackByID(caster->getCasterUnitId(), false);
	std::vector<BattleHex> casterPos = { casterStack->getPosition() };
	BattleHex casterWidePos = casterStack->occupiedHex();
	if(casterWidePos != BattleHex::INVALID)
		casterPos.push_back(casterWidePos);

	std::vector<BattleHex> destPos = { target->getPosition() };
	BattleHex destWidePos = target->occupiedHex();
	if(destWidePos != BattleHex::INVALID)
		destPos.push_back(destWidePos);
	
	int minDistance = std::numeric_limits<int>::max();
	for(auto & caster : casterPos)
		for(auto & dest : destPos)
		{
			int distance = BattleHex::getDistance(caster, dest);
			if(distance < minDistance)
				minDistance = distance;
		}

	if(minDistance > range)
		return false;
	
	return true;
}

bool BattleSpellMechanics::canBeCastAt(const Target & target) const
{
	spells::detail::ProblemImpl ignore;
	return canBeCastAt(target, ignore);
}

bool BattleSpellMechanics::canBeCastAt(const Target & target, Problem & problem) const
{
	if(!canBeCast(problem))
		return false;
	if(targetsSanctifiedStackDirectly(*this, target))
		return false;

	const bool newHorizonsCure = isNewHorizonsCure();
	const bool naturesWrath = newHorizonsNaturesWrath::enabled(*this);
	const bool newHorizonsHydrasVitality = owner->getJsonKey() == NEW_HORIZONS_HYDRAS_VITALITY_SPELL;
	const bool newHorizonsPhysicalPoison = mode == Mode::HERO && getHeroCaster()
		&& newHorizonsMagic::physicalPoisonEnabled(battle()->getBattle()->getMagicRules(), owner->getId());
	const bool newHorizonsRegeneration = newHorizonsRegenerationEffects::isSpell(owner,
		battle()->getBattle()->getMagicRules());
	const bool newHorizonsMassRegeneration = newHorizonsRegenerationEffects::isMassSpell(owner,
		battle()->getBattle()->getMagicRules());
	const bool newHorizonsLifeDrain = isNewHorizonsLifeDrainSpell(owner,
		battle()->getBattle()->getMagicRules());
	const bool newHorizonsBlink = isNewHorizonsBlinkSpell(owner);
	const bool newHorizonsSoulChain = isNewHorizonsSoulChainSpell(owner,
		battle()->getBattle()->getMagicRules());
	const bool vengefulVinesEnabled = isNewHorizonsVengefulVinesSpell(owner,
		battle()->getBattle()->getMagicRules());
	Target spellTarget = transformSpellTarget(target);
	if(owner->getId() == SpellID::TELEPORT && !target.empty())
	{
		const auto * traveler = target.front().unitValue;
		if(!traveler && target.front().hexValue.isAvailable())
			traveler = battle()->battleGetUnitByPos(target.front().hexValue, true);
		if(traveler && newHorizonsSerpentsEmbrace::blocksVoluntaryMovement(*traveler))
			return false;
	}
	if(naturesWrath)
	{
		if(target.size() != 1 || spellTarget.size() != 1)
			return false;
		const auto * first = spellTarget.front().unitValue;
		if(!first && spellTarget.front().hexValue.isAvailable())
			first = battle()->battleGetUnitByPos(spellTarget.front().hexValue, true);
		if(!newHorizonsNaturesWrath::validConductor(first))
			return false;
	}
	if(newHorizonsBlink)
	{
		if(mode != Mode::HERO || target.size() != 1)
			return false;

		const battle::Unit * blinkTarget = target.front().unitValue;
		if(!blinkTarget && target.front().hexValue.isValid())
			blinkTarget = battle()->battleGetUnitByPos(target.front().hexValue, true);
		if(!blinkTarget && spellTarget.size() == 1)
			blinkTarget = spellTarget.front().unitValue;
		if(!blinkTarget || !blinkTarget->alive() || !blinkTarget->isValidTarget(false)
			|| blinkTarget->isGhost() || blinkTarget->isInvincible()
			|| !isReceptive(blinkTarget))
			return false;

		// This same shared preview is consumed by the Lua effect, UI, and AI.
		// Empty landing rings fail before mana or Hero Action are committed.
		return newHorizonsBlink::preview(*this, blinkTarget).has_value();
	}
	if(vengefulVinesEnabled)
	{
		const auto path = newHorizonsVengefulVines::footprint(target);
		if(mode != Mode::HERO || casterSide == BattleSide::NONE || path.size() != 3
			|| spellTarget.size() != path.size())
			return false;

		const auto enemySide = battle()->otherSide(casterSide);
		const bool affectedEnemy = std::ranges::any_of(battle()->battleGetAllUnits(false),
			[this, enemySide, &path](const battle::Unit * unit)
			{
				return unit && unit->alive() && unit->isValidTarget(false) && !unit->isInvincible()
					&& unit->unitSide() == enemySide && isReceptive(unit)
					&& std::ranges::any_of(path, [unit](const BattleHex & hex)
					{
						return unit->coversPos(hex);
					});
			});
		if(!affectedEnemy)
			return false;
	}
	if(newHorizonsLifeDrain)
	{
		if(mode != Mode::HERO || casterSide == BattleSide::NONE
			|| target.size() != 2 || spellTarget.size() != 2)
			return false;

		const auto * enemy = spellTarget[0].unitValue;
		const auto * ally = spellTarget[1].unitValue;
		if(!enemy || !ally || enemy == ally
			|| !enemy->alive() || !ally->alive()
			|| !enemy->isValidTarget(false) || !ally->isValidTarget(false)
			|| battle()->battleGetOwner(enemy) != battle()->sideToPlayer(battle()->otherSide(casterSide))
			|| battle()->battleGetOwner(ally) != getCasterColor()
			|| enemy->isInvincible()
			|| !isReceptive(enemy) || !isReceptive(ally))
			return false;
	}
	if(isNewHorizonsStormOfDaggers())
	{
		if(mode != Mode::HERO || casterSide == BattleSide::NONE
			|| target.size() < 1 || target.size() > newHorizonsMagic::STORM_OF_DAGGERS_MAX_TARGETS
			|| spellTarget.size() != target.size())
			return false;

		std::set<uint32_t> selectedUnitIds;
		for(const auto & destination : spellTarget)
		{
			const auto * unit = destination.unitValue;
			if(!unit || !unit->alive() || !unit->isValidTarget(false) || unit->isInvincible()
				|| battle()->battleGetOwner(unit) != battle()->sideToPlayer(battle()->otherSide(casterSide))
				|| !isReceptive(unit)
				|| !selectedUnitIds.insert(unit->unitId()).second)
				return false;
		}
	}
	if(newHorizonsSoulChain)
	{
		if(mode != Mode::HERO || casterSide == BattleSide::NONE
			|| target.size() < 1 || target.size() > static_cast<size_t>(newHorizonsSoulChain::maximumTargets(*battle(), casterSide))
			|| spellTarget.size() != target.size()
			|| !newHorizonsSoulChain::validEnemyTargetSet(*battle(), casterSide, target)
			|| !newHorizonsSoulChain::validEnemyTargetSet(*battle(), casterSide, spellTarget))
			return false;

		// This spell's ordered selection is its relationship contract. Never let a
		// generic effect transform substitute, reorder, or silently drop a unit.
		for(size_t index = 0; index < target.size(); ++index)
		{
			const auto * unit = target[index].unitValue;
			if(!unit || spellTarget[index].unitValue != unit || !isReceptive(unit))
				return false;
		}
	}
	if(newHorizonsCure)
	{
		if(getCureAffliction() != SpellID::NONE || !getCurePhysicalAffliction().empty())
			return false;
		if(mode != Mode::HERO || target.size() != 1 || spellTarget.size() != 1)
			return false;

		const auto * cureTarget = spellTarget.front().unitValue;
		// Human targeting can be hex-only; never redirect an explicit unit identity.
		if(!cureTarget && !target.front().unitValue && spellTarget.front().hexValue.isAvailable())
			cureTarget = battle()->battleGetUnitByPos(spellTarget.front().hexValue, true);
		if(!curePhysical::livingTarget(cureTarget)
			|| !ownerMatches(cureTarget, true) || !isReceptive(cureTarget))
			return false;

		const auto & rules = battle()->getBattle()->getMagicRules();
		const auto choices = curePhysical::eligibleKinds(rules, cureTarget);
		if(!getCureProjectionKind().empty()
			&& std::ranges::find(choices, getCureProjectionKind()) == choices.end())
			return false;
		if(choices.empty()
			&& cureTarget->healingCapacity(std::numeric_limits<int64_t>::max(),
				battle::livingPermanentHealingLevel(*cureTarget), EHealPower::PERMANENT) <= 0)
			return false;
	}
	if(newHorizonsHydrasVitality)
	{
		if(!tentActions::heroItemOrWitchHutCast(*battle(), mode, caster, getHeroCaster()) || target.size() != 1)
			return false;

		// Human creature targeting can arrive as a hex-only destination. Generic
		// transformSpellTarget intentionally retains that hex for effect scripts;
		// resolve only this spell's selected footprint here so the pre-cost
		// eligibility and overflow checks see the same wide stack as Lua.
		const battle::Unit * vitalityTarget = nullptr;
		std::set<uint32_t> resolvedTargetIds;
		for(const auto & destination : spellTarget)
		{
			const battle::Unit * candidate = destination.unitValue;
			if(!candidate && destination.hexValue.isValid())
				candidate = battle()->battleGetUnitByPos(destination.hexValue, true);
			if(!candidate || !resolvedTargetIds.insert(candidate->unitId()).second)
				continue;
			if(resolvedTargetIds.size() > 1)
				return false;
			vitalityTarget = candidate;
		}
		if(!vitalityTarget)
			return false;
		if(!newHorizonsRegenerationEffects::eligible(vitalityTarget)
			|| !ownerMatches(vitalityTarget, true)
			|| !isReceptive(vitalityTarget))
			return false;

		// The script effect also rejects an unrepresentable bonus value, but
		// spell-target applicability runs before resources are charged. Keep this
		// guard here as well so the action cannot consume mana before a Lua
		// transform filters the target out.
		const auto vitalityState = vitalityTarget->acquireState();
		const int64_t referenceMaximum = vitalityState->getCapacityHealthReferenceMax();
		const int64_t effectPercentMillionths = std::clamp<int64_t>(getEffectValue(), 25'000'000, 50'000'000);
		const int64_t targetMaximum = referenceMaximum
			* (100'000'000 + effectPercentMillionths) / 100'000'000;
		if(referenceMaximum <= 0 || targetMaximum > std::numeric_limits<int32_t>::max())
			return false;
	}
	if(newHorizonsRegeneration)
	{
		if(!tentActions::heroItemOrWitchHutCast(*battle(), mode, caster, getHeroCaster()))
			return false;
		if(newHorizonsMassRegeneration)
			return isMassive() && !target.empty();
		if(target.size() != 1 || spellTarget.size() != 1)
			return false;
		const auto * regenerationTarget = spellTarget.front().unitValue;
		if(!newHorizonsRegenerationEffects::eligible(regenerationTarget)
			|| !ownerMatches(regenerationTarget, true)
			|| !isReceptive(regenerationTarget))
			return false;
	}
	if(newHorizonsPhysicalPoison)
	{
		if(target.size() != 1 || spellTarget.size() != 1 || casterSide == BattleSide::NONE)
			return false;

		const auto * poisonTarget = spellTarget.front().unitValue;
		// Human targeting can be hex-only; never redirect an explicit unit identity.
		if(!poisonTarget && !target.front().unitValue && spellTarget.front().hexValue.isAvailable())
			poisonTarget = battle()->battleGetUnitByPos(spellTarget.front().hexValue, true);
		if(!isLivingPhysicalPoisonTarget(poisonTarget)
			|| poisonTarget->unitSide() != battle()->otherSide(casterSide)
			|| poisonTarget->isInvincible()
			|| !isReceptive(poisonTarget))
			return false;
	}

	const battle::Unit * mainTarget = nullptr;

	if(!vengefulVinesEnabled && spellTarget.front().unitValue)
	{
		mainTarget = spellTarget.front().unitValue;
	}
	else if(!vengefulVinesEnabled && spellTarget.front().hexValue.isValid())
	{
		mainTarget = battle()->battleGetUnitByPos(target.front().hexValue, true);
	}

	if(!canCastAtTarget(mainTarget))
		return false;

	if (!getSpell()->canCastOnSelf() && !getSpell()->canCastOnlyOnSelf())
	{
		if(mainTarget && mainTarget == caster)
			return false; // can't cast on self

		if(mainTarget && mainTarget->isInvincible() && getSpell()->isNegative())
			return false;
	}
	else if(getSpell()->canCastOnlyOnSelf())
	{
		if(!mainTarget || mainTarget != caster)
			return false; // can't cast on others
	}
	// Cure's target and selected affliction (or healing need) were validated
	// above. Its legacy HEAL/DISPEL applicability checks do not recognize
	// physical-only Poison, so do not let those checks reject a valid action.
	if(newHorizonsCure || newHorizonsRegeneration || newHorizonsHydrasVitality
		|| newHorizonsPhysicalPoison || newHorizonsLifeDrain
		|| newHorizonsSoulChain || vengefulVinesEnabled
		|| naturesWrath)
		return true;

	return effects->applicable(problem, this, target, spellTarget) || newHorizonsFrostMantle::centredOnStack(*this, target);
}

void BattleSpellMechanics::cast(ServerCallback * server, const Target & target)
{
	if(!getCureProjectionKind().empty())
		throw std::logic_error("A Cure forecast outcome cannot be cast");
	evaluatedHeroRecipients.clear();
	evaluatedHeroInjuries.clear();
	evaluatedOverflow.reset();
	spellCasualtyQuotas.clear();
	spellRedemption = battle::RedemptionEvent{};
	if(eventSnapshot && !eventSnapshot->hasSpellcraftTargetSnapshot()
		&& mode == Mode::HERO && getHeroCaster()
		&& getHeroCaster()->hasActivePerk(std::string(newHorizonsMagic::SPELLCRAFT_SKILL),
			std::string(newHorizonsSpellcraft::CONCENTRATION)))
	{
		eventSnapshot->mechanicsForTarget(target)->cast(server, target);
		return;
	}
	// wouldResist may be called from script target preparation or from a
	// secondary-hit consumer while an authoritative cast is running. Keep its
	// callback and RNG access strictly inside this cast, including all early
	// returns and exceptional exits.
	const auto clearResistanceContext = vstd::makeScopeGuard([this]()
	{
		clearPandemoniumDebuffs();
		activeResistanceServer = nullptr;
		activeResistanceRng = nullptr;
		resistanceRolls.clear();
		resistantUnitIds.clear();
	});
	resistanceRolls.clear();
	resistantUnitIds.clear();
	clearPandemoniumDebuffs();
	activeResistanceServer = server;
	activeResistanceRng = server ? server->getRNG() : nullptr;

	const bool newHorizonsPhysicalPoison = mode == Mode::HERO && getHeroCaster()
		&& newHorizonsMagic::physicalPoisonEnabled(battle()->getBattle()->getMagicRules(), owner->getId());
	const bool newHorizonsRegeneration = newHorizonsRegenerationEffects::isSpell(owner,
		battle()->getBattle()->getMagicRules());
	const bool newHorizonsHydrasVitality = owner->getJsonKey() == NEW_HORIZONS_HYDRAS_VITALITY_SPELL;
	const bool newHorizonsLifeDrain = isNewHorizonsLifeDrainSpell(owner,
		battle()->getBattle()->getMagicRules());
	const bool newHorizonsSoulChain = isNewHorizonsSoulChainSpell(owner,
		battle()->getBattle()->getMagicRules());
	if(isNewHorizonsStormOfDaggers()
		&& (!setStormOfDaggersTargetCount(static_cast<int32_t>(target.size()))
			|| !canBeCastAt(target)))
		return;
	if((newHorizonsSoulChain || isNewHorizonsCure()) && !canBeCastAt(target))
		return;
	if((newHorizonsRegeneration || newHorizonsHydrasVitality
		|| newHorizonsPhysicalPoison || newHorizonsLifeDrain)
		&& !canBeCastAt(target))
		return;

	BattleSpellCast sc;

	int spellCost = 0;
	int32_t knightlySequenceSpellCostReduction = 0;

	sc.side = casterSide;
	sc.spellID = getSpellId();
	sc.battleID = battle()->getBattle()->getBattleID();
	sc.tile = target.at(0).hexValue;

	sc.castByHero = mode == Mode::HERO;
	if (mode != Mode::HERO)
		sc.casterStack = caster->getCasterUnitId();
	sc.manaGained = 0;
	sc.extendedSpell = sc.castByHero
		&& newHorizonsSpellcraft::extendAvailable(*battle()->getBattle(), casterSide, *owner, getEffectLevel());

	sc.activeCast = false;
	sc.strongWyvernPoison = newHorizonsSpecialtyProcs::isStrongWyvernPoisonCast(*this);
	sc.temporalFieldCast = isMassSlow();
	affectedUnits.clear();

	const CGHeroInstance * otherHero = nullptr;
	{
		//check it there is opponent hero
		const BattleSide otherSide = battle()->otherSide(casterSide);

		const auto visibleSide = battle()->battleGetMySide();
		if((visibleSide == BattleSide::ALL_KNOWING || visibleSide == otherSide)
			&& battle()->battleHasHero(otherSide))
			otherHero = battle()->battleGetFightingHero(otherSide);
	}

	//calculate spell cost
	if(mode == Mode::HERO)
	{
		const auto * casterHero = dynamic_cast<const CGHeroInstance *>(caster);
		if(casterHero)
		{
			const auto allowance = battle()->battleGetSpellActionAllowance(casterSide, owner->getId());
			if(allowance && allowance->allowance == HeroActionAllowanceState::AllowanceKind::SPELL
				&& allowance->source == HeroActionAllowanceState::GrantSource::DIVINE_MANDATE)
				knightlySequenceSpellCostReduction =
					newHorizonsDivineMandate::knightlySequenceSpellCostReduction(casterHero);
		}
		spellCost = getTargetAwareManaCost(target);

		if(nullptr != otherHero) //handle mana channel
		{
			int manaChannel = 0;
			for(const auto * stack : battle()->battleGetAllStacks(true)) //TODO: shouldn't bonus system handle it somehow?
			{
				if(stack->unitOwner() == otherHero->tempOwner && stack->alive())
					vstd::amax(manaChannel, stack->valOfBonuses(BonusType::MANA_CHANNELING));
			}
			sc.manaGained = (manaChannel * spellCost) / 100;
		}
		sc.activeCast = true;
	}
	else if(mode == Mode::CREATURE_ACTIVE || mode == Mode::ENCHANTER)
	{
		spellCost = 1;
		sc.activeCast = true;
	}
	// Publish the exact resolved hero cost with the accepted-cast packet. This
	// includes all cost modifiers and is independent of later mana refunds.
	sc.automaticHeroCast = getAutomaticHeroCast();
	sc.paidHeroManaCost = mode == Mode::HERO && sc.activeCast ? spellCost : 0;

	// Capture eligibility before the accepted BattleSpellCast packet consumes
	// the selected action allowance and Order-to-Spell readiness. Hypothetical
	// spell evaluation uses castEval and never enters this authoritative path.
	const auto * casterHero = mode == Mode::HERO ? dynamic_cast<const CGHeroInstance *>(caster) : nullptr;
	const auto * battleInfo = battle()->getBattle();
	const int32_t battleRound = battleInfo->getRound();
	const bool validHeroSide = casterSide == BattleSide::ATTACKER || casterSide == BattleSide::DEFENDER;
	// Capture this before beforeCast can turn a successful Magic Mirror redirect
	// into Mode::MAGIC_MIRROR. The reflected effect is not a second enemy hero cast.
	const bool originalHeroCast = sc.activeCast && sc.castByHero && casterHero && validHeroSide;
	const bool heroLuckOrigin = originalHeroCast && casterHero == battleInfo->getSideHero(casterSide);
	if(heroLuckOrigin && heroLuck)
	{
		const auto & rules = battleInfo->getMagicRules();
		const bool hasRefund = spellCost > 0
			&& static_cast<int64_t>(spellCost) * newHorizonsHeroLuck::manaRefundPercent(rules) / 100 > 0;
		if(hasRefund && newHorizonsHeroLuck::hasErraticMana(casterHero)
			&& heroLuck->triggered(newHorizonsHeroLuck::chanceScalePercent(rules, newHorizonsHeroLuck::Proc::ErraticMana)))
			heroLuck->mark(newHorizonsHeroLuck::Proc::ErraticMana);
		if(heroLuckDamageEligible(*owner, rules)
			&& newHorizonsHeroLuck::hasDruidicLuck(casterHero)
			&& heroLuck->triggered(newHorizonsHeroLuck::chanceScalePercent(rules, newHorizonsHeroLuck::Proc::DruidicLuck)))
			heroLuck->mark(newHorizonsHeroLuck::Proc::DruidicLuck);
		// Concentration's per-recipient mechanics and internal mirror handling
		// inherit this same resolved outcome, never another Luck draw.
		if(eventSnapshot)
			eventSnapshot->setHeroLuck(*heroLuck);
	}
	sc.heroLuck = heroLuckOrigin ? heroLuck : std::nullopt;
	if(originalHeroCast && casterHero == battleInfo->getSideHero(casterSide))
		sc.crossSchoolFormula = newHorizonsCrossSchoolFormula::acceptedReceipt(*battleInfo, casterSide, getSpellId());
	const BattleSide originalCasterSide = casterSide;
	SpellResponseState spellResponseAfterCast;
	bool consumeSpellResponse = false;
	if(originalHeroCast && battleRound >= 0 && hasCounterpressurePerk(casterHero))
	{
		spellResponseAfterCast = battleInfo->getSpellResponseState(casterSide);
		consumeSpellResponse = spellResponseAfterCast.consumeAt(battleRound);
	}
	const uint8_t divineMandatePairsBeforeSpell = mode == Mode::HERO && casterHero && validHeroSide
		? battle()->battleGetDivineMandateStatus(casterSide).completedPairs : 0;
	std::vector<uint32_t> sharedPurposeFirstRecipients;
	if(mode == Mode::HERO && !getAutomaticHeroCast().automatic() && validHeroSide && battleRound >= 0
		&& heroCommands::supportedByRules(battleInfo->getHeroCommandRules(), HeroCommand::CHARGE))
	{
		const auto & allowances = battleInfo->getHeroActionAllowances(casterSide);
		if(allowances.currentRound == battleRound)
		{
			const auto selection = battle()->battleGetSpellActionAllowance(casterSide, owner->getId());
			if(selection && selection->source == HeroActionAllowanceState::GrantSource::DIVINE_MANDATE
				&& newHorizonsDivineMandate::hasSharedPurposePerk(casterHero))
			{
				const auto grant = std::find_if(allowances.grants.begin(), allowances.grants.end(),
					[&selection](const auto & item) { return item.id == selection->grantId; });
				if(grant != allowances.grants.end())
					sharedPurposeFirstRecipients = grant->divineMandateRecipients;
			}
		}
	}


	std::vector<CompoundMirrorEffect> compoundMirrorEffects;
	registerOverwhelmingFormulaCast(server);
	beforeCast(server, sc, *server->getRNG(), target, &compoundMirrorEffects);


	BattleLogMessage castDescription;
	castDescription.battleID = battle()->getBattle()->getBattleID();

	// A silent spell's effect logs its own outcome, so the stock "X casts Y" line is left out.
	if(!owner->isSilentCast())
		switch (mode)
		{
		case Mode::CREATURE_ACTIVE:
		case Mode::ENCHANTER:
		case Mode::HERO:
		case Mode::PASSIVE:
		case Mode::MAGIC_MIRROR:
			{
				MetaString line;
				caster->getCastDescription(owner, affectedUnits, line);
				if(!line.empty())
					castDescription.lines.push_back(line);
			}
			break;

		default:
			break;
		}

	const auto acceptedSpellId = owner->getId();
	const auto effectSpellId = newHorizonsMagic::spellVariantBase(
		battle()->getBattle()->getMagicRules(), acceptedSpellId);
	// Magic Mirror resolves from the reflecting side, although caster still identifies
	// the original spell caster; use the effective side for application provenance.
	const auto effectCasterOwner = battle()->sideToPlayer(effectiveCasterSide());
	EffectPacketRecorder effectRecorder(*server, *battle(), *this, effectCasterOwner,
		acceptedSpellId, effectSpellId,
		originalHeroCast && battleRound >= 0
			&& (hasCounterpressurePerk(battleInfo->getSideHero(battle()->otherSide(originalCasterSide)))), true,
		newHorizonsMetamagic::prepareOverflow(*this, target, effectsToApply, originalHeroCast));
	doRemoveEffects(&effectRecorder, affectedUnits, std::bind(&BattleSpellMechanics::counteringSelector, this, _1));

	// Wrath captures every conductor in route order, including blocked hops,
	// while affectedUnits remains limited to actual recipients for effect cleanup.
	if(!newHorizonsNaturesWrath::enabled(*this))
		for(auto & unit : affectedUnits)
			sc.affectedCres.push_back(unit->unitId());

	if(!castDescription.lines.empty())
		server->apply(castDescription);

	// BattleSpellCast closes a Double Cast offer; keep its first-spell provenance for completion.
	const auto doubleCastBefore = originalHeroCast
		? std::optional(battleInfo->getMetamagicDoubleCastState(originalCasterSide)) : std::nullopt;
	server->apply(sc);
	if(consumeSpellResponse)
	{
		SetSpellResponseState consumedResponse;
		consumedResponse.battleID = sc.battleID;
		consumedResponse.side = originalCasterSide;
		consumedResponse.state = spellResponseAfterCast;
		server->apply(consumedResponse);
	}
	if(mode == Mode::HERO && knightlySequenceSpellCostReduction > 0)
	{
		BattleLogMessage knightlySequenceDescription;
		knightlySequenceDescription.battleID = battle()->getBattle()->getBattleID();
		MetaString line;
		line.appendTextID(caster->getCasterNameTextID());
		line.appendRawString(" uses Knightly Sequence on ");
		line.appendTextID(owner->getNameTextID());
		line.appendRawString(" through Divine Mandate.");
		line.appendRawString(" Cost reduction: up to 2 Mana (minimum 1); paid ");
		line.appendNumber(sc.paidHeroManaCost);
		line.appendRawString(" Mana).");
		knightlySequenceDescription.lines.push_back(std::move(line));
		server->apply(knightlySequenceDescription);
	}
	if(mode == Mode::HERO && getConsecratedCastingBonusPercent() > 0)
	{
		BattleLogMessage consecratedDescription;
		consecratedDescription.battleID = battle()->getBattle()->getBattleID();
		MetaString line;
		line.appendTextID(caster->getCasterNameTextID());
		line.appendRawString(" casts ");
		line.appendTextID(owner->getNameTextID());
		line.appendRawString(" through Divine Mandate: Consecrated Casting adds +");
		line.appendNumber(getConsecratedCastingBonusPercent());
		line.appendRawString("% to its Spell Power-derived components.");
		consecratedDescription.lines.push_back(std::move(line));
		server->apply(consecratedDescription);
	}


	{
		applyCureCleanse(&effectRecorder, target, false);
		for(auto & p : effectsToApply)
			p.first->apply(&effectRecorder, this, p.second);
		const auto previousMode = mode;
		const auto restoreMode = vstd::makeScopeGuard([&]()
		{
			mode = previousMode;
			effectRecorder.setCasterOwner(battle()->sideToPlayer(effectiveCasterSide()));
		});
		for(const auto & part : compoundMirrorEffects)
		{
			mode = part.sourceMode;
			effectRecorder.setCasterOwner(battle()->sideToPlayer(effectiveCasterSide()));
			for(const auto & effect : part.effects)
				effect.first->apply(&effectRecorder, this, effect.second);
		}
	}
	if(newHorizonsRegeneration)
		newHorizonsRegenerationEffects::applyRateSnapshot(&effectRecorder, battle(), affectedUnits, newHorizonsRegenerationEffects::rate(*this),
			newHorizonsMagic::spellVariantBase(battle()->getBattle()->getMagicRules(), owner->getId()), getMetamagicCastProfile());
	effectRecorder.publishResolvedHeroEffects(originalHeroCast ? std::optional(originalCasterSide) : std::nullopt);
	evaluatedHeroRecipients = effectRecorder.resolvedSpellRecipientIds();
	evaluatedHeroInjuries = effectRecorder.heroInjuries();
	evaluatedOverflow = effectRecorder.overflowReceipt();
	const auto metamagicReceipt = effectRecorder.completeMetamagic();
	if(originalHeroCast && owner->isNegative())
		spendFirstHostileSpell(*server, *battle(), affectedUnits, caster->getCasterOwner());
	spellRedemption.complete(*battle(), *server);
	if(originalHeroCast && caster->getHeroCaster())
		slowHurtEnemies(*server, *battle(), affectedUnits, *caster->getHeroCaster(), *owner);
	if(originalHeroCast && !target.empty())
		newHorizonsMetamagic::breakMatter(*server, *battle(), *this, spellRangeInHexes(target.front().hexValue));
	// BattleSpellCast spends the typed grant before effects resolve. Publish the
	// benefit after restoration/cleansing so a valid restored corpse can receive it.
	if(!sharedPurposeFirstRecipients.empty())
	{
		const auto recipients = newHorizonsDivineMandate::sharedPurposeFriendlyRecipients(
			*battle(), originalCasterSide, sc.affectedCres);
		std::vector<uint32_t> overlap;
		std::set_intersection(sharedPurposeFirstRecipients.begin(), sharedPurposeFirstRecipients.end(),
			recipients.begin(), recipients.end(), std::back_inserter(overlap));
		SetStackEffect purpose;
		purpose.battleID = sc.battleID;
		for(const auto id : overlap)
			if(const auto * unit = battle()->battleGetUnitByID(id);
				unit && !unit->hasBonus(CSelector(newHorizonsDivineMandate::isSharedPurposeMoraleBonus)))
				purpose.toAdd.emplace_back(id, std::vector<Bonus>{newHorizonsDivineMandate::sharedPurposeMoraleBonus()});
		if(!purpose.toAdd.empty())
			server->apply(purpose);
	}
	else if((mode == Mode::HERO || mode == Mode::MAGIC_MIRROR)
		&& (owner->getJsonKey() == NEW_HORIZONS_SUMMON_TROLLS_SPELL
			|| owner->getJsonKey() == NEW_HORIZONS_VERDANT_PRISON_SPELL))
	{
		const auto addedUnits = effectRecorder.addedUnits();
		BattleLogMessage summonDescription;
		summonDescription.battleID = battle()->getBattle()->getBattleID();
		MetaString line;
		bool wroteSummon = false;
		const bool verdantPrison = owner->getJsonKey() == NEW_HORIZONS_VERDANT_PRISON_SPELL;
		int32_t verdantStackCount = 0;
		int32_t verdantCreatureCount = 0;
		int64_t verdantAggregateHealth = 0;
		std::optional<CreatureID> verdantCreature;
		for(const auto & added : addedUnits)
		{
			if(!added.natureSummoned)
				continue;
			if(verdantPrison)
			{
				verdantCreature = added.creature;
				++verdantStackCount;
				verdantCreatureCount += added.count;
				verdantAggregateHealth += added.availableHealth;
				continue;
			}
			if(!wroteSummon)
			{
				line.appendTextID(caster->getCasterNameTextID());
				line.appendRawString(" summons ");
			}
			else
				line.appendRawString("; ");
			line.appendNumber(added.count);
			line.appendRawString(" ");
			line.appendName(added.creature, added.count);
			line.appendRawString(" with ");
			line.appendNumber(added.availableHealth);
			line.appendRawString(" aggregate HP as a temporary Nature summon");
			wroteSummon = true;
		}
		if(verdantStackCount > 0)
		{
			line.appendTextID(caster->getCasterNameTextID());
			line.appendRawString(" summons ");
			line.appendNumber(verdantCreatureCount);
			line.appendRawString(" ");
			line.appendName(*verdantCreature, verdantCreatureCount);
			line.appendRawString(" across ");
			line.appendNumber(verdantStackCount);
			line.appendRawString(verdantStackCount == 1 ? " stack with " : " stacks with ");
			line.appendNumber(static_cast<int32_t>(verdantAggregateHealth));
			line.appendRawString(" aggregate HP as temporary Nature summons");
			wroteSummon = true;
		}
		if(wroteSummon)
		{
			line.appendRawString(".");
			summonDescription.lines.push_back(std::move(line));
			server->apply(summonDescription);
		}
	}

	if(sc.activeCast)
	{
		const int32_t normalBeforePayment = originalHeroCast ? casterHero->getNormalSpellPoints() : 0;
		const int32_t bufferBeforePayment = originalHeroCast ? casterHero->getBufferSpellPoints() : 0;
		const int32_t temporaryBeforePayment = originalHeroCast
			? battleInfo->getTemporaryBufferRemaining(originalCasterSide) : 0;
		caster->spendMana(server, spellCost);
		newHorizonsMetamagic::ManaPayment actualPayment;
		newHorizonsMetamagic::ManaPayment alreadyRefunded;
		if(originalHeroCast)
		{
			const auto temporarySpent = temporaryBeforePayment - battleInfo->getTemporaryBufferRemaining(originalCasterSide);
			actualPayment = {normalBeforePayment - casterHero->getNormalSpellPoints(),
				bufferBeforePayment - casterHero->getBufferSpellPoints() - temporarySpent, temporarySpent};
			if(actualPayment.normal < 0 || actualPayment.permanentBuffer < 0 || actualPayment.temporaryBuffer < 0
				|| actualPayment.total() != spellCost)
				throw std::runtime_error("Hero spell charge has invalid Spell Point provenance");
		}
		if(heroLuckOrigin && heroLuck && heroLuck->has(newHorizonsHeroLuck::Proc::ErraticMana))
		{
			// Effects may alter pools before payment; capture only the real charge,
			// then refund it before any unrelated recovery runs below.
			const auto refund = newHorizonsHeroes::SpellPointState::refundForSpent(actualPayment.normal,
				actualPayment.permanentBuffer, actualPayment.temporaryBuffer,
				newHorizonsHeroLuck::manaRefundPercent(battleInfo->getMagicRules()));
			if(refund.normal != 0 || refund.permanentBuffer != 0 || refund.temporaryBuffer != 0)
			{
				SetMana restored;
				restored.hid = casterHero->id;
				restored.setOperation(SetMana::Operation::REFUND_HERO_LUCK,
					refund.normal, refund.permanentBuffer, refund.temporaryBuffer);
				server->apply(restored);
				alreadyRefunded = {refund.normal, refund.permanentBuffer, refund.temporaryBuffer};
			}
		}
		if(originalHeroCast)
		{
			const bool soleTarget = target.size() == 1 && target.front().unitValue
				&& newHorizonsMetamagic::singleTargetSpell(*this)
				&& newHorizonsMetamagic::singleRecipientEffectPayload(*this) == true;
			const bool fullyResisted = soleTarget && sc.resistedCres.size() == 1 && sc.affectedCres.empty()
				&& sc.resistedCres.contains(target.front().unitValue->unitId())
				&& effectRecorder.resolvedSpellRecipientIds().empty();
			newHorizonsMetamagic::refundCast(*server, *battle(), *this, metamagicReceipt,
				actualPayment, alreadyRefunded, soleTarget ? target.front().unitValue : nullptr, fullyResisted);
		}
		const auto divineMandatePairsAfterSpell = mode == Mode::HERO && casterHero && validHeroSide
			? battle()->battleGetDivineMandateStatus(casterSide).completedPairs : divineMandatePairsBeforeSpell;
		const auto chaplainReserve = getAutomaticHeroCast().kind == AutomaticHeroCastKind::DIVINE_MANDATE
			? newHorizonsPassiveDivineMandate::manaRecovery(
				newHorizonsPassiveDivineMandate::capturePolicy(casterHero))
			: newHorizonsDivineMandate::chaplainReserveRecovery(
				casterHero, divineMandatePairsBeforeSpell, divineMandatePairsAfterSpell);
		if(chaplainReserve > 0)
		{
			const auto normalBeforeRecovery = casterHero->getNormalSpellPoints();
			casterHero->spendMana(server, -chaplainReserve);
			const auto actualRecovery = std::max<int32_t>(0,
				casterHero->getNormalSpellPoints() - normalBeforeRecovery);
			if(actualRecovery > 0)
			{
				BattleLogMessage reserveDescription;
				reserveDescription.battleID = battle()->getBattle()->getBattleID();
				MetaString line = MetaString::createFromTextID(casterHero->getNameTextID());
				line.appendRawString(" recovers ");
				line.appendNumber(actualRecovery);
				line.appendRawString(" Mana from Chaplain's Reserve.");
				reserveDescription.lines.push_back(std::move(line));
				server->apply(reserveDescription);
			}
		}


		if(sc.manaGained > 0)
		{
			assert(otherHero);
			otherHero->spendMana(server, -sc.manaGained);
		}
		if(originalHeroCast)
			newHorizonsMindtap::apply(*server, *battle(), originalCasterSide, getSpellId(), sc.paidHeroManaCost);
	}

	if(originalHeroCast && battleRound >= 0)
	{
		const auto victimSide = battle()->otherSide(originalCasterSide);
		if(hasCounterpressureEffect(effectRecorder, victimSide))
		{
			const auto * recipientHero = battleInfo->getSideHero(victimSide);
			if(hasCounterpressurePerk(recipientHero))
			{
				auto armed = battleInfo->getSpellResponseState(victimSide);
				const auto previous = armed;
				armed.armAt(battleRound);
				if(armed != previous)
				{
					SetSpellResponseState response;
					response.battleID = sc.battleID;
					response.side = victimSide;
					response.state = armed;
					server->apply(response);
				}
			}
		}
	}

	if(originalHeroCast && !getAutomaticHeroCast().automatic()
		&& casterHero == battleInfo->getSideHero(originalCasterSide))
		newHorizonsElementalAttunement::publishCompletedHeroCast(*server, *battle(), originalCasterSide, sc.spellID);
	if(doubleCastBefore)
		metamagicDoubleCast::applyCompletionEffects(*server, *battle(), originalCasterSide, *doubleCastBefore,
			sc.spellID, sc.affectedCres);

	// send empty event to client
	// temporary(?) workaround to force animations to trigger
	StacksInjured fakeEvent;
	fakeEvent.battleID = battle()->getBattle()->getBattleID();
	server->apply(fakeEvent);
}

BattleSide BattleSpellMechanics::effectiveCasterSide() const
{
	return mode == Mode::MAGIC_MIRROR ? battle()->otherSide(casterSide) : casterSide;
}

void BattleSpellMechanics::beforeCast(ServerCallback * server, BattleSpellCast & sc, vstd::RNG & rng, const Target & target,
	std::vector<CompoundMirrorEffect> * compoundMirrorEffects)
{
	const bool forceLance = owner->getJsonKey() == newHorizonsSorcerySpells::FORCE_LANCE;
	const bool realityWarp = owner->getJsonKey() == newHorizonsRealityWarp::SPELL_KEY
		&& usesNewHorizonsMagicV3();
	// Countering cleanup and the first damage event may remove a later stack's
	// debuff source. Capture every count before either can change the battlefield.
	if(newHorizonsPandemonium::enabled(*this))
		capturePandemoniumDebuffs();
	affectedUnits.clear();
	const bool newHorizonsMassRegeneration = newHorizonsRegenerationEffects::isMassSpell(owner,
		battle()->getBattle()->getMagicRules());
	const bool newHorizonsSoulChain = isNewHorizonsSoulChainSpell(owner,
		battle()->getBattle()->getMagicRules());

	Target spellTarget = transformSpellTarget(target);
	const bool naturesWrath = newHorizonsNaturesWrath::enabled(*this);
	// Unlike generic negative spells, this mixed current rolls only for hostile
	// members of its already captured route. Routing itself never queries RNG.
	if(naturesWrath)
		effectsToApply = effects->prepare(this, target, spellTarget);
	const auto wrathConductors = naturesWrath ? collectTargets() : battle::Units{};
	if(naturesWrath)
		for(const auto * unit : wrathConductors)
			sc.affectedCres.push_back(unit->unitId());

	std::vector <const battle::Unit *> resisted;

	// Keep the original eager draw order for every battlefield unit. Consumers
	// resolve this cached result lazily when they know the unit is an actual,
	// eligible recipient (including chain routing and scripted collateral).
	if(!forceLance)
		prepareResistanceRolls(rng, target, spellTarget, naturesWrath, realityWarp, wrathConductors);

	if(!forceLance && compoundMirrorEffects
		&& usesCompoundMirror()
		&& prepareCompoundMirror(server, sc, rng, target, *compoundMirrorEffects))
		return;

	auto filterResisted = [this, forceLance](const battle::Unit * unit) -> bool
	{
		return !forceLance && wouldResist(unit);
	};

	auto filterUnit = [&](const battle::Unit * unit)
	{
		if(filterResisted(unit))
			resisted.push_back(unit);
		else
			affectedUnits.push_back(unit);
	};

	if (!target.empty() && !realityWarp && !forceLance)
	{
		const battle::Unit * targetedUnit = battle()->battleGetUnitByPos(target.front().hexValue, true);
		if (isReflected(server, targetedUnit, rng)) {
			reflect(server, sc, rng, targetedUnit);
			return;
			}
	}

	//prepare targets
	if(!naturesWrath)
		effectsToApply = effects->prepare(this, target, spellTarget);
	if(newHorizonsMassRegeneration)
		newHorizonsRegenerationEffects::filterMassTargets(effectsToApply);


	auto unitTargets = collectTargets();

	//process them
	for(const auto * unit : unitTargets)
	{
		filterUnit(unit);
	}

	//and update targets
	for(auto & p : effectsToApply)
	{
		if(naturesWrath)
		{
			for(auto & destination : p.second)
				if(destination.unitValue && vstd::contains(resisted, destination.unitValue))
					destination = Destination(destination.hexValue);
			continue;
		}
		vstd::erase_if(p.second, [&](const Destination & d)
		{
			if(!d.unitValue)
				return false;
			return vstd::contains(resisted, d.unitValue);
		});
	}
	// Soul Chain is an ordered relationship, not a generic area effect. If the
	// primary resists, discard the entire effect so a remaining secondary can
	// never slide into the primary slot. Resisted secondaries are simply omitted.
	if(newHorizonsSoulChain && !target.empty() && target.front().unitValue
		&& vstd::contains(resisted, target.front().unitValue))
		effectsToApply.clear();
	// An exchange is indivisible: resistance must never leave a one-endpoint
	// effect that accidentally mutates only half of the relationship.
	if(realityWarp && !resisted.empty())
		effectsToApply.clear();

	for(const auto * unit : resisted)
		sc.resistedCres.insert(unit->unitId());

	// Scripted secondary hits must observe these same rolls during application.
	// The cast clears this transient set after all effects have resolved.
}

void BattleSpellMechanics::castEval(ServerCallback * server, const Target & target)
{
	const auto evaluationKind = mode != Mode::HERO ? SpellEvaluationKind::OTHER
		: getAutomaticHeroCast().automatic() ? SpellEvaluationKind::AUTOMATIC_HERO : SpellEvaluationKind::MANUAL_HERO;
	const uint64_t evaluationToken = server ? server->beginSpellEvaluation(evaluationKind, casterSide, getSpellId()) : 0;
	bool evaluationCompleted = false;
	const auto closeEvaluation = vstd::makeScopeGuard([&]()
	{
		if(server) server->endSpellEvaluation(evaluationToken, evaluationCompleted);
	});
	evaluatedHeroRecipients.clear();
	evaluatedHeroInjuries.clear();
	evaluatedOverflow.reset();
	spellCasualtyQuotas.clear();
	spellRedemption = battle::RedemptionEvent{};
	vinesProjectionReceipt.reset();
	lifeDrainReceipt.reset();
	if(delegateConcentratedProjection(server, target, evaluationToken))
	{
		evaluationCompleted = true;
		return;
	}
	clearPandemoniumDebuffs();
	const auto clearPandemoniumSnapshot = vstd::makeScopeGuard([this]()
	{
		clearPandemoniumDebuffs();
	});
	// Evaluation may prepare the same scripted effects as a real cast, but it
	// must never spend an authoritative adverse-roll allowance or advance the
	// combat RNG through wouldResist.
	auto * previousResistanceServer = activeResistanceServer;
	auto * previousResistanceRng = activeResistanceRng;
	const auto restoreResistanceContext = vstd::makeScopeGuard([this, previousResistanceServer, previousResistanceRng]()
	{
		activeResistanceServer = previousResistanceServer;
		activeResistanceRng = previousResistanceRng;
	});
	activeResistanceServer = nullptr;
	activeResistanceRng = nullptr;

	const bool newHorizonsRegeneration = newHorizonsRegenerationEffects::isSpell(owner,
		battle()->getBattle()->getMagicRules());
	const bool newHorizonsMassRegeneration = newHorizonsRegenerationEffects::isMassSpell(owner,
		battle()->getBattle()->getMagicRules());
	affectedUnits.clear();
	//TODO: evaluate caster updates (mana usage etc.)
	//TODO: evaluate random values
	if(isNewHorizonsStormOfDaggers()
		&& (!setStormOfDaggersTargetCount(static_cast<int32_t>(target.size()))
			|| !canBeCastAt(target)))
		return;
	if(owner->getJsonKey() == newHorizonsRealityWarp::SPELL_KEY && !canBeCastAt(target))
		return;
	const bool completedHeroProjection = server && mode == Mode::HERO
		&& (casterSide == BattleSide::ATTACKER || casterSide == BattleSide::DEFENDER)
		&& getHeroCaster() && canBeCastAt(target);
	const int32_t evaluationCost = evaluationKind == SpellEvaluationKind::MANUAL_HERO ? getTargetAwareManaCost(target) : 0;
	if(server) server->admitSpellEvaluation(evaluationToken, evaluationCost,
		completedHeroProjection || evaluationKind == SpellEvaluationKind::OTHER);
	const auto * projectedHeroCaster = completedHeroProjection ? getHeroCaster() : nullptr;
	const auto projectedCasterSide = casterSide;
	const auto projectedBattleInfo = battle()->getBattle();
	const int32_t projectedRound = projectedBattleInfo->getRound();
	const bool projectedOriginalHeroCast = completedHeroProjection && projectedRound >= 0;
	SpellResponseState projectedResponseAfterCast;
	bool consumeProjectedResponse = false;
	if(projectedOriginalHeroCast && hasCounterpressurePerk(projectedHeroCaster))
	{
		projectedResponseAfterCast = projectedBattleInfo->getSpellResponseState(projectedCasterSide);
		consumeProjectedResponse = projectedResponseAfterCast.consumeAt(projectedRound);
	}
	if(completedHeroProjection)
	{
		server->recordCompletedWisdomSpellCast(projectedCasterSide, getSpellId(), projectedRound, getAutomaticHeroCast().automatic());
		registerOverwhelmingFormulaCast(server);
		if(projectedHeroCaster == projectedBattleInfo->getSideHero(projectedCasterSide))
			if(const auto receipt = newHorizonsCrossSchoolFormula::acceptedReceipt(*projectedBattleInfo, projectedCasterSide, getSpellId()))
				server->recordCrossSchoolFormulaCast(projectedCasterSide, *receipt);
	}
	auto preparedReceipt = prepareProjectedEffects(target, completedHeroProjection);
	if(newHorizonsMassRegeneration)
		newHorizonsRegenerationEffects::filterMassTargets(effectsToApply);

	if(completedHeroProjection
		&& newHorizonsSpellcraft::extendAvailable(*projectedBattleInfo, projectedCasterSide, *owner, getEffectLevel()))
		server->recordExtendSpellCast(projectedCasterSide);
	if(overflowProjectionOutcome == newHorizonsMetamagic::OverflowProjectionOutcome::PrimaryResisted
		&& newHorizonsMetamagic::overflowSupport(*this, target, true) == newHorizonsMetamagic::OverflowSupport::Supported)
		effectsToApply.clear();
	auto unitTargets = collectTargets();

	auto selector = std::bind(&BattleSpellMechanics::counteringSelector, this, _1);

	std::copy(std::begin(unitTargets), std::end(unitTargets), std::back_inserter(affectedUnits));

	std::optional<EffectPacketRecorder> effectRecorder;
	ServerCallback * effectServer = server;
	if(server)
	{
		const auto acceptedSpellId = owner->getId();
		const auto effectSpellId = newHorizonsMagic::spellVariantBase(
			battle()->getBattle()->getMagicRules(), acceptedSpellId);
		// Keep hypothetical/reflected casts aligned with the live effective source.
		const auto effectCasterOwner = battle()->sideToPlayer(effectiveCasterSide());
		effectRecorder.emplace(*server, *battle(), *this, effectCasterOwner,
			acceptedSpellId, effectSpellId,
			projectedOriginalHeroCast
				&& (hasCounterpressurePerk(projectedBattleInfo->getSideHero(battle()->otherSide(projectedCasterSide)))), false,
			newHorizonsMetamagic::prepareOverflow(*this, target, effectsToApply, completedHeroProjection), overflowProjectionOutcome);
		effectServer = &*effectRecorder;
	}

	doRemoveEffects(effectServer, affectedUnits, selector);
	applyCureCleanse(effectServer, target, true);

	for(auto & p : effectsToApply)
		p.first->apply(effectServer, this, p.second);

	if(newHorizonsRegeneration && mode == Mode::HERO && getHeroCaster())
		newHorizonsRegenerationEffects::applyRateSnapshot(effectServer, battle(), affectedUnits, newHorizonsRegenerationEffects::rate(*this),
			newHorizonsMagic::spellVariantBase(battle()->getBattle()->getMagicRules(), owner->getId()), getMetamagicCastProfile());

	if(effectRecorder)
	{
		evaluatedHeroRecipients = effectRecorder->resolvedSpellRecipientIds();
		evaluatedHeroInjuries = effectRecorder->heroInjuries();
	}
	if(completedHeroProjection && !target.empty())
		newHorizonsMetamagic::breakMatter(*effectServer, *battle(), *this, spellRangeInHexes(target.front().hexValue));
	if(completedHeroProjection)
		completeHeroProjection(*this, *server,
			{*projectedBattleInfo, projectedCasterSide, projectedRound, projectedOriginalHeroCast,
				consumeProjectedResponse, projectedResponseAfterCast}, effectRecorder ? &*effectRecorder : nullptr);
	else if(effectRecorder)
		effectRecorder->publishDelayedHeroDamage();
	if(projectedOriginalHeroCast && !getAutomaticHeroCast().automatic())
		newHorizonsMindtap::apply(*server, *battle(), projectedCasterSide, getSpellId(), evaluationCost);
	if(effectRecorder) evaluatedOverflow = effectRecorder->overflowReceipt();
	if(server) spellRedemption.complete(*battle(), *server);
	// Application can load additional Lua dependencies: certify again only once
	// every effect and completed-cast reaction has returned successfully.
	if(preparedReceipt.vines && newHorizonsVengefulVines::supportsProjection(*this, effectsToApply))
		vinesProjectionReceipt = std::move(preparedReceipt.vines);
	if(preparedReceipt.lifeDrain && newHorizonsLifeDrain::supportsProjection(*this, effectsToApply))
		lifeDrainReceipt = std::move(preparedReceipt.lifeDrain);
	evaluationCompleted = true;
}

void BattleSpellMechanics::doRemoveEffects(ServerCallback * server, const battle::Units & targets, const CSelector & selector)
{
	SetStackEffect sse;
	sse.battleID = battle()->getBattle()->getBattleID();

	for(const auto * unit : targets)
	{
		std::vector<Bonus> buffer;
		auto bl = unit->getBonuses(selector);

		for(const auto & item : *bl)
			buffer.emplace_back(*item);

		if(!buffer.empty())
			sse.toRemove.emplace_back(unit->unitId(), buffer);
	}

	if(!sse.toRemove.empty())
		server->apply(sse);
}

bool BattleSpellMechanics::counteringSelector(const Bonus * bonus) const
{
	// Cure resolves one physical affliction separately. Do not also
	// apply the old spell-counter table (notably Stone Gaze) before effects run.
	if(isNewHorizonsCure())
		return false;

	if(bonus->source != BonusSource::SPELL_EFFECT)
		return false;

	if(newHorizonsHeroes::countersGenieLuck(*bonus, newHorizonsMagic::spellVariantBase(
		battle()->getBattle()->getMagicRules(), getSpellId())))
		return true;

	for(const SpellID & id : owner->counteredSpells)
	{
		if(bonus->sid.as<SpellID>() == id)
			return true;
	}

	return false;
}

BattleHexArray BattleSpellMechanics::spellRangeInHexes(const BattleHex & centralHex) const
{
	using namespace SRSLPraserHelpers;

	BattleHexArray ret;
	const auto rng = newHorizonsMetamagic::widenedRings(*this, owner->getLevelInfo(getRangeLevel()).range);

	for(auto & elem : rng)
	{
		std::set<ui16> curLayer = getInRange(centralHex.toInt(), elem, elem);
		//adding obtained hexes
		for(const auto & curLayer_it : curLayer)
			ret.insert(curLayer_it);
	}

	return ret;
}

Target BattleSpellMechanics::transformSpellTarget(const Target & aimPoint) const
{

	if(usesNewHorizonsEarthquake())
		return aimPoint.size() == 1 && aimPoint.front().hexValue.isValid() ? aimPoint : Target{};
	Target spellTarget;
	if(battle() && battle()->getBattle()
		&& isNewHorizonsVengefulVinesSpell(owner, battle()->getBattle()->getMagicRules()))
	{
		const auto path = newHorizonsVengefulVines::footprint(aimPoint);
		if(path.size() != 3)
			return {};

		spellTarget.reserve(path.size());
		for(const auto & hex : path)
			spellTarget.emplace_back(hex);
		return spellTarget;
	}

	if(isNewHorizonsStormOfDaggers()
		|| isNewHorizonsLifeDrainSpell(owner, battle()->getBattle()->getMagicRules())
		|| isNewHorizonsSoulChainSpell(owner, battle()->getBattle()->getMagicRules())
		|| owner->getJsonKey() == newHorizonsRealityWarp::SPELL_KEY)
	{
		spellTarget.reserve(aimPoint.size());
		for(const auto & selected : aimPoint)
		{
			const auto * unit = selected.unitValue
				? battle()->battleGetUnitByID(selected.unitValue->unitId()) : nullptr;
			if(unit)
				spellTarget.emplace_back(unit);
			else
				spellTarget.emplace_back(BattleHex::INVALID);
		}
		return spellTarget;
	}

	return transformOrdinarySpellTarget(aimPoint);
}

std::vector<AimType> BattleSpellMechanics::getTargetTypes() const
{
	if(battle() && battle()->getBattle()
		&& isNewHorizonsVengefulVinesSpell(owner, battle()->getBattle()->getMagicRules()))
		return {AimType::LOCATION, AimType::LOCATION, AimType::LOCATION};

	auto ret = BaseMechanics::getTargetTypes();

	if(!ret.empty())
	{
		effects->forEachEffect(getEffectLevel(), [&](const effects::Effect * e, bool & stop)
		{
			e->adjustTargetTypes(ret, this);
			stop = ret.empty();
		});
	}

	return ret;
}


bool BattleSpellMechanics::isSmart() const
{
	return mode != Mode::MAGIC_MIRROR && BaseMechanics::isSmart();
}

BattleHexArray BattleSpellMechanics::rangeInHexes(const BattleHex & centralHex) const
{
	if(isMassive() || !centralHex.isValid())
		return BattleHexArray();

	Target aimPoint;
	aimPoint.push_back(Destination(centralHex));

	Target spellTarget = transformSpellTarget(aimPoint);

	BattleHexArray effectRange;

	effects->forEachEffect(getEffectLevel(), [&](const effects::Effect * effect, bool & stop)
	{
		if(!effect->indirect)
		{
			effect->adjustAffectedHexes(effectRange, this, spellTarget);
		}
	});

	return effectRange;
}

Target BattleSpellMechanics::canonicalizeTarget(const Target & aim) const
{
	return transformSpellTarget(aim);
}

const Spell * BattleSpellMechanics::getSpell() const
{
	return owner;
}


}
