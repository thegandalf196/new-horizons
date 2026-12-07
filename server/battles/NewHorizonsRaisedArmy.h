/*
 * Part of VCMI / New Horizons
 * License: GNU General Public License v2.0 or later; see license.txt
 */
#pragma once
#include "../../lib/entities/hero/NewHorizonsNecromancy.h"
#include "../../lib/entities/hero/NewHorizonsCommandArmy.h"
#include "../../lib/GameConstants.h"
#include <optional>
#include <vector>
#include <utility>
class CArmedInstance;
class CGameHandler;
class CStack;
namespace battle { class CUnitState; }
class CGTownInstance;
struct BattleResult;
namespace newHorizonsNecromancy
{
struct RaisedArmyAddition
{
	SlotID slot;
	CreatureID creature;
	TQuantity count;
};

struct RaisedArmyPlan : std::vector<RaisedArmyAddition>
{
	using std::vector<RaisedArmyAddition>::vector;
	std::optional<newHorizonsHeroes::CommandArmyPlan> commandArrangement;
};


struct PreparedBattleNecromancy
{
	NecromancyResult ordinary;
	NecromancyResult enhanced;
	bool ossuary = false;
};
struct RaisedArmyDelivery
{
	NecromancyResult summary;
	const CArmedInstance * army = nullptr;
	RaisedArmyPlan additions;
};
std::vector<std::pair<CreatureID, int64_t>> raisedOutputs(const NecromancyResult & result);
bool validRaisedArmyOutputs(const std::vector<std::pair<CreatureID, int64_t>> & outputs);
bool validRaisedArmyState(const CArmedInstance & army);
std::optional<RaisedArmyPlan> planRaisedArmy(const CArmedInstance & army,
	const std::vector<std::pair<CreatureID, int64_t>> & outputs);
std::optional<RaisedArmyDelivery> selectRaisedArmyDelivery(const CGHeroInstance & hero,
	const PlayerState * ownerState, const PreparedBattleNecromancy & prepared);
void applyRaisedArmy(CGameHandler & handler, const CArmedInstance & army, const RaisedArmyPlan & plan);
/// Credits Clavius's Grave Profiteer Gold for raised creatures added to his own army.
void grantGraveProfiteer(CGameHandler & handler, const CGHeroInstance & hero, const RaisedArmyPlan & plan);
/// Applies a selected battle delivery, then pays Grave Profiteer when it joined the hero.
void applyRaisedDelivery(CGameHandler & handler, const CGHeroInstance & hero, const RaisedArmyDelivery & delivery);
/// Applies freshly raised creatures to the hero's army, then pays Grave Profiteer.
void applyRaisedArmyToHero(CGameHandler & handler, const CGHeroInstance & hero, const RaisedArmyPlan & plan);

/// Capture only original owned strategic losses; call in the new Grave Knowledge lane.
void captureOwnSkeletonCasualties(const CStack & stack, const battle::CUnitState & state,
	const CGHeroInstance & hero, int32_t eligibleCasualties, BattleResult & result);
/// Own original-form losses restore before fresh raising and never feed Mana/Ossuary.
void applyBattleSkeletonRecovery(CGameHandler & handler, const BattleResult & result,
	const CGHeroInstance & hero, NecromancyResult & summary);
PreparedBattleNecromancy prepareBattleNecromancy(const BattleResult & result,
	const newHorizonsCreatures::CreatureCategoryRules & categoryRules,
	int32_t initialMana, const CGHeroInstance & hero, const PlayerState * ownerState,
	int32_t temporaryBufferRemaining = 0);
}
