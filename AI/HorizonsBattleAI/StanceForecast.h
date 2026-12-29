/* Part of New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "RoundOutlook.h"
#include "../../lib/battle/BattleAction.h"
#include "../../lib/battle/BattleSide.h"
#include "../../lib/battle/CBattleInfoCallback.h"
#include "../../lib/battle/HeroCommand.h"

class CPlayerBattleCallback;
class CStack;

namespace horizonsCombat
{
/// What the hero asks about a stance or an Order: the battle, and what the active stack does next.
struct OrderQuestion
{
	const CPlayerBattleCallback & battle;
	const CStack & actor;
	const RoundOutlook & outlook;
	const BattleAction & stackAction;
	BattleSide side;
	/// For each stack of the outlook: the chance that a hostile one strikes hand to hand this round.
	std::vector<double> meleeChances;

	OrderQuestion(const CPlayerBattleCallback & battle, const CStack & actor, const RoundOutlook & outlook, const BattleAction & stackAction);

	/// Whether the stack attacks in the round that is `ahead` rounds from now, by hand or by shot.
	bool attacks(const StackOutlook & stack, int ahead = 0) const;
	/// How likely it does: enemies may stay away from an army that they outshoot.
	double attackChance(const StackOutlook & stack, int ahead = 0) const;
};

/// The battle as it would be under other stances and Orders of one side. The damage rules read them
/// here, so a forecast has every bonus, price and cap that the attack itself will have.
class OrdersView final : public CBattleInfoCallback
{
	const CBattleInfoCallback & source;
	const BattleSide changedSide;
	std::shared_ptr<const std::vector<HeroOrderState>> orders;

public:
	OrdersView(const CBattleInfoCallback & source, BattleSide side, std::vector<HeroOrderState> orders);

	const IBattleInfo * getBattle() const override;
	std::optional<PlayerColor> getPlayerID() const override;
	VisibleHeroPolicy battleGetVisibleHeroPolicy(BattleSide side) const override;
	std::shared_ptr<const std::vector<HeroOrderState>> preparedHeroOrderStates(BattleSide side) const override;
	std::vector<HeroOrderState> battleGetHeroOrderStates(BattleSide side) const override;
	std::optional<HeroOrderState> battleGetHeroOrderState(BattleSide side, HeroCommand command) const override;
	std::optional<HeroOrderState> battleGetHeroOrderState(BattleSide side) const override;
};

/// The side's Orders with this one in place of its stance (a stance) or beside the others (an Order).
std::vector<HeroOrderState> ordersWith(const CPlayerBattleCallback & battle, BattleSide side, HeroOrderState record);
/// Expected harm, in army value, of one attack action of the stack on its likely target.
double harm(const OrderQuestion & question, const CBattleInfoCallback & view, const StackOutlook & striker);
/// The answer that the stack has to expect to its own melee attack, in its army value.
double expectedAnswer(const OrderQuestion & question, const CBattleInfoCallback & view, const StackOutlook & striker);

/// The worth of every stance that the hero may choose now, less that of the stance in force: what the
/// two armies do to each other this round and in the next ones, each by the chance that it comes.
std::vector<std::pair<HeroCommand, double>> stanceForecasts(const OrderQuestion & question);
}
