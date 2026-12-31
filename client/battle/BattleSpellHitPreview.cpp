/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "BattleSpellHitPreview.h"

#include "../../lib/CStack.h"
#include "../../lib/battle/CBattleInfoCallback.h"
#include "../../lib/battle/CUnitState.h"
#include "../../lib/battle/engagement/Engagement.h"
#include "../../lib/bonuses/Bonus.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/spells/CSpell.h"
#include "../../lib/spells/ISpellMechanics.h"
#include "../../lib/spells/MirrorScales.h"
#include "../../lib/spells/SecondarySpellHits.h"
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

std::string volleyNote(const DamageEstimation & oneShot, int shots)
{
	if(shots <= 1)
		return {};
	const auto range = oneShot.damage.min == oneShot.damage.max ? std::to_string(oneShot.damage.min)
		: std::to_string(oneShot.damage.min) + " - " + std::to_string(oneShot.damage.max);
	return "\n" + std::to_string(shots) + " shots of " + range + " damage each.";
}

std::string chanceNote(battle::engagement::Chance top, const std::string & effect)
{
	using enum battle::engagement::Chance;
	std::string needs = top == LUCK ? "Luck" : top == DOUBLE_DAMAGE ? "double damage" : "";
	if(!effect.empty())
		needs += (needs.empty() ? "" : ", ") + effect;
	return needs.empty() ? "" : " (with " + needs + ")";
}

std::string notForecastText(const battle::engagement::Forecast & shown)
{
	return shown.notForecast && !shown.refusal.empty() ? "not forecast (" + shown.refusal + ")" : std::string();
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
	if(const auto second = secondarySpellHits::forecast(*mechanics, spells::Target{aim.front()}))
	{
		spells::effects::SpellEffectValue value;
		value.hpDelta = -second->damage;
		value.unitsDelta = -second->killed;
		result.emplace_back(second->recipient, value);
	}
	return result;
}
}
