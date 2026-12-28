#pragma once
#include "../../lib/battle/BattleAction.h"

class CPlayerBattleCallback;
class CStack;

namespace horizonsCombat
{
class DecisionCensus;
double healthValue(const battle::Unit & unit, double hitPoints);
/// The army value of the whole stack.
double armyValue(const battle::Unit & unit);
bool orderRequired(const CPlayerBattleCallback & battle);
std::optional<BattleAction> creatureAction(const CPlayerBattleCallback & battle, const CStack & actor, double alternative);
/// `leastShare`: of the army's worth, that an Order or a spell must be worth unless the rules demand one.
std::optional<BattleAction> heroAction(const CPlayerBattleCallback & battle, const CStack & actor,
	const BattleAction & stackAction, bool useSpells, double leastShare, DecisionCensus * census = nullptr);
}
