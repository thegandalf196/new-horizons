/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "../combatScripts/IDamageCalculatorScript.h"
#include <optional>

class CBattleInfoCallback;
class CGHeroInstance;
struct BattleAttackInfo;

/// Attack-local intermediate data for sequential native preparation/finalization.
/// Never retained or shared between targets, state changes or Luck calculations.
struct DamagePayloadPreparation
{
	const IBattleInfo * currentBattle = nullptr;
	DamageAttackInfo payload;
	struct OrderCauses
	{
		HeroCommand attackerOrderCause = HeroCommand::NONE;
		HeroCommand defenderOrderCause = HeroCommand::NONE;
		std::vector<HeroCommand> attackerOrderCauses;
		std::vector<HeroCommand> defenderOrderCauses;
	} causes;
	/// A physical reduction with the Order that gives it; NONE is the Shield of Faith rider.
	struct OrderReduction
	{
		HeroCommand order = HeroCommand::NONE;
		int percent = 0;
	};
	std::vector<OrderReduction> orderReductions;
	void addOrderReduction(HeroCommand order, int percent)
	{
		orderReductions.push_back({order, percent});
		payload.heroOrderDamageReductionPercents.push_back(percent);
	}
	std::optional<const CGHeroInstance *> attackerHero, defenderHero;
	std::optional<PlayerColor> attackerOwner, defenderOwner;
	std::optional<bool> defended, holding;
	const CGHeroInstance * readAttackerHero(const CBattleInfoCallback &, const BattleAttackInfo &);
	const CGHeroInstance * readDefenderHero(const CBattleInfoCallback &, const BattleAttackInfo &);
	PlayerColor readAttackerOwner(const CBattleInfoCallback &, const BattleAttackInfo &);
	PlayerColor readDefenderOwner(const CBattleInfoCallback &, const BattleAttackInfo &);
	bool defenderDefended(const BattleAttackInfo &);
	bool defenderHolding(const BattleAttackInfo &);
};
