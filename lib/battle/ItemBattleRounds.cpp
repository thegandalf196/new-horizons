/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "ItemBattleRounds.h"

#include "BattleInfo.h"
#include "../bonuses/Bonus.h"
#include "../bonuses/BonusCustomTypes.h"
#include "../bonuses/BonusParameters.h"
#include "../bonuses/BonusSelector.h"
#include "../bonuses/Limiters.h"
#include "../mapObjects/army/CArmedInstance.h"

namespace itemBattleRounds
{
namespace
{
/// The markers live on the battle and end with it.
std::shared_ptr<Bonus> moment(const BonusCustomSubtype & what)
{
	return std::make_shared<Bonus>(BonusDuration::ONE_BATTLE, BonusType::BATTLE_MOMENT, BonusSource::OTHER, 1,
		BonusSourceID(), BonusSubtypeID(what));
}

void markSide(BattleInfo & battle, BattleSide side, const BonusCustomSubtype & what)
{
	auto marker = moment(what);
	const auto enemy = battle.getSidePlayer(battle.otherSide(side));
	marker->bonusOwner = enemy == PlayerColor::UNFLAGGABLE ? PlayerColor::NEUTRAL : enemy;
	marker->addLimiter(std::make_shared<OppositeSideLimiter>());
	battle.addNewBonus(marker);
}

void markMoments(BattleInfo & battle)
{
	if(battle.getRound() > 1)
	{
		battle.removeBonuses(CSelector([](const Bonus * bonus)
		{
			return bonus->type == BonusType::BATTLE_MOMENT
				&& bonus->subtype == BonusSubtypeID(BonusCustomSubtype::momentFirstRound);
		}));
		return;
	}
	battle.addNewBonus(moment(BonusCustomSubtype::momentFirstRound));
	if(battle.getDefendedTown())
		markSide(battle, BattleSide::ATTACKER, BonusCustomSubtype::momentAttackingTown);
	for(const auto side : {BattleSide::ATTACKER, BattleSide::DEFENDER})
	{
		const auto enemy = battle.otherSide(side);
		if(!battle.getSidePlayer(enemy).isValidPlayer())
			markSide(battle, side, BonusCustomSubtype::momentAgainstNeutral);
		if(battle.battleGetArmyObject(enemy)->getArmyStrength() > battle.battleGetArmyObject(side)->getArmyStrength())
			markSide(battle, side, BonusCustomSubtype::momentAgainstStronger);
	}
}
}

void advance(BattleInfo & battle)
{
	markMoments(battle);
	static const std::string LOST_LUCK = "luckLostEachRound";
	battle.removeBonuses(CSelector([](const Bonus * bonus)
	{
		return bonus->type == BonusType::LUCK && bonus->stacking == LOST_LUCK;
	}));
	const auto source = battle.getFirstBonus(Selector::type()(BonusType::LUCK_LOST_EACH_ROUND));
	if(!source)
		return;
	const int most = source->parameters ? source->parameters->toNumber() : std::numeric_limits<int>::max();
	const auto lost = std::min<int64_t>(most, int64_t{source->val} * battle.getRound());
	if(lost <= 0)
		return;
	const auto bonus = std::make_shared<Bonus>(BonusDuration::ONE_BATTLE, BonusType::LUCK, source->source,
		-static_cast<int32_t>(lost), source->sid);
	bonus->stacking = LOST_LUCK;
	battle.addNewBonus(bonus);
}
}
