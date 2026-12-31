/*
 * CAdventureAI.h, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#pragma once

#include "CGlobalAI.h"
#include <optional>
#include <utility>

//class to  be inherited by adventure-only AIs, it cedes battle actions to given battle-AI
class DLL_LINKAGE CAdventureAI : public CGlobalAI
{
	std::optional<std::pair<BattleID, std::string>> nextBattleAISelection;
public:
	CAdventureAI() = default;

	std::shared_ptr<CBattleGameInterface> battleAI;
	std::shared_ptr<CBattleCallback> cbc;

	/// Battle controller used when no selection was prepared for the battle.
	virtual std::string getBattleAIName() const = 0;

	/// What the battle controller is told about how to fight.
	virtual AutocombatPreferences battlePreferences() const { return {}; }

	/// Client dispatch supplies the controller resolved by battleAISelection for
	/// this battle. Consumed once before factory creation; never saved or reused
	/// by another battle.
	void prepareBattleAISelection(const BattleID & battleID, const std::string & controller);

	//battle interface
	void activeStack(const BattleID & battleID, const CStack * stack) override;
	void yourTacticPhase(const BattleID & battleID, int distance) override;

	void battleNewRound(const BattleID & battleID) override;
	void battleCatapultAttacked(const BattleID & battleID, const CatapultAttack & ca) override;
	void battleStart(const BattleID & battleID, const CCreatureSet *army1, const CCreatureSet *army2, int3 tile, const CGHeroInstance *hero1, const CGHeroInstance *hero2, BattleSide side, bool replayAllowed) override;
	void battleStacksAttacked(const BattleID & battleID, const std::vector<BattleStackAttacked> & bsa, bool ranged) override;
	void actionStarted(const BattleID & battleID, const BattleAction &action) override;
	void battleNewRoundFirst(const BattleID & battleID) override;
	void actionFinished(const BattleID & battleID, const BattleAction &action) override;
	void battleStacksEffectsSet(const BattleID & battleID, const SetStackEffect & sse) override;
	void battleTriggerEffect(const BattleID & battleID, const BattleTriggerEffect & bte) override;
	void battleObstaclesChanged(const BattleID & battleID, const ObstacleChanges & obstacle) override;
	void battleStackMoved(const BattleID & battleID, const CStack * stack, const BattleHexArray & dest, int distance, bool teleport, BattleDisplacementCause cause) override;
	void battleAttack(const BattleID & battleID, const BattleAttack *ba) override;
	void battleSpellCast(const BattleID & battleID, const BattleSpellCast *sc) override;
	void battleEnd(const BattleID & battleID, const BattleResult *br, QueryID queryID) override;
	void battleUnitsChanged(const BattleID & battleID, const std::vector<UnitChanges> & units) override;
	void battleActiveStackReasonChanged(const BattleID & battleID, uint32_t stackID, BattleUnitTurnReason reason) override;
};
