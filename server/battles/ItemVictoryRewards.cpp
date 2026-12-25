/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "ItemVictoryRewards.h"

#include "../CGameHandler.h"

#include "../../lib/CCreatureHandler.h"
#include "../../lib/battle/CBattleInfoEssentials.h"
#include "../../lib/bonuses/BonusParameters.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/networkPacks/PacksForClient.h"
#include "../../lib/networkPacks/PacksForClientBattle.h"

namespace itemVictoryRewards
{
int64_t goldForFallen(const CGHeroInstance & winner, const BattleResult & result)
{
	const auto offers = winner.getBonusesOfType(BonusType::GOLD_FROM_FALLEN_ENEMIES);
	if(offers->empty())
		return 0;
	int64_t price = 0;
	for(const auto & [creature, count] : result.casualties.at(CBattleInfoEssentials::otherSide(result.winner)))
		if(count > 0 && creature.hasValue())
			price += int64_t{creature.toCreature()->getRecruitCost(EGameResID::GOLD)} * count;
	int64_t gold = 0;
	for(const auto & offer : *offers)
	{
		const int64_t most = offer->parameters ? offer->parameters->toNumber() : std::numeric_limits<int32_t>::max();
		gold += std::clamp<int64_t>(price * offer->val / 100, 0, most);
	}
	return gold;
}

int32_t movementForQuickVictory(const CGHeroInstance & winner, int32_t rounds)
{
	if(winner.hasBonusOfType(BonusType::QUICK_VICTORY_USED))
		return 0;
	int32_t result = 0;
	const auto offers = winner.getBonusesOfType(BonusType::QUICK_VICTORY_MOVEMENT);
	for(const auto & offer : *offers)
		if(!offer->parameters || rounds <= offer->parameters->toNumber())
			result += offer->val;
	return std::min(result, std::max(0, winner.movementPointsLimit() - winner.movementPointsRemaining()));
}

namespace
{
void tell(CGameHandler & handler, const CGHeroInstance & winner, const std::string & textID, int64_t amount, const std::optional<Component> & picture)
{
	InfoWindow notice;
	notice.player = winner.getOwner();
	notice.text.appendTextID(textID);
	notice.text.replaceTextID(winner.getNameTextID());
	notice.text.replaceNumber(amount);
	if(picture)
		notice.components.push_back(*picture);
	handler.showInfoDialog(&notice);
}
}

void grant(CGameHandler & handler, const CGHeroInstance & winner, const BattleResult & result, int32_t rounds)
{
	if(!winner.getOwner().isValidPlayer())
		return;
	if(const auto gold = goldForFallen(winner, result); gold > 0)
	{
		handler.giveResource(winner.getOwner(), EGameResID::GOLD, static_cast<int>(gold));
		tell(handler, winner, "new-horizons.artifact.goldFromFallen", gold,
			Component(ComponentType::RESOURCE, GameResID(GameResID::GOLD), static_cast<int>(gold)));
	}
	if(const auto movement = movementForQuickVictory(winner, rounds); movement > 0)
	{
		// The marker comes first: a victory that follows at once brings nothing more.
		GiveBonus marker(GiveBonus::ETarget::OBJECT, winner.id, Bonus(BonusDuration::ONE_DAY,
			BonusType::QUICK_VICTORY_USED, BonusSource::OTHER, 1, BonusSourceID()));
		handler.giveHeroBonus(&marker);
		SetMovePoints restore(winner.id, winner.movementPointsRemaining() + movement);
		handler.sendAndApply(restore);
		tell(handler, winner, "new-horizons.artifact.quickVictory", movement, std::nullopt);
	}
}
}
