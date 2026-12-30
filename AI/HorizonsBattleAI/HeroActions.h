#pragma once
#include "../../lib/battle/BattleAction.h"

class CPlayerBattleCallback;
class CGHeroInstance;
class CStack;

namespace horizonsCombat
{
class DecisionCensus;
double healthValue(const battle::Unit & unit, double hitPoints);
/// The army value of the whole stack.
double armyValue(const battle::Unit & unit);
/// The army value that Mana spent now has to earn; higher when it is more than half of the hero's Mana.
double manaPrice(const CGHeroInstance & hero, int cost);
bool orderRequired(const CPlayerBattleCallback & battle);
/// The champion class of the hero pays for this Order, so the Hero Action stays.
bool isFreeOrder(const CPlayerBattleCallback & battle, const BattleAction & action);
std::optional<BattleAction> creatureAction(const CPlayerBattleCallback & battle, const CStack & actor, double alternative);
/// `leastShare`: of the army's worth, that an Order or a spell must be worth unless the rules demand one.
std::optional<BattleAction> heroAction(const CPlayerBattleCallback & battle, const CStack & actor,
	const BattleAction & stackAction, bool useSpells, double leastShare, DecisionCensus * census = nullptr);
}
