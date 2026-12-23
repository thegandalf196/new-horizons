/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "NewHorizonsShadowEffects.h"

#include "../ISpellMechanics.h"
#include "../NewHorizonsMagic.h"
#include "../NewHorizonsSpellAvailability.h"

#include "../../CStack.h"
#include "../../battle/CBattleInfoCallback.h"
#include "../../battle/CUnitState.h"
#include "../../bonuses/BonusList.h"
#include "../../bonuses/BonusSelector.h"
#include "../../mapObjects/CGHeroInstance.h"
#include "../../networkPacks/PacksForClientBattle.h"
#include "../../networkPacks/SetStackEffect.h"

namespace spells
{
namespace effects
{
namespace
{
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
		const auto duration = mechanics->getExactEffectDuration() ? mechanics->getExactEffectDuration()
			: newHorizonsMagic::curseDurationRounds(rules, mechanics->getHeroCaster(), mechanics->getSpellId());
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

std::shared_ptr<Effect> wrapShadowEffect(std::shared_ptr<Effect> effect, const std::string & scope,
	const std::string & identifier, const std::string & name)
{
	if(((scope == "core" && identifier == "curse") || (scope == "new-horizons" && identifier == "massCurse"))
		&& (name == "timed" || name == "alwaysMinimumDamage"))
		return std::make_shared<NewHorizonsCurseEffect>(std::move(effect));
	if(((scope == "core" && identifier == "sorrow") || (scope == "new-horizons" && identifier == "massSorrow"))
		&& (name == "morale" || name == "timed"))
		return std::make_shared<NewHorizonsSorrowEffect>(std::move(effect));
	return effect;
}
}
}
