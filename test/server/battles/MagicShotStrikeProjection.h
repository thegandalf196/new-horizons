/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "../../../AI/BattleAI/AttackPossibility.h"
#include "../../../AI/BattleAI/HypotheticBattle.h"
#include "../../../AI/BattleAI/StackWithBonuses.h"
#include "../../../lib/battle/CPlayerBattleCallback.h"
#include "../../../lib/gameState/CGameState.h"
#include <vcmi/Environment.h>

class MagicShotStrikeEnvironment final : public Environment
{
	std::shared_ptr<CGameState> state;

public:
	explicit MagicShotStrikeEnvironment(std::shared_ptr<CGameState> game) : state(std::move(game)) {}
	const Services * services() const override { return LIBRARY; }
	const BattleCb * battle(const BattleID & id) const override { return state->getBattle(id); }
	const GameCb * game() const override { return state.get(); }

	std::shared_ptr<HypotheticBattle> projection(BattleInfo * live) const
	{
		auto callback = std::make_shared<CPlayerBattleCallback>(live, PlayerColor(0));
		return std::make_shared<HypotheticBattle>(this, callback);
	}
};
