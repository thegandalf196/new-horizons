/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "SpellBonusProvenance.h"
#include "ItemSpellRules.h"
#include "../GameLibrary.h"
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
#include "../bonuses/BonusList.h"
#include "../bonuses/BonusSelector.h"

#include <mutex>
#include <set>

namespace spells
{
void stampSpellEffectOrigins(const Mechanics & mechanics, const CBattleInfoCallback & battle,
	PlayerColor caster, SpellID cast, SpellID effect, SetStackEffect & packet,
	const std::map<uint32_t, int32_t> * resistanceAtCastStart)
{
	// A caster that cannot be named stamps nothing, but its hostile effects
	// still meet Magic Resistance, as caster-less damage does.
	if(caster != PlayerColor::CANNOT_DETERMINE)
	{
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
	}
	resistAppliedEffects(mechanics, battle, caster, cast, effect, packet, resistanceAtCastStart);
}

void noteResistanceAtCastStart(const CBattleInfoCallback & battle, const SetStackEffect & packet,
	std::map<uint32_t, int32_t> & resistanceAtCastStart)
{
	const auto * state = battle.getBattle();
	if(!state || !resistance::rulesActive(state->getMagicRules()))
		return;
	for(const auto * changes : {&packet.toAdd, &packet.toUpdate})
		for(const auto & [unitId, bonuses] : *changes)
			if(!resistanceAtCastStart.contains(unitId))
				if(const auto * unit = battle.battleGetUnitByID(unitId))
					resistanceAtCastStart[unitId] = resistance::shownMagicResistance(battle, *unit).value_or(0);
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
/// The row key of one effect of this cast: a bound status first, then the
/// cast or its declared effect spell. A bonus of any other spell (a stored
/// effect a packet carries along) has no key and is never shrunk here; marks
/// of other sources are shrunk where they are built (resistedMarkPercent).
std::string effectRowKeyOf(const Bonus & bonus, const EffectCast & cast)
{
	if(bonus.source != BonusSource::SPELL_EFFECT
		|| (bonus.sid != BonusSourceID(cast.castSpell) && bonus.sid != BonusSourceID(cast.effectSpell)))
		return {};
	for(const auto identity : {std::string_view(bonus.statusIdentity), std::string_view(bonus.stacking)})
		if(const auto name = resistance::statusNameOf(identity); !name.empty())
			return std::string(resistance::STATUS_ROW_PREFIX) + std::string(name);
	return bonus.sid == BonusSourceID(cast.castSpell) ? cast.castKey : cast.effectKey;
}

/// A packet that publishes again an effect the unit already holds, value and
/// rounds unchanged, carries a stored result: it met Magic Resistance when it landed.
bool heldAlready(const battle::Unit & recipient, const Bonus & bonus)
{
	const auto held = recipient.getBonuses(Selector::source(bonus.source, bonus.sid).And(Selector::type()(bonus.type)));
	return held && std::ranges::any_of(*held, [&bonus](const auto & stored)
	{
		return stored->subtype == bonus.subtype && stored->val == bonus.val && stored->turnsRemain == bonus.turnsRemain
			&& stored->valType == bonus.valType && stored->duration == bonus.duration && stored->stacking == bonus.stacking;
	});
}

/// A hostile effect without a row is classed by its rounds: they shrink,
/// minimum one. The missing row is logged once per row and process.
void reportMissingRow(const std::string & key)
{
	static std::mutex guard;
	static std::set<std::string> logged;
	std::scoped_lock lock(guard);
	if(logged.insert(key).second)
		logGlobal->error("Resistance rules: the effect table has no row for %s; its rounds shrink as an on/off effect", key);
}

/// The part of the points that shortens a duration.
int32_t shorteningBasisPoints(int32_t basisPoints, const EffectCast & cast)
{
	return static_cast<int32_t>(int64_t{basisPoints} * cast.durationSharePercent / 100);
}

/// Applies one row; true when the bonus changed. The Insistent floor is a
/// floor: after rounding the kept share is never below it.
bool resistEffectBonus(Bonus & bonus, const resistance::EffectRow & row, int32_t basisPoints, const EffectCast & cast)
{
	const int32_t floorPercent = cast.floorPercent;
	const auto before = std::pair{bonus.val, bonus.turnsRemain};
	if(row.kind == resistance::EffectKind::NUMERIC && resistance::rowScales(row, bonus.type))
		bonus.val = static_cast<int32_t>(resistance::flooredMagnitude(bonus.val,
			resistance::resistedMagnitude(bonus.val, basisPoints, row.rounding), floorPercent));
	else if(row.kind == resistance::EffectKind::ON_OFF && Bonus::NTurns(&bonus) && bonus.turnsRemain > 0)
		bonus.turnsRemain = static_cast<int16_t>(resistance::resistedDuration(bonus.turnsRemain, shorteningBasisPoints(basisPoints, cast)));
	return before != std::pair{bonus.val, bonus.turnsRemain};
}

/// The row and the points one hostile cast of the mechanics meets on a target,
/// for values a producer resolves itself; none without the rules or for a
/// beneficial, non-magical or own-side cast.
struct CastTerms
{
	resistance::EffectRow row;
	int32_t basisPoints = 0;
	int32_t floorPercent = 0;
	int32_t durationBasisPoints = 0;
};

std::optional<CastTerms> castTermsFor(const Mechanics & mechanics, const CBattleInfoCallback & battle,
	const battle::Unit & target, const std::string & rowKey)
{
	const auto * state = battle.getBattle();
	if(!state || !resistance::rulesActive(state->getMagicRules()))
		return std::nullopt;
	const auto caster = mechanics.getCasterColor();
	const auto cast = effectCastFor(mechanics, battle, caster, mechanics.getSpellId(), mechanics.getSpellId());
	if(cast.beneficial || !cast.magical || (caster != PlayerColor::CANNOT_DETERMINE && battle.battleGetOwner(&target) == caster))
		return std::nullopt;
	const auto row = resistance::effectRow(state->getMagicRules(), rowKey);
	if(!row)
		reportMissingRow(rowKey);
	const int32_t basisPoints = resistance::effectBasisPoints(resistance::shownMagicResistance(battle, target).value_or(0),
		cast.penetrationBasisPoints, cast.floorPercent);
	return CastTerms{row ? *row : resistance::EffectRow{resistance::EffectKind::ON_OFF}, basisPoints, cast.floorPercent,
		shorteningBasisPoints(basisPoints, cast)};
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
	// No caster perks for a caster that cannot be named, or a copy.
	if(caster == PlayerColor::CANNOT_DETERMINE || !hero || !mechanics.isGenuineHeroCast()
		|| !battle.getBattle())
		return result;
	if(hero->hasBonusOfType(BonusType::RESISTED_SPELL_DURATION))
		result.durationSharePercent = std::clamp(100 + hero->valOfBonuses(BonusType::RESISTED_SPELL_DURATION), 0, 100);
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
	if(!state || !resistance::rulesActive(state->getMagicRules()) || cast.beneficial || !cast.magical)
		return report;
	const auto & rules = state->getMagicRules();
	std::map<std::string, std::optional<resistance::EffectRow>> rows; // Each row read once per packet.
	const auto rowOf = [&](const std::string & key) -> const std::optional<resistance::EffectRow> &
	{
		auto found = rows.find(key);
		if(found == rows.end())
			found = rows.emplace(key, resistance::effectRow(rules, key)).first;
		return found->second;
	};
	const auto resist = [&](auto & changes)
	{
		for(auto & [unitId, bonuses] : changes)
		{
			const auto * recipient = battle.battleGetUnitByID(unitId);
			// Without a caster that can be named every recipient is met as an enemy.
			if(!recipient || (cast.casterOwner != PlayerColor::CANNOT_DETERMINE && battle.battleGetOwner(recipient) == cast.casterOwner))
				continue;
			// Read before any bonus of this packet, or of this cast when the cast
			// lists it, lands: an effect cannot shrink itself.
			const auto * atStart = cast.resistanceAtCastStart;
			const auto shown = atStart && atStart->contains(unitId) ? atStart->at(unitId)
				: resistance::shownMagicResistance(battle, *recipient).value_or(0);
			const auto basisPoints = resistance::effectBasisPoints(shown, cast.penetrationBasisPoints, cast.floorPercent);
			for(auto & bonus : bonuses)
			{
				const auto key = effectRowKeyOf(bonus, cast);
				if(key.empty() || resistance::producerResolvesRow(key) || heldAlready(*recipient, bonus))
					continue;
				const auto & row = rowOf(key);
				if(!row && !Bonus::NTurns(&bonus))
					continue;
				if(!row && !vstd::contains(report.missingRows, key))
				{
					report.missingRows.push_back(key);
					reportMissingRow(key);
				}
				const resistance::EffectRow unclassed{resistance::EffectKind::ON_OFF};
				report.reduced += resistEffectBonus(bonus, row ? *row : unclassed, basisPoints, cast);
				report.reduced += itemSpellRules::softenHarm(*recipient->getBonusBearer(), bonus);
			}
		}
	};
	resist(packet.toAdd);
	resist(packet.toUpdate);
	return report;
}

EffectReport resistAppliedEffects(const Mechanics & mechanics, const CBattleInfoCallback & battle,
	PlayerColor caster, SpellID cast, SpellID effect, SetStackEffect & packet,
	const std::map<uint32_t, int32_t> * resistanceAtCastStart)
{
	const auto * state = battle.getBattle();
	if(!state || !resistance::rulesActive(state->getMagicRules()))
		return {};
	auto terms = effectCastFor(mechanics, battle, caster, cast, effect);
	terms.resistanceAtCastStart = resistanceAtCastStart;
	return resistAppliedEffects(battle, terms, packet);
}

int64_t resistedCastMagnitude(const Mechanics & mechanics, const CBattleInfoCallback & battle,
	const battle::Unit & target, const std::string & rowKey, int64_t magnitude)
{
	const auto terms = castTermsFor(mechanics, battle, target, rowKey);
	if(!terms || terms->row.kind != resistance::EffectKind::NUMERIC)
		return magnitude;
	return resistance::flooredMagnitude(magnitude,
		resistance::resistedMagnitude(magnitude, terms->basisPoints, terms->row.rounding), terms->floorPercent);
}

int32_t resistedCastRounds(const Mechanics & mechanics, const CBattleInfoCallback & battle,
	const battle::Unit & target, const std::string & rowKey, int32_t rounds)
{
	const auto terms = castTermsFor(mechanics, battle, target, rowKey);
	if(!terms || terms->row.kind != resistance::EffectKind::ON_OFF || rounds <= 0)
		return rounds;
	return resistance::resistedDuration(rounds, terms->durationBasisPoints);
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
		reportMissingRow(key);
		return percent;
	}
	if(!resistance::rowScales(*row, BonusType::NONE))
		return percent;
	const auto shown = resistance::shownMagicResistance(battle, target).value_or(0);
	return static_cast<int32_t>(resistance::resistedMagnitude(percent, resistance::effectBasisPoints(shown, 0, 0), row->rounding));
}
}
