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

void grant(CGameHandler & handler, const CGHeroInstance & winner, const BattleResult & result)
{
	const auto gold = winner.getOwner().isValidPlayer() ? goldForFallen(winner, result) : 0;
	if(gold <= 0)
		return;
	handler.giveResource(winner.getOwner(), EGameResID::GOLD, static_cast<int>(gold));
	InfoWindow notice;
	notice.player = winner.getOwner();
	notice.text.appendTextID("new-horizons.artifact.goldFromFallen");
	notice.text.replaceTextID(winner.getNameTextID());
	notice.text.replaceNumber(gold);
	notice.components.emplace_back(ComponentType::RESOURCE, GameResID(GameResID::GOLD), static_cast<int>(gold));
	handler.showInfoDialog(&notice);
}
}
