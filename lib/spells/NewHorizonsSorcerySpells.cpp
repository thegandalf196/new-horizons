/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "NewHorizonsSorcerySpells.h"
#include "CSpell.h"
#include "ISpellMechanics.h"
#include "MagicHitForCast.h"
#include "../CStack.h"
#include "../battle/CBattleInfoCallback.h"
#include "../battle/AccessibilityInfo.h"

namespace newHorizonsSorcerySpells
{
std::optional<BattleHex> forcedRecallDestination(const CBattleInfoCallback & battle,
	const battle::Unit & unit, BattleHex anchor)
{
	if(!unit.alive() || !unit.isValidTarget(false) || unit.isGhost()
		|| !anchor.isAvailable() || unit.getPosition() == anchor
		|| unit.hasBonusOfType(BonusType::SIEGE_WEAPON)) return std::nullopt;
	const auto destination = battle.getAccessibility(&unit).nearestLegalPosition(anchor,
		unit.doubleWide(), unit.unitSide());
	return destination && *destination != unit.getPosition() ? destination : std::nullopt;
}

std::optional<BattleHex> forcedRecallDestination(const CBattleInfoCallback & battle, const battle::Unit & unit)
{
	const auto * original = battle.battleGetStackByID(unit.unitId());
	return original ? forcedRecallDestination(battle, unit, original->initialPosition) : std::nullopt;
}

int64_t forceLanceDamage(const spells::Mechanics & mechanics, const battle::Unit * target)
{
	const auto damage = mechanics.scaleHeroLuckDamage(std::max<int64_t>(0,
		mechanics.applySpellBonus(mechanics.getEffectValue(), nullptr)));
	// The lance passes the older reductions; under the Resistance rules it is
	// a named full bypass: no Magic Resistance and no Spell Grounding.
	const auto * spell = dynamic_cast<const CSpell *>(mechanics.getSpell());
	auto met = target && spell && mechanics.battle() ? resistance::magicHitForFullBypass(*mechanics.battle(), *spell, *target) : std::nullopt;
	const auto landed = met ? resistance::applyResolvedMagicHit(*met, damage) : damage;
	return target && mechanics.battle() ? mechanics.battle()->battleHeroSpellDamageAfterStance(target, landed) : landed;
}

Bonus forceLancePin(SpellID spell)
{
	Bonus pin(BonusDuration::N_TURNS, BonusType::BIND_EFFECT, BonusSource::SPELL_EFFECT, 1, BonusSourceID(spell));
	pin.turnsRemain = 1;
	pin.stacking = FORCE_LANCE;
	return pin;
}
}
