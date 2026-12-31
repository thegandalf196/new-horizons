/*
 * BattleProcessor.cpp, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#include "StdInc.h"
#include "../../lib/battle/SupportMachineMarkers.h"
#include "../../lib/battle/TimedEffectValueTransitions.h"
#include "BattleProcessor.h"
#include "ItemFallenEnemies.h"
#include "../../lib/entities/creature/NewHorizonsRecruitmentTraining.h"
#include "../../lib/entities/creature/NewHorizonsMusterRules.h"
#include "../../lib/battle/NewHorizonsOffense.h"

#include "BattleActionProcessor.h"
#include "BattleFlowProcessor.h"
#include "BattleResultProcessor.h"

#include "../CGameHandler.h"
#include "../processors/TournamentProcessor.h"
#include "../queries/QueriesProcessor.h"
#include "../queries/BattleQueries.h"

#include "../../lib/CStack.h"
#include "../../lib/CPlayerState.h"
#include "../../lib/TerrainHandler.h"
#include "../../lib/battle/CBattleInfoCallback.h"
#include "../../lib/battle/NewHorizonsPuppetMaster.h"
#include "../../lib/battle/CObstacleInstance.h"
#include "../../lib/battle/BattleInfo.h"
#include "../../lib/battle/BattleLayout.h"
#include "../../lib/battle/HeroCommand.h"
#include "../../lib/battle/OpeningStance.h"
#include "../../lib/bonuses/BonusSelector.h"
#include "../../lib/entities/building/TownFortifications.h"
#include "../../lib/gameState/CGameState.h"
#include "../../lib/mapping/CMap.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/mapObjects/CGTownInstance.h"
#include "../../lib/modding/IdentifierStorage.h"
#include "../../lib/networkPacks/PacksForClient.h"
#include "../../lib/networkPacks/PacksForClientBattle.h"
#include "../../lib/networkPacks/SetStackEffect.h"
#include "../../lib/CPlayerState.h"
#include "../../lib/spells/CSpell.h"
#include <vstd/RNG.h>

bool BattleProcessor::tryForcedDisplacement(const BattleID & battleID, uint32_t unitId,
	const BattleHex & destination, BattleDisplacementCause cause)
{
	auto * battle = gameHandler->gameState().getBattle(battleID);
	const auto * unit = battle ? battle->battleGetUnitByID(unitId) : nullptr;
	if(!battle || !battle->battleCanForciblyDisplace(unit, destination, cause))
		return false;
	BattleStackMoved movement;
	movement.battleID = battleID;
	movement.stack = unitId;
	movement.tilesToMove.insert(destination);
	movement.displacementCause = cause;
	movement.teleporting = true; // Instant presentation does not classify gameplay provenance.
	gameHandler->sendAndApply(movement);
	return true;
}

bool BattleProcessor::resolveForcedDisplacementSteps(const BattleID & battleID, uint32_t unitId,
	const BattleHex & destination, BattleDisplacementCause cause)
{
	auto * battle = gameHandler->gameState().getBattle(battleID);
	const CStack * unit = battle ? battle->battleGetStackByID(unitId) : nullptr;
	if(!battle || !unit)
		return false;
	return actionsProcessor->resolveForcedDisplacementSteps(*battle, unit, destination, cause);
}

bool BattleProcessor::resolveOpportunityAttacksOnLeave(const BattleID & battleID, uint32_t moverId,
	BattleHex from, BattleHex to, std::set<uint32_t> & alreadyStruck)
{
	auto * battle = gameHandler->gameState().getBattle(battleID);
	const CStack * mover = battle ? battle->battleGetStackByID(moverId) : nullptr;
	if(!battle || !mover)
		return true;
	return actionsProcessor->resolveOpportunityAttacksOnLeave(*battle, mover, from, to, alreadyStruck, false);
}

BattleProcessor::BattleProcessor(CGameHandler * gameHandler)
	: gameHandler(gameHandler)
	, actionsProcessor(std::make_unique<BattleActionProcessor>(this, gameHandler))
	, flowProcessor(std::make_unique<BattleFlowProcessor>(this, gameHandler))
	, resultProcessor(std::make_unique<BattleResultProcessor>(gameHandler))
{
}

BattleProcessor::~BattleProcessor() = default;

bool BattleProcessor::resolveAdverseCombatRoll(const BattleID & battleID, BattleSide affectedSide,
	bool stochastic, bool adverseOnTrue, const std::function<bool()> & draw)
{
	const auto * battle = gameHandler->gameState().getBattle(battleID);
	if(!battle)
		throw std::runtime_error("Adverse combat roll references a missing battle");
	const bool firstResult = draw();
	if(affectedSide != BattleSide::ATTACKER && affectedSide != BattleSide::DEFENDER)
		return firstResult;
	auto state = battle->getAdverseCombatRerollState(affectedSide);
	if(!state.consume(stochastic, firstResult == adverseOnTrue))
		return firstResult;

	BattleAdverseRerollStateChanged changed;
	changed.battleID = battleID;
	changed.side = affectedSide;
	changed.state = state;
	gameHandler->sendAndApply(changed);

	BattleLogMessage feedback;
	feedback.battleID = battleID;
	MetaString line;
	if(const auto * hero = battle->getSideHero(affectedSide))
	{
		line.appendTextID(hero->getNameTextID());
		line.appendRawString(": ");
	}
	line.appendRawString("Twist of Fate rerolls an adverse combat result once. The reroll is final.");
	feedback.lines.push_back(std::move(line));
	gameHandler->sendAndApply(feedback);
	return draw();
}

void BattleProcessor::engageIntoBattle(PlayerColor player)
{
	//notify interfaces
	PlayerBlocked pb;
	pb.player = player;
	pb.reason = PlayerBlocked::UPCOMING_BATTLE;
	pb.startOrEnd = PlayerBlocked::BLOCKADE_STARTED;
	gameHandler->sendAndApply(pb);
}

void BattleProcessor::restartBattle(const BattleID & battleID, const CArmedInstance *army1, const CArmedInstance *army2, int3 tile,
								const CGHeroInstance *hero1, const CGHeroInstance *hero2, const BattleLayout & layout, const CGTownInstance *town)
{
	auto battle = gameHandler->gameState().getBattle(battleID);
	const auto preservedTraining = battle->trainingEntrySnapshot;
	const BattleField preservedBattlefield = battle->battlefieldType;
	BattleSideArray<int32_t> preservedFirstRoundMoraleModifiers{};
	for(const auto side : {BattleSide::ATTACKER, BattleSide::DEFENDER})
		preservedFirstRoundMoraleModifiers[side] = battle->getSide(side).firstRoundMoraleModifier;

	auto attackerQuery = gameHandler->queries->topQuery(battle->getSide(BattleSide::ATTACKER).color);
	auto * lastBattleQuery = gameHandler->queries->queryAs<CBattleQuery>(attackerQuery);
	if(!lastBattleQuery)
	{
		auto defenderPlayer = battle->getSide(BattleSide::DEFENDER).color;
		if(defenderPlayer.isValidPlayer())
		{
			auto defenderQuery = gameHandler->queries->topQuery(defenderPlayer);
			lastBattleQuery = gameHandler->queries->queryAs<CBattleQuery>(defenderQuery);
		}
	}

	assert(lastBattleQuery);

	//existing battle query for retying auto-combat
	if(lastBattleQuery)
	{
		lastBattleQuery->result = std::nullopt;

		assert(lastBattleQuery->belligerents[BattleSide::ATTACKER] == battle->getSideArmy(BattleSide::ATTACKER));
		assert(lastBattleQuery->belligerents[BattleSide::DEFENDER] == battle->getSideArmy(BattleSide::DEFENDER));
	}

	BattleCancelled bc;
	bc.battleID = battleID;
	gameHandler->sendAndApply(bc);

	startBattle(army1, army2, tile, hero1, hero2, layout, town, true,
		preservedFirstRoundMoraleModifiers, preservedTraining, preservedBattlefield);
}

void BattleProcessor::startBattle(const CArmedInstance *army1, const CArmedInstance *army2, int3 tile,
								const CGHeroInstance *hero1, const CGHeroInstance *hero2, const BattleLayout & layout,
								const CGTownInstance *town, bool restarted,
								std::optional<BattleSideArray<int32_t>> preservedFirstRoundMoraleModifiers,
	std::optional<newHorizonsTraining::Batch> preservedTraining,
	std::optional<BattleField> preservedBattlefield)
{
	assert(gameHandler->gameState().getBattle(army1->getOwner()) == nullptr);
	assert(gameHandler->gameState().getBattle(army2->getOwner()) == nullptr);

	BattleSideArray<const CArmedInstance *> armies{army1, army2};
	BattleSideArray<const CGHeroInstance*>heroes{hero1, hero2};

	auto battleID = setupBattle(tile, armies, heroes, layout, town,
		preservedFirstRoundMoraleModifiers, preservedTraining, preservedBattlefield); //initializes stacks, places creatures on battlefield, blocks and informs player interfaces

	const auto * battle = gameHandler->gameState().getBattle(battleID);
	assert(battle);

	//add battle bonuses based from player state only when attacks neutral creatures
	const auto * attackerInfo = gameHandler->gameInfo().getPlayerState(army1->getOwner(), false);
	if(attackerInfo && !army2->getOwner().isValidPlayer())
	{
		for(const auto & bonus : attackerInfo->battleBonuses)
		{
			GiveBonus giveBonus(GiveBonus::ETarget::OBJECT);
			giveBonus.id = hero1->id;
			giveBonus.bonus = bonus;
			gameHandler->sendAndApply(giveBonus);
		}
	}

	auto attackerQuery = gameHandler->queries->topQuery(battle->getSide(BattleSide::ATTACKER).color);
	auto * topBattleQuery = gameHandler->queries->queryAs<CBattleQuery>(attackerQuery);
	if(!topBattleQuery && battle->getSide(BattleSide::DEFENDER).color.isValidPlayer())
	{
		auto defenderQuery = gameHandler->queries->topQuery(battle->getSide(BattleSide::DEFENDER).color);
		topBattleQuery = gameHandler->queries->queryAs<CBattleQuery>(defenderQuery);
	}
	if (topBattleQuery)
	{
		topBattleQuery->battleID = battleID;
	}
	else
	{
		auto newBattleQuery = std::make_shared<CBattleQuery>(gameHandler, battle);
		gameHandler->queries->addQuery(newBattleQuery);
	}

	if (!restarted && !battle->tournamentFight)
	{
		tryLearnEnemySpellsPreBattle(battle, BattleSide::ATTACKER);
		tryLearnEnemySpellsPreBattle(battle, BattleSide::DEFENDER);
	}

	flowProcessor->onBattleStarted(*battle);
}

void BattleProcessor::tryLearnEnemySpellsPreBattle(const BattleInfo * battle, BattleSide side)
{
	const auto * learner = battle->battleGetFightingHero(side);
	const auto * enemy = battle->battleGetFightingHero(battle->otherSide(side));

	if(!learner || !enemy || !learner->hasSpellbook())
		return;

	const auto eagleEyeLevel = learner->valOfBonuses(BonusType::LEARN_BATTLE_SPELL_LEVEL_LIMIT_PRE_BATTLE);
	if(eagleEyeLevel <= 0)
		return;

	const auto eagleEyeChance = learner->valOfBonuses(BonusType::LEARN_BATTLE_SPELL_CHANCE_PRE_BATTLE);
	if(eagleEyeChance <= 0)
		return;

	ChangeSpells learnedSpells;
	learnedSpells.eagleEyeBonus = true;
	learnedSpells.learn = true;
	learnedSpells.hid = learner->id;

	for(const auto spellID : enemy->getSpellsInSpellbook())
	{
		const auto * spell = spellID.toSpell();
		if(!spell)
			continue;

		if(learner->getSpellLevel(spell) <= eagleEyeLevel && learner->canLearnSpell(spell)
			&& gameHandler->getRandomGenerator().nextInt(99) < eagleEyeChance)
			learnedSpells.spells.insert(spell->getId());
	}

	if(!learnedSpells.spells.empty())
		gameHandler->sendAndApply(learnedSpells);
}

void BattleProcessor::startBattle(const CArmedInstance *army1, const CArmedInstance *army2)
{
	startBattle(army1, army2, army2->visitablePos(),
		army1->ID == Obj::HERO ? dynamic_cast<const CGHeroInstance*>(army1) : nullptr,
		army2->ID == Obj::HERO ? dynamic_cast<const CGHeroInstance*>(army2) : nullptr,
		BattleLayout::createDefaultLayout(gameHandler->gameInfo(), army1, army2),
		nullptr);
}

BattleID BattleProcessor::setupBattle(int3 tile, BattleSideArray<const CArmedInstance *> armies,
	BattleSideArray<const CGHeroInstance *> heroes, const BattleLayout & layout, const CGTownInstance *town,
	std::optional<BattleSideArray<int32_t>> preservedFirstRoundMoraleModifiers,
	std::optional<newHorizonsTraining::Batch> preservedTraining,
	std::optional<BattleField> preservedBattlefield)
{
	const auto & t = *gameHandler->gameInfo().getTile(tile);
	TerrainId terrain = t.getTerrainID();

	BattleField battlefieldType = gameHandler->gameState().battleGetBattlefieldType(tile, gameHandler->getRandomGenerator());

	// The battle may take place on a terrain dictated by an object rather than the map tile:
	// a town siege uses the town's native terrain, and objects such as an abandoned mine can
	// force e.g. subterranean terrain. In that case the battlefield is the object's fixed one if it
	// defines one, otherwise it is selected from that terrain - keeping terrain, battlefield and
	// obstacles consistent.
	// A town's battle terrain is dictated only through the explicit 'town' parameter; a null town
	// means an outside/field battle that uses the map tile terrain, so the town object sitting on
	// the battle tile must be ignored here.
	const CGObjectInstance * topObject = nullptr;
	if (!town && !t.visitableObjects.empty())
	{
		const auto * tileObject = gameHandler->gameInfo().getObjInstance(t.visitableObjects.front());
		if (tileObject && tileObject->ID != Obj::TOWN)
			topObject = tileObject;
	}

	TerrainId forcedTerrain = town ? town->getBattleTerrain() : (topObject ? topObject->getBattleTerrain() : TerrainId::NONE);

	if (forcedTerrain != TerrainId::NONE)
	{
		terrain = forcedTerrain;
		BattleField forcedBattlefield = topObject ? topObject->getBattlefield() : BattleField::NONE;
		if (forcedBattlefield != BattleField::NONE)
			battlefieldType = forcedBattlefield; // object defines a fixed battlefield explicitly
		else
		{
			const TerrainType * terrainData = LIBRARY->terrainTypeHandler->getById(terrain);
			battlefieldType = BattleField(*RandomGeneratorUtil::nextItem(terrainData->battleFields, gameHandler->getRandomGenerator()));
		}
	}
	else if (gameHandler->gameState().getMap().isCoastalTile(tile)) //coastal tile is always ground
		terrain = ETerrainId::SAND;
	else if (heroes[BattleSide::ATTACKER] && heroes[BattleSide::ATTACKER]->inBoat() && heroes[BattleSide::DEFENDER] && heroes[BattleSide::DEFENDER]->inBoat())
		battlefieldType = BattleField(*LIBRARY->identifiers()->getIdentifier("core", "battlefield.ship_to_ship"));

	// The battlefield is drawn at random among those of the terrain. A replay keeps the first one.
	if(preservedBattlefield)
		battlefieldType = *preservedBattlefield;

	//send info about battles
	BattleStart bs;
	bs.info = BattleInfo::setupBattle(&gameHandler->gameInfo(), tile, terrain, battlefieldType, armies, heroes, layout, town);
	// A person sets the opening stance in the hero window; the computer chooses it for each battle.
	for(const auto side : {BattleSide::ATTACKER, BattleSide::DEFENDER})
	{
		const auto * player = heroes[side] ? gameHandler->gameState().getPlayerState(heroes[side]->tempOwner, false) : nullptr;
		if(player && !player->isHuman())
			bs.info->setOpeningStance(side, openingStance::choose(*bs.info, side));
	}
	const auto trainingCalendar = gameHandler->gameInfo().getCalendar();
	if(preservedTraining && !preservedTraining->empty())
	{
		bs.info->trainingEntrySnapshot = *preservedTraining;
		bs.trainingReplay = true;
		newHorizonsTraining::addEntryBonuses(*bs.info, trainingCalendar.getCurrentDay(),
			newHorizonsMuster::absoluteWeek(trainingCalendar.getCurrentDay(), trainingCalendar.getDaysInWeek()));
	}
	else
		bs.trainingEntry = bs.info->trainingEntrySnapshot;
	if(preservedFirstRoundMoraleModifiers)
	{
		for(const auto side : {BattleSide::ATTACKER, BattleSide::DEFENDER})
			bs.info->getSide(side).firstRoundMoraleModifier = (*preservedFirstRoundMoraleModifiers)[side];
	}
	bs.battleID = gameHandler->gameState().nextBattleID;

	engageIntoBattle(bs.info->getSide(BattleSide::ATTACKER).color);
	engageIntoBattle(bs.info->getSide(BattleSide::DEFENDER).color);

	auto attackerQuery = gameHandler->queries->topQuery(bs.info->getSide(BattleSide::ATTACKER).color);
	auto * topBattleQuery = gameHandler->queries->queryAs<CBattleQuery>(attackerQuery);
	bool isDefenderHuman = bs.info->getSide(BattleSide::DEFENDER).color.isValidPlayer() && gameHandler->gameInfo().getPlayerState(bs.info->getSide(BattleSide::DEFENDER).color)->isHuman();
	if(!topBattleQuery && isDefenderHuman)
	{
		auto defenderQuery = gameHandler->queries->topQuery(bs.info->getSide(BattleSide::DEFENDER).color);
		topBattleQuery = gameHandler->queries->queryAs<CBattleQuery>(defenderQuery);
	}

	bool isAttackerHuman = gameHandler->gameInfo().getPlayerState(bs.info->getSide(BattleSide::ATTACKER).color)->isHuman();

	bool onlyOnePlayerHuman = isDefenderHuman != isAttackerHuman;
	bs.info->tournamentFight = gameHandler->tournament->isFighting();
	bs.info->replayAllowed = topBattleQuery == nullptr && onlyOnePlayerHuman;

	gameHandler->sendAndApply(bs);

	// A setup snapshot is now accepted and visible to both clients. Consume only
	// the originating hero state after that acceptance; retries instead receive
	// the captured side snapshot above and must not consume again.
	if(!preservedFirstRoundMoraleModifiers)
	{
		const auto currentDay = gameHandler->gameInfo().getCalendar().getCurrentDay();
		for(const auto side : {BattleSide::ATTACKER, BattleSide::DEFENDER})
		{
			const auto * hero = heroes[side];
			if(!hero || currentDay < 0 || hero->getNewHorizonsForcedMarchPenaltyDay() != currentDay)
				continue;

			SetNewHorizonsForcedMarchState state;
			state.heroID = hero->id;
			state.lastUseDay = hero->getNewHorizonsForcedMarchLastUseDay();
			state.penaltyDay = -1;
			gameHandler->sendAndApply(state);
		}
	}

	return bs.battleID;
}

bool BattleProcessor::checkBattleStateChanges(const CBattleInfoCallback & battle)
{
	//check if drawbridge state need to be changes
	if (battle.battleGetFortifications().wallsHealth > 0)
		updateGateState(battle);

	if (resultProcessor->battleIsEnding(battle))
		return true;

	itemFallenEnemies::settle(*gameHandler, battle);

	//check if battle ended
	if (auto result = battle.battleIsFinished())
	{
		setBattleResult(battle, EBattleResult::NORMAL, *result);
		return true;
	}

	return false;
}

void BattleProcessor::updateGateState(const CBattleInfoCallback & battle)
{
	// GATE_BRIDGE - leftmost tile, located over moat
	// GATE_OUTER - central tile, mostly covered by gate image
	// GATE_INNER - rightmost tile, inside the walls

	// GATE_OUTER or GATE_INNER:
	// - if defender moves unit on these tiles, bridge will open
	// - if there is a creature (dead or alive) on these tiles, bridge will always remain open
	// - blocked to attacker if bridge is closed

	// GATE_BRIDGE
	// - if there is a unit or corpse here, bridge can't open (and can't close in fortress)
	// - if Force Field is cast here, bridge can't open (but can close, in any town)
	// - deals moat damage to attacker if bridge is closed (fortress only)

	bool hasForceFieldOnBridge = !battle.battleGetAllObstaclesOnPos(BattleHex(BattleHex::GATE_BRIDGE), true).empty();
	bool hasStackAtGateInner   = battle.battleGetUnitByPos(BattleHex(BattleHex::GATE_INNER), false) != nullptr;
	bool hasStackAtGateOuter   = battle.battleGetUnitByPos(BattleHex(BattleHex::GATE_OUTER), false) != nullptr;
	bool hasStackAtGateBridge  = battle.battleGetUnitByPos(BattleHex(BattleHex::GATE_BRIDGE), false) != nullptr;
	bool hasWideMoat           = vstd::contains_if(battle.battleGetAllObstaclesOnPos(BattleHex(BattleHex::GATE_BRIDGE), false), [](const std::shared_ptr<const CObstacleInstance> & obst)
	{
		return obst->obstacleType == CObstacleInstance::MOAT;
	});

	BattleUpdateGateState db;
	db.state = battle.battleGetGateState();
	db.battleID = battle.getBattle()->getBattleID();

	if (battle.battleGetWallState(EWallPart::GATE) == EWallState::DESTROYED)
	{
		db.state = EGateState::DESTROYED;
	}
	else if (db.state == EGateState::OPENED)
	{
		bool hasStackOnLongBridge = hasStackAtGateBridge && hasWideMoat;
		bool gateCanClose = !hasStackAtGateInner && !hasStackAtGateOuter && !hasStackOnLongBridge;

		if (gateCanClose)
			db.state = EGateState::CLOSED;
		else
			db.state = EGateState::OPENED;
	}
	else // CLOSED or BLOCKED
	{
		bool gateBlocked = hasForceFieldOnBridge || hasStackAtGateBridge;

		if (gateBlocked)
			db.state = EGateState::BLOCKED;
		else
			db.state = EGateState::CLOSED;
	}

	if (db.state != battle.battleGetGateState())
		gameHandler->sendAndApply(db);
}

bool BattleProcessor::makePlayerBattleAction(const BattleID & battleID, PlayerColor player, const BattleAction &ba)
{
	const auto * battle = gameHandler->gameState().getBattle(battleID);

	if (!battle)
		return false;

	const auto activeStackID = battle->getActiveStackID();
	if(battle->getCrisisCommandState().choice() && ba.actionType == EActionType::NO_ACTION
		&& flowProcessor->declineCrisisCommand(*battle, player, ba))
		return true;
	BattleAction effectiveAction = ba;
	bool masterGateActivationContinuation = false;
	bool result = actionsProcessor->makePlayerBattleAction(*battle, player, ba, &effectiveAction,
		&masterGateActivationContinuation);
	if(!result)
	{
		const auto * actor = ba.isUnitAction() ? battle->battleGetStackByID(ba.stackNumber, false) : nullptr;
		logGlobal->error("Refused battle action of %s: %s", actor ? actor->nodeName() : std::string("the hero"), ba.toString());
		// A rejected action never crossed the authoritative action boundary. In
		// particular, do not let a failed hero spell release Time Stop or let a
		// failed stopped-stack request advance the queue a second time.
		returnControlAfterRejectedAction(battleID, activeStackID, ba);
		return false;
	}
	const auto * updatedBattle = gameHandler->gameState().getBattle(battleID);
	const auto * updatedStack = updatedBattle && effectiveAction.stackNumber >= 0
		? updatedBattle->battleGetStackByID(effectiveAction.stackNumber, false) : nullptr;
	const auto * rangedFollowUpStack = updatedBattle ? updatedBattle->battleActiveUnit() : nullptr;
	const bool rangedAttackContinuation = result && updatedBattle && rangedFollowUpStack
		&& updatedBattle->battleCanTakeRangedFollowUp(rangedFollowUpStack);
	const bool pursuitActivationContinuation = result
		&& (effectiveAction.actionType == EActionType::WALK_AND_ATTACK
			|| effectiveAction.actionType == EActionType::SHOOT || effectiveAction.actionType == EActionType::NO_ACTION)
		&& updatedStack && (updatedStack->pursuitMovementRemaining > 0 || updatedStack->dreadCavalryState.pending);
	const bool postMoveContinuation = result
		&& effectiveAction.actionType == EActionType::WALK
		&& updatedStack && !updatedStack->armorerLastStandEndedActivation && updatedStack->hasMovedThisActivation();
	if(!masterGateActivationContinuation && !pursuitActivationContinuation && !postMoveContinuation && !rangedAttackContinuation)
		expireStackActivationBonuses(battleID, effectiveAction);
	if (gameHandler->gameState().getBattle(battleID) != nullptr && !resultProcessor->battleIsEnding(*battle))
		flowProcessor->onActionMade(*battle, effectiveAction, masterGateActivationContinuation,
			pursuitActivationContinuation || postMoveContinuation, rangedAttackContinuation);
	return result;
}

void BattleProcessor::cheatBattleVictory(PlayerColor player)
{
	auto * battle = gameHandler->gameState().getBattle(player);
	if(!battle || resultProcessor->battleIsEnding(*battle))
		return;

	const BattleSide winningSide = battle->playerToSide(player);
	if(winningSide != BattleSide::ATTACKER && winningSide != BattleSide::DEFENDER)
		return;

	BattleUnitsChanged killedUnits;
	killedUnits.battleID = battle->getBattleID();

	for(const CStack * stack : battle->battleGetAllStacks(true))
	{
		if(stack->unitSide() == winningSide || !stack->alive())
			continue;

		auto state = stack->acquireState();
		const int64_t damage = supportMachineMarkers::destroy(*state);

		UnitChanges info(stack->unitId(), UnitChanges::EOperation::UPDATE);
		info.data = state->save();
		info.healthDelta = -damage;
		killedUnits.changedStacks.push_back(info);
	}

	if(!killedUnits.changedStacks.empty())
		gameHandler->sendAndApply(killedUnits);

	setBattleResult(*battle, EBattleResult::NORMAL, winningSide);
}

void BattleProcessor::setBattleResult(const CBattleInfoCallback & battle, EBattleResult resultType, BattleSide victoriusSide)
{
	resultProcessor->setBattleResult(battle, resultType, victoriusSide);
	resultProcessor->endBattle(battle);
}

bool BattleProcessor::makeAutomaticBattleAction(const CBattleInfoCallback & battle, const BattleAction &ba)
{
	const BattleID battleID = battle.getBattle()->getBattleID();
	const bool result = actionsProcessor->makeAutomaticBattleAction(battle, ba);
	if(result)
	{
		expireStackActivationBonuses(battleID, ba);
		flowProcessor->onAutomaticUnitActionCompleted(battleID, ba);
	}
	return result;
}

void BattleProcessor::expireStackActivationBonuses(const BattleID & battleID, const BattleAction & action)
{
	if(!action.isUnitAction())
		return;

	const auto * currentBattle = gameHandler->gameState().getBattle(battleID);
	const auto * actedStack = currentBattle ? currentBattle->battleGetStackByID(action.stackNumber, false) : nullptr;
	if(!actedStack)
		return;
	if(action.actionType != EActionType::WAIT)
	{
		const auto controlMarkers = actedStack->getBonuses(Selector::type()(BonusType::PUPPET_MASTER_CONTROL));
		if(controlMarkers && !controlMarkers->empty())
		{
			SetStackEffect controlFinished;
			controlFinished.battleID = battleID;
			std::vector<Bonus> removedControl;
			removedControl.reserve(controlMarkers->size());
			for(const auto & marker : *controlMarkers)
				if(marker)
					removedControl.push_back(*marker);
			if(!removedControl.empty())
			{
				controlFinished.toRemove.emplace_back(actedStack->unitId(), std::move(removedControl));
				if(actedStack->alive())
					controlFinished.toAdd.emplace_back(actedStack->unitId(),
						std::vector<Bonus>{newHorizonsPuppetMaster::lucidityMarker()});
				gameHandler->sendAndApply(controlFinished);
			}
		}
	}
	const auto expiring = actedStack ? actedStack->getAllBonuses(Bonus::UntilActivationEnds) : nullptr;
	std::vector<Bonus> bonuses;
	if(expiring)
		for(const auto & bonus : *expiring)
			if(battle::timedEffects::activationEndExpires(*bonus, newHorizonsOffense::isNoQuarterMoralePenalty(bonus.get()),
				action.actionType == EActionType::WAIT))
				bonuses.push_back(*bonus);
	if(!bonuses.empty())
	{
		SetStackEffect remove;
		remove.battleID = battleID;
		remove.toRemove.emplace_back(actedStack->unitId(), std::move(bonuses));
		gameHandler->sendAndApply(remove);
	}

	if(actedStack->noQuarterMoraleActivationsRemaining <= 0)
		return;

	auto state = actedStack->acquireState();
	--state->noQuarterMoraleActivationsRemaining;
	if(state->noQuarterMoraleActivationsRemaining == 0)
	{
		const auto moralePenalty = actedStack->getAllBonuses(CSelector([](const Bonus * bonus)
		{
			return newHorizonsOffense::isNoQuarterMoralePenalty(bonus);
		}));
		if(moralePenalty && !moralePenalty->empty())
		{
			SetStackEffect remove;
			remove.battleID = battleID;
			std::vector<Bonus> toRemove;
			toRemove.reserve(moralePenalty->size());
			for(const auto & bonus : *moralePenalty)
				toRemove.push_back(*bonus);
			remove.toRemove.emplace_back(actedStack->unitId(), std::move(toRemove));
			gameHandler->sendAndApply(remove);
		}
	}

	BattleUnitsChanged stateChange;
	stateChange.battleID = battleID;
	UnitChanges update(actedStack->unitId(), UnitChanges::EOperation::UPDATE);
	update.data = state->save();
	stateChange.changedStacks.push_back(std::move(update));
	gameHandler->sendAndApply(stateChange);
}

void BattleProcessor::processBattleEventTriggers(const CBattleInfoCallback & battle, CombatEventType event, const battle::Unit * target, const battle::Unit * secondary)
{
	actionsProcessor->processBattleEventTriggers(battle, event, target, secondary);
}

void BattleProcessor::endBattleConfirm(const BattleID & battleID)
{
	auto battle = gameHandler->gameState().getBattle(battleID);
	assert(battle);

	if (!battle)
		return;

	resultProcessor->endBattleConfirm(*battle);
}

void BattleProcessor::battleFinalize(const BattleID & battleID, const BattleResult &result)
{
	resultProcessor->battleFinalize(battleID, result);
}
