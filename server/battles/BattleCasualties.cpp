/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "BattleResultProcessor.h"
#include "BattleResultCreatureState.h"
#include "../../lib/battle/CBattleInfoCallback.h"
#include "../../lib/battle/BattleInfo.h"
#include "../../lib/CCreatureHandler.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/entities/hero/FightingTroops.h"
#include "../../lib/entities/hero/HardLeadershipAdmission.h"
#include "../../lib/entities/hero/NewHorizonsFortressAdventureSpecialties.h"
#include "../../lib/entities/hero/NewHorizonsNecropolisCombatSpecialties.h"
#include "../../lib/entities/hero/NewHorizonsQuartermaster.h"
#include "../../lib/mapObjects/army/CStackInstance.h"
#include "../../lib/mapObjects/army/CCommanderInstance.h"
#include "../../lib/entities/artifact/CArtifact.h"
#include "../../lib/networkPacks/ArtifactLocation.h"
CasualtiesAfterBattle::CasualtiesAfterBattle(const CBattleInfoCallback & battle, BattleSide sideInBattle, bool wonCombat, bool heroSurvived):
	army(battle.battleGetArmyObject(sideInBattle))
{
	heroWithDeadCommander = ObjectInstanceID();
	std::set<uint32_t> gatedUnitIds;
	if(const auto * concrete = dynamic_cast<const BattleInfo *>(battle.getBattle()))
		for(const auto & gated : concrete->getSide(sideInBattle).gatedDemonicStacks)
			gatedUnitIds.insert(gated.unitId);

	PlayerColor color = battle.sideToPlayer(sideInBattle);

	auto allStacks = battle.battleGetStacksIf([color, &gatedUnitIds](const CStack * stack){

		if(gatedUnitIds.contains(stack->unitId()))
			return false;

		if (stack->summoned)//don't take into account temporary summoned stacks
			return false;

		if(stack->unitOwner() != color) //remove only our stacks
			return false;

		if (stack->isTurret())
			return false;

		return true;
	});

	// The winner's own stacks wait for Survival of the Fittest, which counts each type's fallen together.
	struct Remaining
	{
		SlotID slot;
		int currentCount;
	};
	std::vector<Remaining> remaining;
	std::vector<newHorizonsHeroes::FallenStack> fallen;
	for(const CStack * stConst : allStacks)
	{
		// Keep the historical cleanup path for ordinary stacks. For active forms,
		// project source-species casualties on a detached state so result
		// accounting cannot alter the live battle unit.
		auto originalFormState = battleResults::acquireOriginalFormState(*stConst);
		battle::CUnitState * st = originalFormState.get();
		if(!st)
			st = const_cast<CStack *>(stConst);

		logGlobal->debug("Calculating casualties for %s", stConst->nodeName());

		const auto * hero = battle.battleGetFightingHero(battle.playerToSide(color));
		if(st->unitSlot() != SlotID::WAR_MACHINES_SLOT) // a destroyed machine is never retained
			st->editHealth()->retainEternalServitude(newHorizonsHeroes::eternalServitudePercent(hero));
		st->editHealth()->takeResurrected();

		if(st->unitSlot() == SlotID::WAR_MACHINES_SLOT)
		{
			auto warMachine = st->unitType()->warMachine;

			if(warMachine == ArtifactID::NONE)
			{
				logGlobal->error("Invalid creature in war machine virtual slot. Stack: %s", stConst->nodeName());
			}
			//catapult artifact remain even if "creature" killed in siege
			else if(warMachine != ArtifactID::CATAPULT && st->getCount() <= 0)
			{
				logGlobal->debug("War machine has been destroyed");
				auto hero = dynamic_cast<const CGHeroInstance*> (army);
				// Quartermaster Recovery Teams restores a destroyed Cart and Tent after a battle the hero survives.
				const bool recovered = hero && heroSurvived && (st->isFirstAidTent() || st->isAmmoCart())
					&& newHorizonsQuartermaster::hasPerk(hero, newHorizonsQuartermaster::Perk::RecoveryTeams);
				if (hero && !recovered) // Faction Carts and Tents are variants: their slot, not the stock artifact, is lost.
					removedWarMachines.push_back (ArtifactLocation(hero->id, st->isFirstAidTent()
						? ArtifactPosition(ArtifactPosition::MACH3) : st->isAmmoCart()
						? ArtifactPosition(ArtifactPosition::MACH2) : hero->getArtPos(warMachine, true)));
				else if(!hero)
					logGlobal->error("War machine in army without hero");
			}
		}
		else if(st->unitSlot() == SlotID::SUMMONED_SLOT_PLACEHOLDER)
		{
			if(st->alive() && st->getCount() > 0)
			{
				logGlobal->debug("Permanently summoned %d units.", st->getCount());
				const CreatureID summonedType = st->creatureId();
				summoned[summonedType] += st->getCount();
			}
		}
		else if(st->unitSlot() == SlotID::COMMANDER_SLOT_PLACEHOLDER)
		{
			if (nullptr == stConst->base)
			{
				logGlobal->error("Stack with no base in commander slot. Stack: %s", stConst->nodeName());
			}
			else
			{
				auto c = dynamic_cast <const CCommanderInstance *>(stConst->base);
				if(c)
				{
					auto h = dynamic_cast <const CGHeroInstance *>(army);
					if(h && h->getCommander() == c && (st->getCount() == 0 || !st->alive()))
					{
						logGlobal->debug("Commander is dead.");
						heroWithDeadCommander = army->id; //TODO: unify commander handling
					}
				}
				else
					logGlobal->error("Stack with invalid instance in commander slot. Stack: %s", stConst->nodeName());
			}
		}
		else if(stConst->base && !army->slotEmpty(st->unitSlot()))
		{
			const int survivors = st->alive() ? static_cast<int>(st->getCount()) : 0;
			const auto * current = army->getStackPtr(st->unitSlot());
			const bool originalSlot = current == stConst->base && current->getId() == st->creatureId();
			const int restored = wonCombat && originalSlot ? newHorizonsHeroes::mendingRestoredCreatures(
				battle.battleGetFightingHero(sideInBattle), st->creatureId(),
				st->unitBaseAmount(), survivors) : 0;
			logGlobal->debug("Count: %d; base count: %d; Mending: %d", survivors, army->getStackCount(st->unitSlot()), restored);
			remaining.push_back({st->unitSlot(), static_cast<int>(army->getStackCount(st->unitSlot()))});
			fallen.push_back({st->creatureId(), wonCombat && originalSlot ? static_cast<int>(st->unitBaseAmount()) : survivors,
				survivors, restored});
		}
		else
		{
			logGlobal->warn("Unable to process stack: %s", stConst->nodeName());
		}
	}
	// Creatures that waited outside share the army's fate: they rejoin it if it survives.
	auto waiting = newHorizonsHeroes::waitingTroops(battle, sideInBattle);
	const auto fittest = wonCombat
		? newHorizonsHeroes::survivalOfTheFittestRestored(battle.battleGetFightingHero(sideInBattle), fallen)
		: std::vector<int>(fallen.size(), 0);
	for(size_t index = 0; index < remaining.size(); ++index)
	{
		int finalCount = fallen[index].survivors + fallen[index].mended + fittest[index];
		if(const auto outside = waiting.extract(remaining[index].slot); outside && heroSurvived)
			finalCount += outside.mapped();
		if(fittest[index] > 0)
			logGlobal->debug("Survival of the Fittest: %d return", fittest[index]);
		StackLocation sl(army->id, remaining[index].slot);
		if(finalCount == 0)
			newStackCounts.push_back(TStackAndItsNewCount(sl, 0));
		else if(finalCount != remaining[index].currentCount)
			newStackCounts.push_back(TStackAndItsNewCount(sl, finalCount));
	}
	// What is left are stacks of which nobody could fight.
	const auto * commander = dynamic_cast<const CGHeroInstance *>(army);
	if(!heroSurvived && commander && newHorizonsHeroes::hardLeadership::active(*commander))
		for(const auto & [slot, count] : waiting)
			newStackCounts.push_back(TStackAndItsNewCount(StackLocation(army->id, slot), 0));
}
