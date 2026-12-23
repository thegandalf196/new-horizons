/*
 * BattleProcessor.h, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#pragma once
#include "../../lib/entities/creature/NewHorizonsRecruitmentTraining.h"

#include "../../lib/constants/EntityIdentifiers.h"
#include "../../lib/constants/Enumerations.h"
#include "../../lib/battle/BattleSide.h"
#include "../../lib/battle/BattleDisplacementCause.h"
#include <functional>
#include <optional>

class CGHeroInstance;
class CGTownInstance;
class CArmedInstance;
class BattleAction;
class int3;
class CBattleInfoCallback;
struct BattleResult;
struct BattleLayout;
class BattleID;
class BattleHex;

namespace battle
{
class Unit;
}

class CGameHandler;
class CBattleQuery;
class BattleActionProcessor;
class BattleFlowProcessor;
class BattleResultProcessor;
class BattleInfo;

/// Main class for battle handling. Contains all public interface for battles that is accessible from outside, e.g. for CGameHandler
class BattleProcessor : boost::noncopyable
{
	friend class BattleActionProcessor;
	friend class BattleFlowProcessor;
	friend class BattleResultProcessor;

	CGameHandler * gameHandler;
	std::unique_ptr<BattleActionProcessor> actionsProcessor;
	std::unique_ptr<BattleFlowProcessor> flowProcessor;
	std::unique_ptr<BattleResultProcessor> resultProcessor;

	void updateGateState(const CBattleInfoCallback & battle);
	void engageIntoBattle(PlayerColor player);

	bool checkBattleStateChanges(const CBattleInfoCallback & battle);
	BattleID setupBattle(int3 tile, BattleSideArray<const CArmedInstance *> armies,
		BattleSideArray<const CGHeroInstance *> heroes, const BattleLayout & layout, const CGTownInstance *town,
		std::optional<BattleSideArray<int32_t>> preservedFirstRoundMoraleModifiers = std::nullopt,
		std::optional<newHorizonsTraining::Batch> preservedTraining = std::nullopt,
		std::optional<BattleField> preservedBattlefield = std::nullopt);

	bool makeAutomaticBattleAction(const CBattleInfoCallback & battle, const BattleAction & ba);
	/// After a rejected action, prompts the still-active stack again unless the
	/// action answered an earlier prompt (see BattleRejectedActionRecovery.cpp).
	void returnControlAfterRejectedAction(const BattleID & battleID, int32_t activeStackID, const BattleAction & ba);
	void expireStackActivationBonuses(const BattleID & battleID, const BattleAction & action);
	void processBattleEventTriggers(const CBattleInfoCallback & battle, CombatEventType event, const battle::Unit * target, const battle::Unit * secondary);

	void setBattleResult(const CBattleInfoCallback & battle, EBattleResult resultType, BattleSide victoriusSide);

public:
	explicit BattleProcessor(CGameHandler * gameHandler);
	~BattleProcessor();

	/// Starts battle with specified parameters
	void startBattle(const CArmedInstance *army1, const CArmedInstance *army2, int3 tile,
		const CGHeroInstance *hero1, const CGHeroInstance *hero2, const BattleLayout & layout,
		const CGTownInstance *town, bool restarted = false,
		std::optional<BattleSideArray<int32_t>> preservedFirstRoundMoraleModifiers = std::nullopt,
		std::optional<newHorizonsTraining::Batch> preservedTraining = std::nullopt,
		std::optional<BattleField> preservedBattlefield = std::nullopt);
	/// Starts battle between two armies (which can also be heroes) at position of 2nd object
	void startBattle(const CArmedInstance *army1, const CArmedInstance *army2);
	/// Restart ongoing battle and end previous battle
	void restartBattle(const BattleID & battleID, const CArmedInstance *army1, const CArmedInstance *army2, int3 tile, const CGHeroInstance *hero1, const CGHeroInstance *hero2, const BattleLayout & layout, const CGTownInstance *town);
	void tryLearnEnemySpellsPreBattle(const BattleInfo * battle, BattleSide side);
	/// Resolve one classified roll, spending the harmed army's allowance before
	/// a single final redraw. Deterministic and non-adverse results never spend it.
	bool resolveAdverseCombatRoll(const BattleID & battleID, BattleSide affectedSide,
		bool stochastic, bool adverseOnTrue, const std::function<bool()> & draw);

	/// Generic authoritative forced relocation. No normal attacker is invented;
	/// successful movement uses the same validated live/detached packet consumer.
	bool tryForcedDisplacement(const BattleID & battleID, uint32_t unitId,
		const BattleHex & destination, BattleDisplacementCause cause);
	bool resolveForcedDisplacementSteps(const BattleID & battleID, uint32_t unitId,
		const BattleHex & destination, BattleDisplacementCause cause);
	bool resolveOpportunityAttacksOnLeave(const BattleID & battleID, uint32_t moverId,
		BattleHex from, BattleHex to, std::set<uint32_t> & alreadyStruck);

	/// Processing of incoming battle action netpack
	bool makePlayerBattleAction(const BattleID & battleID, PlayerColor player, const BattleAction & ba);
	/// Kills the opposing army and resolves the current battle in player's favor
	void cheatBattleVictory(PlayerColor player);

	/// Applies results of a battle once player agrees to them
	void endBattleConfirm(const BattleID & battleID);
	/// Applies results of a battle after potential levelup
	void battleFinalize(const BattleID & battleID, const BattleResult & result);

	template <typename Handler> void serialize(Handler &h)
	{

	}
};
