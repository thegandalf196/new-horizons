/* Part of New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "../../lib/battle/BattleSide.h"
#include "../../lib/constants/EntityIdentifiers.h"
#include <map>
#include <optional>

class CCreatureSet;
class CGHeroInstance;
struct BattleResult;

namespace horizons
{
/// What the planner expected of the fight it sent a hero into.
struct Projection
{
	ObjectInstanceID hero, objective;
	double loss = 0;
};

/// Logs projected against actual loss for every battle of the player, the data a calibrated battle
/// estimate needs. A battle the planner did not choose has no projection.
class BattleRecord
{
	struct Fight
	{
		BattleSide side = BattleSide::NONE;
		ObjectInstanceID hero;
		double strength = 0;
		std::optional<Projection> projection;
	};
	std::map<BattleID,Fight> fights;
public:
	void start(const BattleID & battle, BattleSide side, const CCreatureSet * army, const CGHeroInstance * hero,
		const std::optional<Projection> & projection);
	void end(const BattleID & battle, const BattleResult & result, PlayerColor player, int day);
};
}
