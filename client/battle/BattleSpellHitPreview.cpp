/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "BattleSpellHitPreview.h"

#include "../../lib/CStack.h"
#include "../../lib/battle/CBattleInfoCallback.h"
#include "../../lib/battle/CUnitState.h"
#include "../../lib/bonuses/Bonus.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/spells/CSpell.h"
#include "../../lib/spells/ISpellMechanics.h"
#include "../../lib/spells/MirrorScales.h"
#include "../../lib/spells/SpellHitNotes.h"
#include "../../lib/spells/effects/Effect.h"

namespace battleSpellHitPreview
{
namespace
{
std::unique_ptr<spells::Mechanics> previewCast(const CBattleInfoCallback & battle, const CSpell & spell,
	const spells::Caster * caster, spells::Mode mode)
{
	spells::BattleCast cast(&battle, caster, mode, &spell);
	return spell.battleMechanics(&cast);
}
}

const CStack * mirrorScalesReceiver(const CBattleInfoCallback & battle, const CSpell & spell,
	const spells::Caster * caster, spells::Mode mode, const battle::Unit & target)
{
	if(!caster)
		return nullptr;
	const auto mechanics = previewCast(battle, spell, caster, mode);
	const auto * receiver = mechanics ? newHorizonsMirrorScales::turnedTo(*mechanics, target) : nullptr;
	return receiver ? battle.battleGetStackByID(receiver->unitId()) : nullptr;
}

std::string mirrorScalesNote(const battle::Unit & bearer, const CStack & receiver)
{
	const auto * stack = dynamic_cast<const CStack *>(&bearer);
	return "Mirror Scales of the " + (stack ? stack->getName() : std::string("target"))
		+ " will turn this spell onto the " + receiver.getName() + ".";
}

std::string mirrorScalesShortNote(const CStack & receiver)
{
	return "Mirror Scales turn it onto the " + receiver.getName();
}

std::string zeroDamageNote(const CBattleInfoCallback & battle, const CSpell & spell,
	const spells::Caster * caster, spells::Mode mode, const battle::Unit & target)
{
	if(!caster || !spell.isDamage())
		return {};
	const auto mechanics = previewCast(battle, spell, caster, mode);
	return mechanics ? spellHitNotes::hoverNote(spellHitNotes::zeroDamage(*mechanics, target)) : std::string();
}

std::string zeroDamageNotesAt(const CBattleInfoCallback & battle, const CSpell & spell,
	const spells::Caster * caster, spells::Mode mode, const BattleHex & hex)
{
	if(!caster || !spell.isDamage() || !hex.isValid())
		return {};
	const auto mechanics = previewCast(battle, spell, caster, mode);
	if(!mechanics)
		return {};
	std::string result;
	spells::Target aim;
	aim.emplace_back(hex);
	for(const auto * stack : mechanics->getAffectedStacks(aim))
	{
		if(!stack)
			continue;
		const auto note = spellHitNotes::hoverNote(spellHitNotes::zeroDamage(*mechanics, *stack));
		if(!note.empty())
			result += " " + stack->getName() + ": " + note + ".";
	}
	return result;
}

int volleyShots(const CBattleInfoCallback & battle, const CStack & shooter)
{
	int shots = shooter.getTotalAttacks(true);
	if(const auto * hero = battle.battleGetFightingHero(shooter.unitSide()))
		shots += hero->valOfBonuses(BonusType::HERO_GRANTS_ATTACKS, BonusSubtypeID(shooter.creatureId()));
	if(shooter.shots.isLimited())
		shots = std::min(shots, shooter.shots.available());
	return std::max(1, shots);
}

DamageEstimation volleyEstimate(const battle::Unit & target, const DamageEstimation & oneShot, int shots)
{
	DamageEstimation result = oneShot;
	if(shots <= 1)
		return result;
	const auto killed = [&target](int64_t damage)
	{
		auto state = target.acquireState();
		state->damage(damage);
		return static_cast<int64_t>(target.getCount() - state->getCount());
	};
	result.damage.min = oneShot.damage.min * shots;
	result.damage.max = oneShot.damage.max * shots;
	result.kills.min = killed(result.damage.min);
	result.kills.max = killed(result.damage.max);
	return result;
}
std::vector<std::pair<uint32_t, spells::effects::SpellEffectValue>> effectsByStack(const CBattleInfoCallback & battle,
	const CSpell & spell, const spells::Caster * caster, spells::Mode mode, const BattleHex & hex)
{
	std::vector<std::pair<uint32_t, spells::effects::SpellEffectValue>> result;
	if(!caster || !hex.isValid())
		return result;
	// The aim CBattleInfoCallback::getSpellEffectValue gives the status bar.
	spells::BattleCast cast(&battle, caster, mode, &spell);
	spells::Target aim;
	aim.emplace_back(hex);
	if(const auto * hovered = battle.battleGetUnitByPos(hex, false))
		aim.emplace_back(spells::Destination(hovered));
	const auto mechanics = cast.mechanicsForTarget(aim);
	if(!mechanics)
		return result;
	const auto canonical = mechanics->canonicalizeTarget(aim);
	mechanics->forEachEffect([&](const spells::effects::Effect & effect)
	{
		spells::Target reached;
		spells::effects::SpellEffectValue before;
		for(const auto & destination : effect.transformTarget(mechanics.get(), aim, canonical))
		{
			reached.push_back(destination);
			const auto total = effect.getHealthChange(mechanics.get(), reached);
			if(destination.unitValue)
			{
				const auto id = destination.unitValue->unitId();
				auto entry = std::ranges::find(result, id, &std::pair<uint32_t, spells::effects::SpellEffectValue>::first);
				if(entry == result.end())
					entry = result.insert(result.end(), {id, {}});
				entry->second.hpDelta += total.hpDelta - before.hpDelta;
				entry->second.unitsDelta += total.unitsDelta - before.unitsDelta;
			}
			before = total;
		}
		return false;
	});
	return result;
}
}
