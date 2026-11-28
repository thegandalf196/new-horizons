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
	PrimaryHit result;
	if(!attack.equipmentChosenAttack || !attack.attacker || !attack.defender || attack.retaliation
		|| attack.secondaryAttack || attack.bracePreemptive || attack.preemptiveDamagePercent > 0
		|| attack.cleaveDamagePercent > 0 || !newHorizonsCombatSkills::isOrdinaryCreatureAttacker(attack.attacker)
		|| battle.battleGetOwner(attack.attacker) == battle.battleGetOwner(attack.defender))
		return result;
	const auto hit = std::ranges::find(resolved.bsa, attack.defender->unitId(), &BattleStackAttacked::stackAttacked);
	const auto * before = dynamic_cast<const battle::CUnitState *>(attack.defender);
	if(hit == resolved.bsa.end() || !before) return result;
	const int64_t lost = battle::bodyHealthLoss(hit->damageAmount, before->getHealth().getTemporaryHitPoints());
	if(lost <= 0) return result;
	result.source = attack.attacker->unitId();
	result.target = attack.defender->unitId();
	const auto * hero = battle.battleGetOwnerHero(attack.attacker);
	if(attack.equipmentAttackIndex == 0 && equipped(hero, FactionID::INFERNO))
		result.hellforge = fraction(lost, hellforgeBasisPoints(siege(hero)));
	if(attack.equipmentPoisonAvailable && attack.shooting && attack.physicalDamage && equipped(hero, FactionID::FORTRESS))
		result.poison = fraction(lost, venomBasisPoints(siege(hero)));
	return result;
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
		hit.damageAmount = newHorizonsMagicalAbilityDamage::adjustFireDamage(battle, *target, prepared.hellforge);
		const battle::DamageContext context{battle::DamageClass::MAGICAL, battle::DamageOrigin::CREATURE_ABILITY};
		CStack::prepareAttacked(hit, game.getRandomGenerator(), state, false, false,
			battle::DamageProvenance::MAGICAL_CREATURE, nullptr, &context);
		StacksInjured injury;
		injury.battleID = battle.getBattle()->getBattleID();
		injury.stacks.push_back(std::move(hit));
		game.sendAndApply(injury);
	}
	target = battle.battleGetUnitByID(prepared.target);
	if(prepared.poison <= 0 || !target || !newHorizonsToxicSting::livingTarget(*target)) return;
	auto state = target->acquireState();
	if(prepared.poison < newHorizonsBulwark::physicalPoisonTickDamage(state.get())) return;
	if(prepared.source > static_cast<uint32_t>(std::numeric_limits<int32_t>::max()))
		throw std::runtime_error("Equipment Poison source exceeds unit identity range");
	state->physicalPoisonBaseDamage = prepared.poison;
	state->physicalPoisonActivationsRemaining = 2;
	state->physicalPoisonSourceStackId = static_cast<int32_t>(prepared.source);
	state->physicalPoisonSpellSide = BattleSide::NONE;
	state->equipmentPoison = true;
	const auto * source = battle.battleGetUnitByID(prepared.source);
	state->physicalPoisonDescriptor = creatureAbility::nativeAffliction(creatureAbility::Native::PHYSICAL_POISON,
		creatureAbility::Family::BATTLEFIELD, source ? battle.battleGetOwner(source) : PlayerColor::CANNOT_DETERMINE);
	BattleUnitsChanged changed;
	changed.battleID = battle.getBattle()->getBattleID();
	UnitChanges update(prepared.target, UnitChanges::EOperation::UPDATE);
	update.data = state->save();
	changed.changedStacks.push_back(std::move(update));
	game.sendAndApply(changed);
}
}
