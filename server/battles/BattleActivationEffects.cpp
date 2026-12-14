/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "../../lib/spells/NewHorizonsMetamagicEffects.h"
#include "BattleActivationEffects.h"
#include "../../lib/spells/ArcaneInspirationCompletion.h"
#include "../../lib/spells/ISpellMechanics.h"
#include "BattleMaintenanceRecovery.h"
#include "BattleCreatureBurn.h"
#include "BattleElementalTides.h"
#include "../CGameHandler.h"
#include "../../lib/CStack.h"
#include "../../lib/battle/CBattleInfoCallback.h"
#include "../../lib/battle/IBattleState.h"
#include "../../lib/battle/NewHorizonsCombatSkills.h"
#include "../../lib/battle/NewHorizonsBulwark.h"
#include "../../lib/battle/NewHorizonsElementalAttunement.h"
#include "../../lib/spells/NewHorizonsMagic.h"
#include "../../lib/spells/HydrasVitalityIdentity.h"
#include "../../lib/bonuses/BonusSelector.h"
#include "../../lib/bonuses/BonusList.h"
#include "../../lib/callback/GameRandomizer.h"
#include "../../lib/networkPacks/PacksForClientBattle.h"
#include "../../lib/networkPacks/SetStackEffect.h"
#include "../../lib/battle/SupportMachineMarkers.h"
#include "../../lib/battle/resistance/DamageClassification.h"
namespace battleActivationEffects
{
namespace
{
/// Spend Regeneration marks at activation start: wounds, then eligible casualties.
void applyRegeneration(CGameHandler * gameHandler, const CBattleInfoCallback & battle, const CStack * creatureStack,
	std::shared_ptr<battle::CUnitState> & state)
{
	if(!creatureStack->alive() || !state || state->regenerationPendingMicroHealth <= 0)
		return;
	const auto restored = state->spendRegenerationMarks();
	const int64_t healing = restored.healedHealthPoints;

	UnitChanges update(state->unitId(), UnitChanges::EOperation::UPDATE);
	update.data = state->save();
	update.healthDelta = healing;
	BattleUnitsChanged changed;
	changed.battleID = battle.getBattle()->getBattleID();
	changed.changedStacks.push_back(std::move(update));
	gameHandler->sendAndApply(changed);

	if(healing > 0)
	{
		BattleLogMessage message;
		message.battleID = battle.getBattle()->getBattleID();
		MetaString line;
		line.appendRawString("Regeneration restores %s ");
		creatureStack->addNameReplacement(line, creatureStack->getCount());
		line.appendNumber(healing);
		line.appendRawString(" Health.");
		if(restored.resurrectedCount > 0)
		{
			line.appendRawString(" Creatures restored: ");
			line.appendNumber(restored.resurrectedCount);
			line.appendRawString(".");
		}
		message.lines.push_back(std::move(line));
		gameHandler->sendAndApply(message);
	}
}
void applyExistingRecovery(CGameHandler * gameHandler, const CBattleInfoCallback & battle, const CStack * creatureStack,
	const CGHeroInstance * hero, std::shared_ptr<battle::CUnitState> & state)
{
	if(state)
	{
		const int64_t pendingPhysicalDamage = state->veteranPhysicalDamageSinceActivation;
		const int64_t healing = newHorizonsCombatSkills::applyVeteran(state.get(), hero);
		if(pendingPhysicalDamage > 0 || healing > 0)
		{
			UnitChanges update(state->unitId(), UnitChanges::EOperation::UPDATE);
			update.data = state->save();
			update.healthDelta = healing;
			BattleUnitsChanged changed;
			changed.battleID = battle.getBattle()->getBattleID();
			changed.changedStacks.push_back(std::move(update));
			gameHandler->sendAndApply(changed);

			if(healing > 0)
			{
				BattleLogMessage message;
				message.battleID = battle.getBattle()->getBattleID();
				MetaString line;
				line.appendRawString("Veteran restores %s ");
				creatureStack->addNameReplacement(line, creatureStack->getCount());
				line.appendNumber(healing);
				line.appendRawString(" Health.");
				message.lines.push_back(std::move(line));
				gameHandler->sendAndApply(message);
			}
		}
	}
	applyRegeneration(gameHandler, battle, creatureStack, state);
	const auto hydrasVitalityMarker = newHorizonsMagic::hydrasVitalitySource(battle.getBattle()->getMagicRules())
		.And(Selector::type()(BonusType::HP_REGENERATION));
	if(creatureStack->alive() && state
		&& state->getHealth().isCapacityHealthTracking()
		&& creatureStack->hasBonus(hydrasVitalityMarker))
	{
		const int64_t healing = state->consumeCapacityRegeneration();
		UnitChanges update(state->unitId(), UnitChanges::EOperation::UPDATE);
		update.data = state->save();
		update.healthDelta = healing;
		BattleUnitsChanged changed;
		changed.battleID = battle.getBattle()->getBattleID();
		changed.changedStacks.push_back(std::move(update));
		gameHandler->sendAndApply(changed);

		if(healing > 0)
		{
			BattleLogMessage message;
			message.battleID = battle.getBattle()->getBattleID();
			MetaString line;
			line.appendRawString("Hydra's Vitality restores %s ");
			creatureStack->addNameReplacement(line, creatureStack->getCount());
			line.appendNumber(healing);
			line.appendRawString(" Health.");
			message.lines.push_back(std::move(line));
			gameHandler->sendAndApply(message);
		}
	}
}
void applyPhysicalPoison(CGameHandler * gameHandler, const CBattleInfoCallback & battle, const CStack * creatureStack,
	std::shared_ptr<battle::CUnitState> & state)
{
	const int64_t rawPoisonTick = newHorizonsBulwark::physicalPoisonTickDamage(state.get());
	int64_t poisonTick = rawPoisonTick;
	if(state && (state->physicalPoisonSpellOrigin() == BattleSide::ATTACKER
		|| state->physicalPoisonSpellOrigin() == BattleSide::DEFENDER))
		poisonTick = newHorizonsMetamagic::spellDamage(poisonTick, nullptr, battle, creatureStack,
			battle.sideToPlayer(state->physicalPoisonSpellOrigin()), false);
	if(state && rawPoisonTick > 0)
		poisonTick = newHorizonsElementalAttunement::stoneboundPhysicalDamage(poisonTick,
			state->elementalAttunementPassives().physicalReductionBasisPoints);
	if(creatureStack->alive() && state && rawPoisonTick > 0)
	{
		const int64_t guardianSpiritBefore = state->guardianSpiritHitPoints;
		const auto poisonSourceStackId = state->physicalPoisonSourceStackId;
		const auto spellOrigin = state->physicalPoisonSpellOrigin();
		newHorizonsBulwark::advancePhysicalPoison(state.get());
		BattleStackAttacked hit;
		hit.attackerID = poisonSourceStackId >= 0
			? static_cast<ui32>(poisonSourceStackId) : creatureStack->unitId();
		hit.stackAttacked = creatureStack->unitId();
		hit.damageAmount = poisonTick;
		// A Cart or Tent never loses a hit marker to damage over time.
		const battle::DamageContext tick{battle::DamageClass::PHYSICAL, battle::DamageOrigin::PERIODIC};
		CStack::prepareAttacked(hit, gameHandler->getRandomGenerator(), state, battle::damageKind(tick), false, false, battle::DamageProvenance::PHYSICAL_CREATURE,
			nullptr, supportMachineMarkers::isMarkerMachine(*creatureStack) ? &tick : nullptr);
		const int64_t guardianSpiritAbsorbed = std::max<int64_t>(
			0, guardianSpiritBefore - state->guardianSpiritHitPoints);
		const int64_t guardianSpiritOverflow = guardianSpiritAbsorbed > 0
			? std::max<int64_t>(0, poisonTick - guardianSpiritAbsorbed) : 0;
		if(!state->alive())
		{
			newHorizonsBulwark::clearPhysicalPoison(state.get());
			hit.newState.data = state->save();
		}
		StacksInjured injury;
		injury.battleID = battle.getBattle()->getBattleID();
		injury.stacks.push_back(hit);
		gameHandler->sendAndApply(injury);
		arcaneInspiration::publishSpellDamage(*gameHandler->spellEnv, battle, spellOrigin, injury.stacks);

		if(hit.damageAmount > 0 || guardianSpiritAbsorbed > 0)
		{
			BattleLogMessage message;
			message.battleID = battle.getBattle()->getBattleID();
			MetaString line;
			if(guardianSpiritAbsorbed > 0)
			{
				line.appendRawString("Physical Poison hits %s; Guardian Spirit absorbs ");
				creatureStack->addNameReplacement(line, creatureStack->getCount());
				line.appendNumber(guardianSpiritAbsorbed);
				line.appendRawString(" physical damage");
				if(guardianSpiritOverflow > 0)
				{
					line.appendRawString(" and ");
					line.appendNumber(guardianSpiritOverflow);
					line.appendRawString(" damage passes through.");
				}
				else
					line.appendRawString("; no damage passes through.");
			}
			else
			{
				line.appendRawString("%s suffers ");
				creatureStack->addNameReplacement(line, creatureStack->getCount());
				line.appendNumber(hit.damageAmount);
				line.appendRawString(" physical Poison damage.");
			}
			message.lines.push_back(std::move(line));
			gameHandler->sendAndApply(message);
		}
		state = creatureStack->acquireState();
	}
}
void applyBulwarkCleanup(CGameHandler * gameHandler, const CBattleInfoCallback & battle, const CStack * creatureStack,
	const CGHeroInstance * hero, std::shared_ptr<battle::CUnitState> & state)
{
	if(state && state->bulwarkMireGripApplied)
	{
		const int skillId = SecondarySkill::decode(std::string(newHorizonsBulwark::SKILL_ID));
		const auto sourceId = BonusSourceID(SecondarySkill(skillId));
		const auto penalties = creatureStack->getAllBonuses(Selector::source(BonusSource::OTHER, sourceId));
		if(penalties && !penalties->empty())
		{
			std::vector<Bonus> toRemove;
			toRemove.reserve(penalties->size());
			for(const auto & bonus : *penalties)
				toRemove.push_back(*bonus);
			SetStackEffect remove;
			remove.battleID = battle.getBattle()->getBattleID();
			remove.toRemove.emplace_back(creatureStack->unitId(), std::move(toRemove));
			gameHandler->sendAndApply(remove);
		}
		state->bulwarkMireGripApplied = false;
		UnitChanges update(state->unitId(), UnitChanges::EOperation::UPDATE);
		update.data = state->save();
		BattleUnitsChanged changed;
		changed.battleID = battle.getBattle()->getBattleID();
		changed.changedStacks.push_back(std::move(update));
		gameHandler->sendAndApply(changed);
	}
	if(creatureStack->alive() && state && state->bulwarkDefendPhysicalDamage > 0
		&& newHorizonsBulwark::hasSwampRenewal(hero))
	{
		const int64_t healing = newHorizonsBulwark::applySwampRenewal(state.get(), hero);

		UnitChanges update(state->unitId(), UnitChanges::EOperation::UPDATE);
		update.data = state->save();
		update.healthDelta = healing;
		BattleUnitsChanged changed;
		changed.battleID = battle.getBattle()->getBattleID();
		changed.changedStacks.push_back(std::move(update));
		gameHandler->sendAndApply(changed);

		if(healing > 0)
		{
			BattleLogMessage message;
			message.battleID = battle.getBattle()->getBattleID();
			MetaString line;
			line.appendRawString("Swamp Renewal restores %s ");
			creatureStack->addNameReplacement(line, creatureStack->getCount());
			line.appendNumber(healing);
			line.appendRawString(" Health.");
			message.lines.push_back(std::move(line));
			gameHandler->sendAndApply(message);
		}
	}
}
}
void apply(CGameHandler * gameHandler, const CBattleInfoCallback & battle, const battle::Unit * stack, BattleUnitTurnReason reason)
{
	const auto * creatureStack = dynamic_cast<const CStack *>(stack);
	if(!creatureStack)
		return;
	const auto * hero = battle.battleGetOwnerHero(creatureStack);
	auto state = creatureStack->acquireState();
	applyExistingRecovery(gameHandler, battle, creatureStack, hero, state);
	if(battleMaintenanceRecovery::onActivation(*gameHandler, battle, *creatureStack, reason))
		state = creatureStack->acquireState();
	applyPhysicalPoison(gameHandler, battle, creatureStack, state);
	if(battleCreatureBurn::onActivation(*gameHandler, battle, *creatureStack, reason))
		state = creatureStack->acquireState();
	applyBulwarkCleanup(gameHandler, battle, creatureStack, hero, state);
	battleElementalTides::onActivation(*gameHandler, battle, *creatureStack);
}
}
