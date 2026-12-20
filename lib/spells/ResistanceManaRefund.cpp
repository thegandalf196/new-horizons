/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "ResistanceManaRefund.h"
#include "CSpell.h"
#include "ISpellMechanics.h"
#include "MagicHitForCast.h"
#include "SpellBonusProvenance.h"
#include "../battle/CBattleInfoCallback.h"
#include "../battle/IBattleState.h"
#include "../battle/Unit.h"
#include "../battle/resistance/ResistanceAttack.h"
#include "../battle/resistance/ResistanceEffects.h"
#include "../battle/resistance/ResistanceRulesBlock.h"

namespace resistanceManaRefund
{
int32_t share(int32_t paid, int32_t basisPoints, int32_t divisor)
{
	if(paid <= 0 || basisPoints <= 0 || divisor <= 0)
		return 0;
	return static_cast<int32_t>(static_cast<int64_t>(paid) * std::min(basisPoints, 10000) / (100LL * divisor));
}

int32_t metBasisPoints(const CBattleInfoCallback & battle, const spells::Mechanics & mechanics, const battle::Unit & target)
{
	const auto * spell = dynamic_cast<const CSpell *>(mechanics.getSpell());
	const auto caster = mechanics.getCasterColor();
	if(!spell || spell->isPositive() || !spell->isMagical() || battle.battleGetOwner(&target) == caster)
		return 0;
	if(spell->isDamage())
	{
		// Grounding is not Magic Resistance: a grounded hit met none.
		const auto record = resistance::magicHitFor(battle, *spell, mechanics, target);
		return record && !record->grounded ? std::max(0, record->usedBasisPoints) : 0;
	}
	const auto cast = spells::effectCastFor(mechanics, battle, caster, mechanics.getSpellId(), mechanics.getSpellId());
	if(cast.beneficial || !cast.magical)
		return 0;
	return resistance::effectBasisPoints(resistance::shownMagicResistance(battle, target).value_or(0),
		cast.penetrationBasisPoints, cast.floorPercent);
}

int32_t refund(const CBattleInfoCallback & battle, const spells::Mechanics & mechanics, const battle::Unit & target, int32_t paid)
{
	const auto * state = battle.getBattle();
	if(!state || !resistance::rulesActive(state->getMagicRules()))
		return 0;
	const auto divisor = resistance::MagicRules::fromCapturedRules(state->getMagicRules()).refundDivisor;
	return share(paid, metBasisPoints(battle, mechanics, target), divisor);
}
}
