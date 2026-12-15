/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "SpellBonusProvenance.h"
#include "ISpellMechanics.h"
#include "../battle/CBattleInfoCallback.h"
#include "../networkPacks/SetStackEffect.h"
#include "../bonuses/Bonus.h"
#include "CSpell.h"
#include "MagicHitForCast.h"
#include "NewHorizonsMagic.h"
#include "../battle/IBattleState.h"
#include "../battle/Unit.h"
#include "../battle/resistance/ResistanceAttack.h"
#include "../battle/resistance/ResistanceEffects.h"
#include "../battle/resistance/ResistanceRulesBlock.h"
#include "../entities/hero/NewHorizonsPerkRules.h"
#include "../mapObjects/CGHeroInstance.h"
#include "../nativeRules/CompiledMetamagicRules.h"

namespace spells
{
void stampSpellEffectOrigins(const Mechanics & mechanics, const CBattleInfoCallback & battle,
	PlayerColor caster, SpellID cast, SpellID effect, SetStackEffect & packet)
{
	if(caster == PlayerColor::CANNOT_DETERMINE) return;
	const auto descriptor = mechanics.getCreatureAbilityDescriptor();
	const auto stamp = [&](auto & changes)
	{
		for(auto & [unitId, bonuses] : changes)
		{
			const auto * recipient = battle.battleGetUnitByID(unitId);
			const auto owner = recipient ? battle.battleGetOwner(recipient) : PlayerColor::CANNOT_DETERMINE;
			for(auto & bonus : bonuses)
			{
				stampSpellBonusProvenance(bonus, cast, effect, caster, owner);
				if(descriptor && bonus.source == BonusSource::SPELL_EFFECT
					&& (bonus.sid == BonusSourceID(cast) || bonus.sid == BonusSourceID(effect)))
					bonus.abilityDescriptor = descriptor;
			}
		}
	};
	stamp(packet.toAdd);
	stamp(packet.toUpdate);
	resistAppliedEffects(mechanics, battle, caster, cast, effect, packet);
}

void stampSpellBonusProvenance(Bonus & bonus, SpellID cast, SpellID effect,
	PlayerColor caster, PlayerColor recipient)
{
	if(caster == PlayerColor::CANNOT_DETERMINE || bonus.source != BonusSource::SPELL_EFFECT
		|| (bonus.sid != BonusSourceID(cast) && bonus.sid != BonusSourceID(effect))) return;
	bonus.spellCasterOwner = caster;
	if(recipient != PlayerColor::CANNOT_DETERMINE && bonus.type == BonusType::MORALE && bonus.val < 0)
		bonus.appliedByEnemy = caster != recipient;
}

namespace
{
/// The row key of one spell effect of the packet: a bound status first, then
/// the spell that left it. Marks of other sources are shrunk where they are
/// built (resistedMarkPercent), never here, so none is shrunk twice.
std::string effectRowKeyOf(const Bonus & bonus, const EffectCast & cast)
{
	if(bonus.source != BonusSource::SPELL_EFFECT)
		return {};
	for(const auto identity : {std::string_view(bonus.statusIdentity), std::string_view(bonus.stacking)})
		if(const auto name = resistance::statusNameOf(identity); !name.empty())
			return std::string(resistance::STATUS_ROW_PREFIX) + std::string(name);
	if(bonus.sid == BonusSourceID(cast.castSpell))
		return cast.castKey;
	if(bonus.sid == BonusSourceID(cast.effectSpell))
		return cast.effectKey;
	const auto * other = bonus.sid.as<SpellID>().hasValue() && LIBRARY ? bonus.sid.as<SpellID>().toSpell() : nullptr;
	return other ? other->getJsonKey() : std::string();
}

/// Applies one row; true when the bonus changed.
bool resistEffectBonus(Bonus & bonus, const resistance::EffectRow & row, int32_t basisPoints)
{
	const auto before = std::pair{bonus.val, bonus.turnsRemain};
	if(row.kind == resistance::EffectKind::NUMERIC && resistance::rowScales(row, bonus.type))
		bonus.val = static_cast<int32_t>(resistance::resistedMagnitude(bonus.val, basisPoints, row.rounding));
	else if(row.kind == resistance::EffectKind::ON_OFF && Bonus::NTurns(&bonus) && bonus.turnsRemain > 0)
		bonus.turnsRemain = static_cast<int16_t>(resistance::resistedDuration(bonus.turnsRemain, basisPoints));
	return before != std::pair{bonus.val, bonus.turnsRemain};
}
}

EffectCast effectCastFor(const Mechanics & mechanics, const CBattleInfoCallback & battle,
	PlayerColor caster, SpellID cast, SpellID effect)
{
	EffectCast result;
	result.casterOwner = caster;
	result.castSpell = cast;
	result.effectSpell = effect;
	// The mechanics' own spell when it is the cast; the library otherwise.
	const auto spellOf = [&](SpellID id) -> const Spell *
	{
		if(id == mechanics.getSpellId())
			if(const auto * own = mechanics.getSpell())
				return own;
		return id.hasValue() && LIBRARY ? id.toEntity(LIBRARY) : nullptr;
	};
	const auto * castSpell = spellOf(cast);
	const auto * effectSpell = spellOf(effect);
	result.castKey = castSpell ? castSpell->getJsonKey() : std::string();
	result.effectKey = effectSpell ? effectSpell->getJsonKey() : result.castKey;
	result.beneficial = castSpell && castSpell->isPositive();
	result.magical = castSpell && castSpell->isMagical();
	const auto * hero = mechanics.getHeroCaster();
	if(!hero || !mechanics.isGenuineHeroCast() || mechanics.isRunicReflectionShare() || !battle.getBattle())
		return result;
	const auto rules = resistance::MagicRules::fromCapturedRules(battle.getBattle()->getMagicRules());
	if(newHorizonsHeroes::usesResistancePreciseCasting(hero->getPerkState().getRules())
		&& hero->hasActivePerk(std::string(newHorizonsMagic::SPELLCRAFT_SKILL), std::string(newHorizonsMagic::SPELLCRAFT_PRECISE_CASTING)))
		result.penetrationBasisPoints = rules.effectPenetrationBasisPoints;
	// Insistent Formula replaces the Metamagic rank's retry of a resisted debuff.
	const auto * metamagic = nativeRules::metamagicRules(hero);
	const int rank = nativeRules::metamagicSkillRank(hero);
	if(metamagic && rank > 0 && rank < static_cast<int>(rules.insistentFloorPercentByRank.size()) && metamagic->debuffRetryPercent(rank) > 0)
		result.floorPercent = rules.insistentFloorPercentByRank[rank];
	return result;
}

EffectReport resistAppliedEffects(const CBattleInfoCallback & battle, const EffectCast & cast, SetStackEffect & packet)
{
	EffectReport report;
	const auto * state = battle.getBattle();
	if(!state || !resistance::rulesActive(state->getMagicRules()) || cast.beneficial || !cast.magical
		|| cast.casterOwner == PlayerColor::CANNOT_DETERMINE)
		return report;
	const auto & rules = state->getMagicRules();
	const auto resist = [&](auto & changes)
	{
		for(auto & [unitId, bonuses] : changes)
		{
			const auto * recipient = battle.battleGetUnitByID(unitId);
			if(!recipient || battle.battleGetOwner(recipient) == cast.casterOwner)
				continue;
			// Read before any bonus of this packet lands, so an effect cannot shrink itself.
			const auto shown = resistance::shownMagicResistance(battle, *recipient).value_or(0);
			const auto basisPoints = resistance::effectBasisPoints(shown, cast.penetrationBasisPoints, cast.floorPercent);
			for(auto & bonus : bonuses)
			{
				const auto key = effectRowKeyOf(bonus, cast);
				if(key.empty())
					continue;
				const auto row = resistance::effectRow(rules, key);
				if(!row)
				{
					if(Bonus::NTurns(&bonus) && !vstd::contains(report.missingRows, key))
						report.missingRows.push_back(key);
					continue;
				}
				report.reduced += resistEffectBonus(bonus, *row, basisPoints);
			}
		}
	};
	resist(packet.toAdd);
	resist(packet.toUpdate);
	for(const auto & key : report.missingRows)
		logGlobal->error("Resistance rules: the effect table has no row for %s; the effect lands whole", key);
	return report;
}

EffectReport resistAppliedEffects(const Mechanics & mechanics, const CBattleInfoCallback & battle,
	PlayerColor caster, SpellID cast, SpellID effect, SetStackEffect & packet)
{
	const auto * state = battle.getBattle();
	if(!state || !resistance::rulesActive(state->getMagicRules()))
		return {};
	return resistAppliedEffects(battle, effectCastFor(mechanics, battle, caster, cast, effect), packet);
}

int32_t resistedMarkPercent(const CBattleInfoCallback & battle, const battle::Unit & target,
	PlayerColor markOwner, std::string_view statusName, int32_t percent)
{
	const auto * state = battle.getBattle();
	if(!state || !resistance::rulesActive(state->getMagicRules()) || battle.battleGetOwner(&target) == markOwner)
		return percent;
	const auto key = std::string(resistance::STATUS_ROW_PREFIX) + std::string(statusName);
	const auto row = resistance::effectRow(state->getMagicRules(), key);
	if(!row)
	{
		logGlobal->error("Resistance rules: the effect table has no row for %s; the effect lands whole", key);
		return percent;
	}
	if(!resistance::rowScales(*row, BonusType::NONE))
		return percent;
	const auto shown = resistance::shownMagicResistance(battle, target).value_or(0);
	return static_cast<int32_t>(resistance::resistedMagnitude(percent, resistance::effectBasisPoints(shown, 0, 0), row->rounding));
}
}
