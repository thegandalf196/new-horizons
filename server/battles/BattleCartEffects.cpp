/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "BattleCartEffects.h"
#include "../../lib/battle/NewHorizonsCartEffects.h"
#include "../../lib/battle/BodyHealthLoss.h"
#include "../../lib/battle/BattleAttackInfo.h"
#include "../../lib/battle/CBattleInfoCallback.h"
#include "../../lib/battle/NewHorizonsMagicalAbilityDamage.h"
#include "../../lib/battle/NewHorizonsCombatSkills.h"
#include "../../lib/battle/NewHorizonsToxicSting.h"
#include "../../lib/battle/NewHorizonsBulwark.h"
#include "../../lib/battle/UnitShieldState.h"
#include "../../lib/CStack.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/networkPacks/PacksForClientBattle.h"
#include "../CGameHandler.h"

namespace newHorizonsCartEffects
{
PrimaryHit preparePrimary(const CBattleInfoCallback & battle, const BattleAttackInfo & attack,
	const BattleAttack & resolved)
{
	if(!attack.defender) return {};
	const auto hit = std::ranges::find(resolved.bsa, attack.defender->unitId(), &BattleStackAttacked::stackAttacked);
	const auto * before = dynamic_cast<const battle::CUnitState *>(attack.defender);
	if(hit == resolved.bsa.end() || !before) return {};
	return primaryHit(battle, attack,
		battle::bodyHealthLoss(hit->damageAmount, before->getHealth().getTemporaryHitPoints()));
}
void applyPrimary(CGameHandler & game, const CBattleInfoCallback & battle, const PrimaryHit & prepared)
{
	const auto * target = battle.battleGetUnitByID(prepared.target);
	if(!target || !target->alive() || target->isGhost()) return;
	if(prepared.hellforge > 0)
	{
		auto state = target->acquireState();
		BattleStackAttacked hit;
		hit.attackerID = prepared.source;
		hit.stackAttacked = prepared.target;
		hit.flags = BattleStackAttacked::SPELL_EFFECT;
		hit.damageAmount = hellforgeDamage(battle, *target, prepared.hellforge);
		const battle::DamageContext context{battle::DamageClass::MAGICAL, battle::DamageOrigin::CREATURE_ABILITY};
		CStack::prepareAttacked(hit, game.getRandomGenerator(), state, false, false,
			battle::DamageProvenance::MAGICAL_CREATURE, nullptr, &context);
		StacksInjured injury;
		injury.battleID = battle.getBattle()->getBattleID();
		injury.stacks.push_back(std::move(hit));
		game.sendAndApply(injury);
	}
	target = battle.battleGetUnitByID(prepared.target);
	if(!target) return;
	auto state = target->acquireState();
	const auto * source = battle.battleGetUnitByID(prepared.source);
	// One update carries both lasting results: Venom's Poison and the Capacitor's shred.
	const bool poisoned = applyPoison(*state, prepared, source ? battle.battleGetOwner(source) : PlayerColor::CANNOT_DETERMINE);
	const bool shredded = applyCapacitor(*state, prepared);
	if(!poisoned && !shredded)
		return;
	BattleUnitsChanged changed;
	changed.battleID = battle.getBattle()->getBattleID();
	UnitChanges update(prepared.target, UnitChanges::EOperation::UPDATE);
	update.data = state->save();
	changed.changedStacks.push_back(std::move(update));
	game.sendAndApply(changed);
}
}
