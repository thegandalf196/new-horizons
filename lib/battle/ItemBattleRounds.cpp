/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "ItemBattleRounds.h"

#include "BattleInfo.h"
#include "../bonuses/Bonus.h"
#include "../bonuses/BonusParameters.h"
#include "../bonuses/BonusSelector.h"

namespace itemBattleRounds
{
void advance(BattleInfo & battle)
{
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
