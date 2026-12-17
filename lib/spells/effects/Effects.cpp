/*
 * Effects.cpp, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#include "StdInc.h"
#include "../NewHorizonsMetamagicEffects.h"

#include "Effects.h"
#include "BattleForm.h"
#include "RealityWarp.h"

#include <vcmi/spells/Caster.h>

#include "../ISpellMechanics.h"
#include "../NewHorizonsMagic.h"
#include "../NewHorizonsSpellAvailability.h"

#include "../../GameLibrary.h"
#include "../../CStack.h"
#include "../../battle/CUnitState.h"
#include "../../battle/NewHorizonsConfusionControl.h"
#include "../../battle/NewHorizonsPuppetMaster.h"
#include "../../battle/NewHorizonsBulwark.h"
#include "../../json/JsonNode.h"
#include "../../mapObjects/CGHeroInstance.h"
#include "../../modding/IdentifierStorage.h"
#include "../../networkPacks/PacksForClientBattle.h"
#include "../../networkPacks/SetStackEffect.h"
#include "../../scripting/ScriptService.h"
#include "../../texts/TextIdentifier.h"


namespace spells
{
namespace effects
{

namespace
{
class NewHorizonsConfusionEffect final : public Effect
{
	bool isValidTarget(const Mechanics * mechanics, const battle::Unit * unit) const
	{
		if(!mechanics || !mechanics->battle() || !mechanics->battle()->getBattle()
			|| !newHorizonsMagic::rulesActive(mechanics->battle()->getBattle()->getMagicRules())
			|| !newHorizonsMagic::spellAllowedByBattleRoster(*mechanics->battle(), mechanics->getSpellId())
			|| !unit || !unit->alive() || !unit->isValidTarget(false) || !mechanics->isReceptive(unit))
			return false;

		const auto casterSide = mechanics->battle()->playerToSide(mechanics->getCasterColor());
		return (casterSide == BattleSide::ATTACKER || casterSide == BattleSide::DEFENDER)
			&& mechanics->battle()->battleGetActionController(unit) != mechanics->getCasterColor();
	}

public:
	void adjustAffectedHexes(BattleHexArray & hexes, const Mechanics *, const Target & spellTarget) const override
	{
		for(const auto & destination : spellTarget)
		{
			const auto hex = destination.unitValue ? destination.unitValue->getPosition() : destination.hexValue;
			if(hex.isValid())
				hexes.insert(hex);
		}
	}

	bool applicableGeneral(Problem & problem, const Mechanics * mechanics) const override
	{
		if(mechanics && mechanics->battle())
			for(const auto * unit : mechanics->battle()->battleGetAllUnits(false))
				if(isValidTarget(mechanics, unit))
					return true;
		if(mechanics)
			mechanics->adaptProblem(ESpellCastProblem::NO_APPROPRIATE_TARGET, problem);
		return false;
	}

	bool applicableTarget(Problem & problem, const Mechanics * mechanics, const Target & target) const override
	{
		if(!filterTarget(mechanics, target).empty())
			return true;
		if(mechanics)
			mechanics->adaptProblem(ESpellCastProblem::NO_APPROPRIATE_TARGET, problem);
		return false;
	}

	void apply(ServerCallback * server, const Mechanics * mechanics, const Target & target) const override
	{
		if(!server || !mechanics)
			return;
		for(const auto & destination : filterTarget(mechanics, target))
		{
			const auto * unit = destination.unitValue;
			std::vector<Bonus> berserkBonuses;
			const auto existingBerserk = unit->getBonuses(Selector::source(BonusSource::SPELL_EFFECT,
				BonusSourceID(SpellID(SpellID::BERSERK))));
			if(existingBerserk)
				for(const auto & bonus : *existingBerserk)
					if(bonus)
						berserkBonuses.emplace_back(*bonus);

			const auto * hero = mechanics->getHeroCaster();
			const bool confounder = hero && hero->hasActivePerk(
				"new-horizons:chaosMagic", "new-horizons:chaosMagic.confounder");
			auto marker = newHorizonsConfusionControl::pendingMarker(
				mechanics->getSpellId(), mechanics->getCasterColor(), confounder);
			SetStackEffect effect;
			effect.battleID = mechanics->getBattleID();
			if(!berserkBonuses.empty())
				effect.toRemove.emplace_back(unit->unitId(), std::move(berserkBonuses));
			effect.toAdd.emplace_back(unit->unitId(), std::vector<Bonus>{std::move(marker)});
			server->apply(effect);
		}
	}

	Target filterTarget(const Mechanics * mechanics, const Target & target) const override
	{
		Target filtered;
		for(const auto & destination : target)
		{
			const battle::Unit * unit = destination.unitValue;
			if(!unit && destination.hexValue.isValid() && mechanics && mechanics->battle())
				unit = mechanics->battle()->battleGetUnitByPos(destination.hexValue, true);
			if(isValidTarget(mechanics, unit))
			{
				auto resolved = destination;
				resolved.unitValue = unit;
				filtered.push_back(std::move(resolved));
				break;
			}
		}
		return filtered;
	}

	Target transformTarget(const Mechanics * mechanics, const Target & aimPoint, const Target & spellTarget) const override
	{
		return filterTarget(mechanics, spellTarget.empty() ? aimPoint : spellTarget);
	}

protected:
	void initImpl(JsonNode data) override
	{
		if(data["type"].String() != "newHorizonsConfusion")
			throw std::runtime_error("Confusion effect requires type 'newHorizonsConfusion'");
		for(const auto & [key, value] : data.Struct())
		{
			(void)value;
			if(key != "type" && key != "indirect" && key != "optional")
				throw std::runtime_error("Unknown Confusion effect parameter: " + key);
		}
	}
};

class NewHorizonsPuppetMasterEffect final : public Effect
{
	bool isValidTarget(const Mechanics * mechanics, const battle::Unit * unit) const
	{
		if(!mechanics || !mechanics->battle() || !unit || !unit->alive()
			|| !unit->isValidTarget(false) || !mechanics->isReceptive(unit))
			return false;

		const auto casterSide = mechanics->battle()->playerToSide(mechanics->getCasterColor());
		return (casterSide == BattleSide::ATTACKER || casterSide == BattleSide::DEFENDER)
			&& unit->unitSide() != casterSide
			&& !newHorizonsPuppetMaster::hasControlMarker(unit)
			&& !newHorizonsPuppetMaster::hasLucidity(unit);
	}

public:
	void adjustAffectedHexes(BattleHexArray & hexes, const Mechanics *, const Target & spellTarget) const override
	{
		for(const auto & destination : spellTarget)
		{
			const auto hex = destination.unitValue ? destination.unitValue->getPosition() : destination.hexValue;
			if(hex.isValid())
				hexes.insert(hex);
		}
	}

	bool applicableGeneral(Problem & problem, const Mechanics * mechanics) const override
	{
		if(mechanics && mechanics->battle())
			for(const auto * unit : mechanics->battle()->battleGetAllUnits(false))
				if(isValidTarget(mechanics, unit))
					return true;

		if(mechanics)
			mechanics->adaptProblem(ESpellCastProblem::NO_APPROPRIATE_TARGET, problem);
		return false;
	}

	bool applicableTarget(Problem & problem, const Mechanics * mechanics, const Target & target) const override
	{
		if(!filterTarget(mechanics, target).empty())
			return true;
		if(mechanics)
			mechanics->adaptProblem(ESpellCastProblem::NO_APPROPRIATE_TARGET, problem);
		return false;
	}

	void apply(ServerCallback * server, const Mechanics * mechanics, const Target & target) const override
	{
		if(!server || !mechanics || !mechanics->battle())
			return;
		for(const auto & destination : filterTarget(mechanics, target))
		{
			const auto * unit = destination.unitValue;
			if(!unit)
				continue;

			std::vector<Bonus> berserkBonuses;
			const auto existingBerserk = unit->getBonuses(Selector::source(BonusSource::SPELL_EFFECT,
				BonusSourceID(SpellID(SpellID::BERSERK))));
			if(existingBerserk)
			{
				berserkBonuses.reserve(existingBerserk->size());
				for(const auto & bonus : *existingBerserk)
					if(bonus)
						berserkBonuses.emplace_back(*bonus);
			}

			auto marker = newHorizonsPuppetMaster::controlMarker(
				mechanics->getSpellId(), mechanics->getCasterColor());
			SetStackEffect effect;
			effect.battleID = mechanics->getBattleID();
			if(!berserkBonuses.empty())
				effect.toRemove.emplace_back(unit->unitId(), std::move(berserkBonuses));
			effect.toAdd.emplace_back(unit->unitId(), std::vector<Bonus>{std::move(marker)});
			server->apply(effect);
		}
	}

	Target filterTarget(const Mechanics * mechanics, const Target & target) const override
	{
		Target filtered;
		for(const auto & destination : target)
		{
			const battle::Unit * unit = destination.unitValue;
			if(!unit && destination.hexValue.isValid() && mechanics && mechanics->battle())
				unit = mechanics->battle()->battleGetUnitByPos(destination.hexValue, true);

			if(isValidTarget(mechanics, unit))
			{
				auto resolved = destination;
				resolved.unitValue = unit;
				filtered.push_back(std::move(resolved));
				break;
			}
		}
		return filtered;
	}

	Target transformTarget(const Mechanics * mechanics, const Target & aimPoint, const Target & spellTarget) const override
	{
		const auto & source = spellTarget.empty() ? aimPoint : spellTarget;
		return filterTarget(mechanics, source);
	}

protected:
	void initImpl(JsonNode data) override
	{
		if(data["type"].String() != "newHorizonsPuppetMaster")
			throw std::runtime_error("Puppet Master effect requires type 'newHorizonsPuppetMaster'");
		for(const auto & [key, value] : data.Struct())
		{
			(void)value;
			if(key != "type" && key != "indirect" && key != "optional")
				throw std::runtime_error("Unknown Puppet Master effect parameter: " + key);
		}
	}
};

// Ice Bolt's historic New Horizons speed effect remains part of v1/v2
// compatibility. The v3 design makes Ice Bolt damage-only, so wrap just that
// effect and resolve its availability from the saved battle profile each time
// mechanics inspect or apply it. The same gate therefore covers authoritative
// casts and hypothetical casts used by the AI.
class LegacyIceBoltSpeedEffect final : public Effect
{
	std::shared_ptr<Effect> legacyEffect;

public:
	explicit LegacyIceBoltSpeedEffect(std::shared_ptr<Effect> effect)
		: legacyEffect(std::move(effect))
	{
		indirect = legacyEffect->indirect;
		optional = legacyEffect->optional;
		name = legacyEffect->name;
		spellScope = legacyEffect->spellScope;
		spellIdentifier = legacyEffect->spellIdentifier;
	}

	bool disabledForV3(const Mechanics * mechanics) const
	{
		return mechanics && mechanics->usesNewHorizonsMagicV3();
	}

	void adjustTargetTypes(std::vector<TargetType> & types, const Mechanics * mechanics) const override
	{
		if(!disabledForV3(mechanics))
			legacyEffect->adjustTargetTypes(types, mechanics);
	}

	void adjustAffectedHexes(BattleHexArray & hexes, const Mechanics * mechanics, const Target & spellTarget) const override
	{
		if(!disabledForV3(mechanics))
			legacyEffect->adjustAffectedHexes(hexes, mechanics, spellTarget);
	}

	bool applicableGeneral(Problem & problem, const Mechanics * mechanics) const override
	{
		return !disabledForV3(mechanics) && legacyEffect->applicableGeneral(problem, mechanics);
	}

	bool applicableTarget(Problem & problem, const Mechanics * mechanics, const Target & target) const override
	{
		return !disabledForV3(mechanics) && legacyEffect->applicableTarget(problem, mechanics, target);
	}

	void apply(ServerCallback * server, const Mechanics * mechanics, const Target & target) const override
	{
		if(!disabledForV3(mechanics))
			legacyEffect->apply(server, mechanics, target);
	}

	Target filterTarget(const Mechanics * mechanics, const Target & target) const override
	{
		return disabledForV3(mechanics) ? Target{} : legacyEffect->filterTarget(mechanics, target);
	}

	Target transformTarget(const Mechanics * mechanics, const Target & aimPoint, const Target & spellTarget) const override
	{
		return disabledForV3(mechanics) ? Target{} : legacyEffect->transformTarget(mechanics, aimPoint, spellTarget);
	}

	SpellEffectValue getHealthChange(const Mechanics * mechanics, const Target & spellTarget) const override
	{
		return disabledForV3(mechanics) ? SpellEffectValue{} : legacyEffect->getHealthChange(mechanics, spellTarget);
	}

protected:
	void initImpl(JsonNode data) override
	{
		legacyEffect->init(std::move(data));
	}
};

class NewHorizonsPhysicalPoisonEffect final : public Effect
{
	std::shared_ptr<Effect> legacyEffect;

	bool enabledForHeroV3(const Mechanics * mechanics) const
	{
		if(!mechanics || !mechanics->getHeroCaster() || !mechanics->battle()
			|| !mechanics->battle()->getBattle())
			return false;
		return newHorizonsMagic::physicalPoisonEnabled(
			mechanics->battle()->getBattle()->getMagicRules(), mechanics->getSpellId());
	}

	static bool isLivingPhysicalTarget(const battle::Unit * unit)
	{
		return unit && unit->isValidTarget(false) && unit->alive()
			&& !unit->hasBonusOfType(BonusType::UNDEAD)
			&& !unit->hasBonusOfType(BonusType::NON_LIVING)
			&& !unit->hasBonusOfType(BonusType::MECHANICAL)
			&& !unit->hasBonusOfType(BonusType::SIEGE_WEAPON);
	}

public:
	explicit NewHorizonsPhysicalPoisonEffect(std::shared_ptr<Effect> effect)
		: legacyEffect(std::move(effect))
	{
		indirect = legacyEffect->indirect;
		optional = legacyEffect->optional;
		name = legacyEffect->name;
		spellScope = legacyEffect->spellScope;
		spellIdentifier = legacyEffect->spellIdentifier;
	}

	void adjustTargetTypes(std::vector<TargetType> & types, const Mechanics * mechanics) const override
	{
		legacyEffect->adjustTargetTypes(types, mechanics);
	}

	void adjustAffectedHexes(BattleHexArray & hexes, const Mechanics * mechanics, const Target & spellTarget) const override
	{
		legacyEffect->adjustAffectedHexes(hexes, mechanics, spellTarget);
	}

	bool applicableGeneral(Problem & problem, const Mechanics * mechanics) const override
	{
		return enabledForHeroV3(mechanics) || legacyEffect->applicableGeneral(problem, mechanics);
	}

	bool applicableTarget(Problem & problem, const Mechanics * mechanics, const Target & target) const override
	{
		return enabledForHeroV3(mechanics) ? !target.empty()
			: legacyEffect->applicableTarget(problem, mechanics, target);
	}

	void apply(ServerCallback * server, const Mechanics * mechanics, const Target & target) const override
	{
		if(!enabledForHeroV3(mechanics))
		{
			legacyEffect->apply(server, mechanics, target);
			return;
		}

		const int64_t baseDamage = mechanics->scaleHeroLuckDamage(newHorizonsMagic::poisonBaseDamageBasisPoints(
			mechanics->getEffectPower(), mechanics->getSpellPowerCoefficientBasisPoints(),
			mechanics->getEmpowerSpellBonusPercent(),
			newHorizonsMagic::poisonBaseBonusPercent(mechanics->getHeroCaster())));
		for(const auto & destination : target)
		{
			const auto * unit = destination.unitValue;
			if(!isLivingPhysicalTarget(unit))
				continue;

			auto state = unit->acquireState();
			if(!state)
				continue;
			server->recordResolvedSpellRecipient(unit->unitId());
			const int64_t recipientDamage = newHorizonsMetamagic::outgoingDamageMagnitude(
				baseDamage, mechanics->getMetamagicCastProfile(), unit);
			const bool applied = newHorizonsBulwark::applyPhysicalPoison(state.get(), recipientDamage, -1);
			if(applied)
			{
				state->physicalPoisonSpellSide = mechanics->getEffectCasterSide();
				state->physicalPoisonDescriptor = creatureAbility::spellEffect(mechanics->getSpellId(), creatureAbility::Family::HERO_SPELL,
					creatureAbility::HOSTILE_AFFLICTION, creatureAbility::NORMAL_RESISTIBLE | creatureAbility::REMOVABLE, mechanics->getCasterColor());
				BattleUnitsChanged changed;
				changed.battleID = mechanics->getBattleID();
				UnitChanges update(state->unitId(), UnitChanges::EOperation::UPDATE);
				update.data = state->save();
				changed.changedStacks.push_back(std::move(update));
				server->apply(changed);
			}

			BattleLogMessage message;
			message.battleID = mechanics->getBattleID();
			MetaString line;
			if(applied)
			{
				line.appendRawString("Physical Poison afflicts %s for three activations, starting at ");
				line.appendNumber(recipientDamage);
				line.appendRawString(" damage.");
			}
			else
				line.appendRawString("A stronger physical Poison already affects %s.");
			unit->addNameReplacement(line, unit->getCount());
			message.lines.push_back(std::move(line));
			server->apply(message);
		}
	}

	Target filterTarget(const Mechanics * mechanics, const Target & target) const override
	{
		return enabledForHeroV3(mechanics) ? target : legacyEffect->filterTarget(mechanics, target);
	}

	Target transformTarget(const Mechanics * mechanics, const Target & aimPoint, const Target & spellTarget) const override
	{
		return legacyEffect->transformTarget(mechanics, aimPoint, spellTarget);
	}

	SpellEffectValue getHealthChange(const Mechanics * mechanics, const Target & spellTarget) const override
	{
		return enabledForHeroV3(mechanics) ? SpellEffectValue{}
			: legacyEffect->getHealthChange(mechanics, spellTarget);
	}

protected:
	void initImpl(JsonNode data) override
	{
		legacyEffect->init(std::move(data));
	}
};

/// The value and rounds of the effect of this spell the stack holds now, after
/// the packet that placed it; the log states these, not the cast's own numbers.
std::optional<std::pair<int32_t, int32_t>> appliedSpellEffect(const CBattleInfoCallback & battle,
	const battle::Unit & stack, SpellID family, BonusType type)
{
	const auto * live = battle.battleGetUnitByID(stack.unitId());
	if(!live)
		return std::nullopt;
	const auto held = live->getBonuses(Selector::source(BonusSource::SPELL_EFFECT, BonusSourceID(family))
		.And(Selector::type()(type)));
	if(!held || held->empty() || !held->front())
		return std::nullopt;
	return std::pair<int32_t, int32_t>{held->front()->val, held->front()->turnsRemain};
}

class NewHorizonsCurseEffect final : public Effect
{
	std::shared_ptr<Effect> legacyEffect;

	bool enabledForSavedV3(const Mechanics * mechanics) const
	{
		if(!mechanics || !mechanics->usesNewHorizonsMagicV3())
			return false;
		const auto * battle = mechanics->battle();
		return battle && battle->getBattle() && newHorizonsMagic::curseRulesEnabled(
			battle->getBattle()->getMagicRules(), mechanics->getSpellId());
	}

public:
	explicit NewHorizonsCurseEffect(std::shared_ptr<Effect> effect)
		: legacyEffect(std::move(effect))
	{
		indirect = legacyEffect->indirect;
		optional = legacyEffect->optional;
		name = legacyEffect->name;
		spellScope = legacyEffect->spellScope;
		spellIdentifier = legacyEffect->spellIdentifier;
	}

	void adjustTargetTypes(std::vector<TargetType> & types, const Mechanics * mechanics) const override
	{
		legacyEffect->adjustTargetTypes(types, mechanics);
	}

	void adjustAffectedHexes(BattleHexArray & hexes, const Mechanics * mechanics, const Target & spellTarget) const override
	{
		legacyEffect->adjustAffectedHexes(hexes, mechanics, spellTarget);
	}

	bool applicableGeneral(Problem & problem, const Mechanics * mechanics) const override
	{
		return legacyEffect->applicableGeneral(problem, mechanics);
	}

	bool applicableTarget(Problem & problem, const Mechanics * mechanics, const Target & target) const override
	{
		return legacyEffect->applicableTarget(problem, mechanics, target);
	}

	/// The Curse the cast leaves on a stack; empty when the legacy timed Curse applies.
	std::optional<Bonus> curse(const Mechanics * mechanics) const
	{
		if(!enabledForSavedV3(mechanics))
			return std::nullopt;
		const auto & rules = mechanics->battle()->getBattle()->getMagicRules();
		const auto duration = newHorizonsMagic::curseDurationRounds(rules, mechanics->getHeroCaster(), mechanics->getSpellId());
		if(!duration)
			return std::nullopt;
		Bonus result(BonusDuration::N_TURNS, BonusType::ALWAYS_MINIMUM_DAMAGE, BonusSource::SPELL_EFFECT,
			0, BonusSourceID(newHorizonsMagic::spellVariantBase(rules, mechanics->getSpellId())));
		result.turnsRemain = *duration + mechanics->getExtendSpellBonusRounds();
		result.description.appendRawString("Shadow's Curse");
		return result;
	}

	const Effect & legacy() const { return *legacyEffect; }

	void apply(ServerCallback * server, const Mechanics * mechanics, const Target & target) const override
	{
		const auto prepared = curse(mechanics);
		if(!prepared)
		{
			legacyEffect->apply(server, mechanics, target);
			return;
		}

		const auto * battle = mechanics->battle();
		const auto family = prepared->sid.as<SpellID>();
		const int32_t duration = prepared->turnsRemain - mechanics->getExtendSpellBonusRounds();
		for(const auto & destination : target)
		{
			const auto * stack = destination.unitValue;
			if(!stack || !stack->alive())
				continue;

			Bonus curse = *prepared;

			SetStackEffect effects;
			effects.battleID = mechanics->getBattleID();
			const auto previousCurse = stack->getBonuses(Selector::source(
				BonusSource::SPELL_EFFECT, BonusSourceID(family))
				.And(Selector::type()(BonusType::ALWAYS_MINIMUM_DAMAGE)));
			if(previousCurse && !previousCurse->empty())
			{
				std::vector<Bonus> previousBonuses;
				previousBonuses.reserve(previousCurse->size());
				for(const auto & previous : *previousCurse)
					if(previous)
						previousBonuses.push_back(*previous);
				if(!previousBonuses.empty())
					effects.toRemove.emplace_back(stack->unitId(), std::move(previousBonuses));
			}
			effects.toAdd.emplace_back(stack->unitId(), std::vector<Bonus>{std::move(curse)});
			server->apply(effects);

			BattleLogMessage message;
			message.battleID = mechanics->getBattleID();
			MetaString line;
			// The rounds the stack really holds, after its Magic Resistance shortened them.
			const auto rounds = appliedSpellEffect(*battle, *stack, family, BonusType::ALWAYS_MINIMUM_DAMAGE)
				.value_or(std::pair<int32_t, int32_t>{0, duration}).second;
			line.appendRawString("Curse forces %s to roll minimum creature damage for ");
			line.appendNumber(rounds);
			line.appendRawString(rounds == 1 ? " round." : " rounds.");
			stack->addNameReplacement(line, stack->getCount());
			message.lines.push_back(std::move(line));
			server->apply(message);
		}
	}

	Target filterTarget(const Mechanics * mechanics, const Target & target) const override
	{
		return legacyEffect->filterTarget(mechanics, target);
	}

	Target transformTarget(const Mechanics * mechanics, const Target & aimPoint, const Target & spellTarget) const override
	{
		return legacyEffect->transformTarget(mechanics, aimPoint, spellTarget);
	}

	SpellEffectValue getHealthChange(const Mechanics * mechanics, const Target & spellTarget) const override
	{
		return legacyEffect->getHealthChange(mechanics, spellTarget);
	}

protected:
	void initImpl(JsonNode data) override
	{
		legacyEffect->init(std::move(data));
	}
};

}

std::optional<CurseForecast> curseForecast(const Effect & effect, const Mechanics * mechanics)
{
	const auto * curse = dynamic_cast<const NewHorizonsCurseEffect *>(&effect);
	if(!curse)
		return std::nullopt;
	CurseForecast result;
	result.bonus = curse->curse(mechanics);
	if(!result.bonus)
		result.legacy = &curse->legacy();
	return result;
}

namespace
{
class NewHorizonsSorrowEffect final : public Effect
{
	std::shared_ptr<Effect> legacyEffect;

	bool enabledForSavedV3(const Mechanics * mechanics) const
	{
		if(!mechanics || !mechanics->usesNewHorizonsMagicV3())
			return false;
		const auto * battle = mechanics->battle();
		return battle && battle->getBattle() && newHorizonsMagic::sorrowRulesEnabled(
			battle->getBattle()->getMagicRules(), mechanics->getSpellId());
	}

public:
	explicit NewHorizonsSorrowEffect(std::shared_ptr<Effect> effect)
		: legacyEffect(std::move(effect))
	{
		indirect = legacyEffect->indirect;
		optional = legacyEffect->optional;
		name = legacyEffect->name;
		spellScope = legacyEffect->spellScope;
		spellIdentifier = legacyEffect->spellIdentifier;
	}

	void adjustTargetTypes(std::vector<TargetType> & types, const Mechanics * mechanics) const override
	{
		legacyEffect->adjustTargetTypes(types, mechanics);
	}

	void adjustAffectedHexes(BattleHexArray & hexes, const Mechanics * mechanics, const Target & spellTarget) const override
	{
		legacyEffect->adjustAffectedHexes(hexes, mechanics, spellTarget);
	}

	bool applicableGeneral(Problem & problem, const Mechanics * mechanics) const override
	{
		return legacyEffect->applicableGeneral(problem, mechanics);
	}

	bool applicableTarget(Problem & problem, const Mechanics * mechanics, const Target & target) const override
	{
		return legacyEffect->applicableTarget(problem, mechanics, target);
	}

	void apply(ServerCallback * server, const Mechanics * mechanics, const Target & target) const override
	{
		if(!enabledForSavedV3(mechanics))
		{
			legacyEffect->apply(server, mechanics, target);
			return;
		}

		const auto * battle = mechanics->battle();
		const auto * hero = mechanics->getHeroCaster();
		const auto family = newHorizonsMagic::spellVariantBase(battle->getBattle()->getMagicRules(), mechanics->getSpellId());
		const auto penalty = newHorizonsMagic::sorrowMoralePenalty(
			battle->getBattle()->getMagicRules(), hero, mechanics->getSpellId(), mechanics->getEffectPower(), mechanics->getEmpowerSpellBonusPercent(),
			mechanics->getCastSpellPowerComponentBonusPercent(), mechanics->getSpellPowerCoefficientBasisPoints());
		const auto duration = newHorizonsMagic::sorrowDurationRounds(
			battle->getBattle()->getMagicRules(), hero, mechanics->getSpellId());
		if(!penalty || !duration)
			return;

		for(const auto & destination : target)
		{
			const auto * stack = destination.unitValue;
			if(!stack || !stack->alive())
				continue;

			Bonus morale(BonusDuration::N_TURNS, BonusType::MORALE, BonusSource::SPELL_EFFECT,
				-*penalty, BonusSourceID(family));
			morale.turnsRemain = *duration + mechanics->getExtendSpellBonusRounds();
			morale.description.appendRawString("Shadow's Sorrow");

			SetStackEffect effects;
			effects.battleID = mechanics->getBattleID();
			const auto previousSorrow = stack->getBonuses(Selector::source(
				BonusSource::SPELL_EFFECT, BonusSourceID(family))
				.And(Selector::type()(BonusType::MORALE)));
			if(previousSorrow && !previousSorrow->empty())
			{
				std::vector<Bonus> previousBonuses;
				previousBonuses.reserve(previousSorrow->size());
				for(const auto & previous : *previousSorrow)
					if(previous)
						previousBonuses.push_back(*previous);
				if(!previousBonuses.empty())
					effects.toRemove.emplace_back(stack->unitId(), std::move(previousBonuses));
			}
			effects.toAdd.emplace_back(stack->unitId(), std::vector<Bonus>{std::move(morale)});
			server->apply(effects);

			BattleLogMessage message;
			message.battleID = mechanics->getBattleID();
			MetaString line;
			// The value and the rounds the stack really holds, after its Magic Resistance.
			const auto [shrunk, rounds] = appliedSpellEffect(*battle, *stack, family, BonusType::MORALE)
				.value_or(std::pair<int32_t, int32_t>{-*penalty, *duration});
			line.appendRawString("Sorrow reduces %s Morale by ");
			line.appendNumber(-shrunk);
			line.appendRawString(" for ");
			line.appendNumber(rounds);
			line.appendRawString(rounds == 1 ? " round." : " rounds.");
			stack->addNameReplacement(line, stack->getCount());
			message.lines.push_back(std::move(line));
			server->apply(message);
		}
	}

	Target filterTarget(const Mechanics * mechanics, const Target & target) const override
	{
		return legacyEffect->filterTarget(mechanics, target);
	}

	Target transformTarget(const Mechanics * mechanics, const Target & aimPoint, const Target & spellTarget) const override
	{
		return legacyEffect->transformTarget(mechanics, aimPoint, spellTarget);
	}

	SpellEffectValue getHealthChange(const Mechanics * mechanics, const Target & spellTarget) const override
	{
		return legacyEffect->getHealthChange(mechanics, spellTarget);
	}

protected:
	void initImpl(JsonNode data) override
	{
		legacyEffect->init(std::move(data));
	}
};

bool disabledForV3(const Effect * effect, const Mechanics * mechanics)
{
	const auto * legacyIceBoltEffect = dynamic_cast<const LegacyIceBoltSpeedEffect *>(effect);
	return legacyIceBoltEffect && legacyIceBoltEffect->disabledForV3(mechanics);
}
}

bool Effects::applicable(Problem & problem, const Mechanics * m) const
{
	//stop on first problem
	//require all not optional effects to be applicable in general
	//f.e. FireWall damage effect also need to have smart target

	bool requiredEffectNotBlocked = true;
	bool oneEffectApplicable = false;

	auto callback = [&](const Effect * e, bool & stop)
	{
		if(disabledForV3(e, m))
			return;

		if(e->applicableGeneral(problem, m))
		{
			oneEffectApplicable = true;
		}
		else if(!e->optional)
		{
			requiredEffectNotBlocked = false;
			stop = true;
		}
	};

	forEachEffect(m->getEffectLevel(), callback);

	return requiredEffectNotBlocked && oneEffectApplicable;
}

bool Effects::applicable(Problem & problem, const Mechanics * m, const Target & aimPoint, const Target & spellTarget) const
{
	//stop on first problem
	//require all direct and not optional effects to be applicable at this aimPoint
	//f.e. FireWall do not need damage target here, only a place to put obstacle

	bool requiredEffectNotBlocked = true;
	bool oneEffectApplicable = false;

	auto callback = [&](const Effect * e, bool & stop)
	{
		if(disabledForV3(e, m))
			return;

		if(e->indirect)
			return;

		Target target = e->transformTarget(m, aimPoint, spellTarget);

		if(e->applicableTarget(problem, m, target))
		{
			oneEffectApplicable = true;
		}
		else if(!e->optional)
		{
			requiredEffectNotBlocked = false;
			stop = true;
		}
	};

	forEachEffect(m->getEffectLevel(), callback);

	return requiredEffectNotBlocked && oneEffectApplicable;
}

void Effects::forEachEffect(const int level, const std::function<void(const Effect *, bool &)> & callback) const
{
	bool stop = false;
	for(const auto& one : data.at(level))
	{
		callback(one.second.get(), stop);
		if(stop)
			return;
	}
}

void Effects::forEachActiveEffect(const Mechanics * mechanics, const std::function<void(const Effect *, bool &)> & callback) const
{
	forEachEffect(mechanics->getEffectLevel(), [&](const Effect * effect, bool & stop)
	{
		if(!disabledForV3(effect, mechanics))
			callback(effect, stop);
	});
}

Effects::EffectsToApply Effects::prepare(const Mechanics * m, const Target & aimPoint, const Target & spellTarget) const
{
	EffectsToApply effectsToApply;

	auto callback = [&](const Effect * e, bool & stop)
	{
		if(disabledForV3(e, m))
			return;

		bool applyThis = false;

		//todo: find a better way to handle such special cases

		if(m->getSpellIndex() == SpellID::RESURRECTION && e->name == "cure")
			applyThis = (m->caster->getHeroCaster() == nullptr);
		else
			applyThis = !e->indirect;

		if(applyThis)
		{
			Target target = e->transformTarget(m, aimPoint, spellTarget);
			effectsToApply.push_back(std::make_pair(e, target));
		}
	};

	forEachEffect(m->getEffectLevel(), callback);

	return effectsToApply;
}

Effects::EffectsMap Effects::loadJson(const JsonNode & effectMap, const std::string & spellScope, const std::string & spellIdentifier)
{
	EffectsMap result;

	for(const auto & [name, raw] : effectMap.Struct())
	{
		const auto rawType = raw["type"].String();
		JsonNode data = raw;
		std::shared_ptr<Effect> effect;
		if(rawType == "core:battleForm")
			effect = std::make_shared<BattleFormEffect>();
		else if(rawType == "core:realityWarp")
			effect = std::make_shared<RealityWarpEffect>();
		else if(rawType == "newHorizonsPuppetMaster")
			effect = std::make_shared<NewHorizonsPuppetMasterEffect>();
		else if(rawType == "newHorizonsConfusion")
			effect = std::make_shared<NewHorizonsConfusionEffect>();
		else
		{
			auto identifier = LIBRARY->identifiers()->getIdentifier("script", raw["type"]);

			if(!identifier.has_value())
			{
				logMod->error("Spell '%s:%s' uses unknown script '%s' as effect '%s'!", spellScope, spellIdentifier, rawType, name);
				continue;
			}

			ScriptID effectID(*identifier);

			if(LIBRARY->scriptTypes()->getById(effectID).kind != ScriptKind::SPELL_EFFECT)
			{
				logMod->error("Spell '%s:%s' uses script '%s' as effect '%s', but that script is not a spell effect!", spellScope, spellIdentifier, rawType, name);
				continue;
			}

			LIBRARY->scriptTypes()->prepareParameters(effectID, data, TextIdentifier("spell", spellScope, spellIdentifier, name));

			effect = LIBRARY->scriptTypes()->createSpellEffect(effectID);

			if(!effect)
				continue; // reported by the handler
		}

		effect->name = name;
		effect->spellScope = spellScope;
		effect->spellIdentifier = spellIdentifier;
		effect->init(std::move(data));
		if(spellScope == "core" && spellIdentifier == "iceBolt" && name == "speedDebuff")
			effect = std::make_shared<LegacyIceBoltSpeedEffect>(std::move(effect));
		else if(spellScope == "new-horizons" && spellIdentifier == "poison" && name == "poisoning")
			effect = std::make_shared<NewHorizonsPhysicalPoisonEffect>(std::move(effect));
		else if(((spellScope == "core" && spellIdentifier == "curse")
			|| (spellScope == "new-horizons" && spellIdentifier == "massCurse"))
			&& (name == "timed" || name == "alwaysMinimumDamage"))
			effect = std::make_shared<NewHorizonsCurseEffect>(std::move(effect));
		else if(((spellScope == "core" && spellIdentifier == "sorrow")
			|| (spellScope == "new-horizons" && spellIdentifier == "massSorrow"))
			&& (name == "morale" || name == "timed"))
			effect = std::make_shared<NewHorizonsSorrowEffect>(std::move(effect));

		result.try_emplace(name, std::move(effect));
	}

	return result;
}

}
}
