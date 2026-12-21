/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "BeastValuations.h"
#include "HeroActions.h"
#include "../../lib/battle/BattleAttackInfo.h"
#include "../../lib/battle/BeastAbility.h"
#include "../../lib/battle/NewHorizonsBeasts.h"
#include "../../lib/battle/Unit.h"
#include "../../lib/CStack.h"
#include "../../lib/battle/BattleMovementQuery.h"
#include "../../lib/battle/CPlayerBattleCallback.h"
#include "../../lib/battle/NewHorizonsPuppetMaster.h"
#include "../../lib/spells/CSpell.h"
#include "../../lib/spells/CSpellHandler.h"
#include "../../lib/spells/ISpellMechanics.h"
#include "../../lib/GameLibrary.h"

namespace
{
int64_t lasting(const battle::Unit & target, int64_t damage)
{
	if(damage >= target.getAvailableHealth())
		return target.getAvailableHealth();
	const int64_t top = target.getFirstHPleft();
	if(damage < top)
		return 0;
	const int64_t full = std::max<int64_t>(1, target.getMaxHealth());
	return top + (damage - top) / full * full;
}
}

DamageRange horizonsCombat::lastingDamage(const battle::Unit & target, const DamageRange & damage)
{
	if(!beastAbility::has(target, beastAbility::Ability::IMMORTAL_FLESH))
		return damage;
	return {lasting(target, damage.min), lasting(target, damage.max)};
}

double horizonsCombat::parasitismValue(const BattleAttackInfo & attack, int64_t expectedDamage)
{
	if(!attack.attacker || !attack.defender)
		return 0;
	const auto remaining = attack.defender->getAvailableHealth() - expectedDamage;
	if(remaining <= 0)
		return 0;
	// A fresh infestation only; hitting the same stack again merely refreshes it.
	const auto plan = hazardousBeasts::infestation(attack, expectedDamage);
	if(plan.add.empty() || !plan.remove.empty())
		return 0;
	// The infested still have to die, so count half of the flies their Health would hatch.
	const double pool = static_cast<double>(remaining) * hazardousBeasts::PARASITISM_POOL_PERMILLE / 1000;
	return 0.5 * healthValue(*attack.attacker, pool);
}

double horizonsCombat::clutchValue(const battle::Unit & wyverns)
{
	if(!hazardousBeasts::laysEggs(wyverns) || hazardousBeasts::clutchPending(wyverns))
		return 0;
	const auto count = hazardousBeasts::hatchCount(wyverns);
	// The brood leaves after the battle, so it is worth half of a lasting stack.
	return count > 0 ? 0.5 * healthValue(wyverns, static_cast<double>(count) * wyverns.getMaxHealth()) : 0;
}

double horizonsCombat::devourValue(const battle::Unit & gnolls, const battle::Unit & corpse)
{
	const auto gain = hazardousBeasts::devourGain(gnolls, corpse);
	return gain.health > 0 ? healthValue(gnolls, static_cast<double>(gain.health)) : 0;
}

std::optional<std::pair<BattleAction, double>> horizonsCombat::devourChoice(const CBattleInfoCallback & battle, const CStack & gnolls)
{
	const auto ability = gnolls.getBonus(Selector::type()(BonusType::ADJACENT_SPELLCASTER));
	if(!ability || !gnolls.canCast() || hazardousBeasts::hunger(gnolls) <= 0)
		return std::nullopt;
	const auto spellID = ability->subtype.as<SpellID>();
	const auto * spell = spellID.hasValue() ? spellID.toSpell() : nullptr;
	if(!spell || spell->getJsonKey() != hazardousBeasts::DEVOUR_SPELL)
		return std::nullopt;
	newHorizonsPuppetMaster::ActionControllerCaster caster(&gnolls, battle.battleGetActionController(&gnolls));
	spells::BattleCast cast(&battle, &caster, spells::Mode::CREATURE_ACTIVE, spell);
	cast.setSpellLevel(std::max(0, ability->val));
	const auto mechanics = spell->battleMechanics(&cast);
	const auto available = battle::availableMovementActionHexes(battle, gnolls);
	std::optional<std::pair<BattleAction, double>> best;
	for(const auto * corpse : battle.battleGetUnitsIf([](const battle::Unit * unit) { return unit->isDead(); }))
	{
		const double value = devourValue(gnolls, *corpse);
		if(value <= 0 || (best && value <= best->second) || !mechanics->canBeCastAt({battle::Destination(corpse)}))
			continue;
		// Eat in place when already beside it; otherwise walk the shortest way there.
		BattleHex from;
		for(int direction = 0; direction < 8; ++direction)
		{
			const auto side = static_cast<BattleHex::EDir>(direction);
			if(!battle.battleCanAttackHex(available, &gnolls, corpse->getPosition(), side))
				continue;
			const auto hex = battle.fromWhichHexAttack(&gnolls, corpse->getPosition(), side, false);
			if(!hex.isValid() || (hex != gnolls.getPosition() && !available.contains(hex)))
				continue;
			if(!from.isValid() || hex == gnolls.getPosition()
				|| (from != gnolls.getPosition() && BattleHex::getDistance(gnolls.getPosition(), hex) < BattleHex::getDistance(gnolls.getPosition(), from)))
				from = hex;
		}
		if(from.isValid())
			best = std::make_pair(BattleAction::makeWalkAndCast(&gnolls, from, corpse, spellID), value);
	}
	return best;
}
