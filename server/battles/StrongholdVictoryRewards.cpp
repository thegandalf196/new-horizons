/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "StrongholdVictoryRewards.h"
#include "../CGameHandler.h"
#include "../../lib/CPlayerState.h"
#include "../../lib/callback/IGameInfoCallback.h"
#include "../../lib/entities/hero/NewHorizonsStrongholdSpecialties.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/networkPacks/PacksForClient.h"
namespace newHorizonsStrongholdCombat
{
void grantVictoryRewards(CGameHandler & handler, const CGHeroInstance * winner, int destroyedEnemyStacks)
{
	if(!winner || !winner->getOwner().isValidPlayer())
		return;
	if(const auto momentum = newHorizonsHeroes::victorsMomentumDamagePermille(winner); momentum > 0)
	{
		Bonus bonus(BonusDuration::ONE_BATTLE, BonusType::GENERAL_DAMAGE_PREMY_PERMILLE,
			BonusSource::HERO_SPECIAL, momentum, BonusSourceID(winner->getHeroTypeID()));
		bonus.stacking = "victorsMomentum";
		bonus.description.appendTextID("new-horizons.stronghold.victorsMomentum.pending");
		GiveBonus grant(GiveBonus::ETarget::OBJECT, winner->id, bonus);
		handler.sendAndApply(grant);
	}
	const auto gems = std::min(std::max(0, destroyedEnemyStacks), newHorizonsHeroes::spoilsOfRageGemLimit(winner));
	if(gems <= 0)
		return;
	const auto * owner = handler.gameInfo().getPlayerState(winner->getOwner());
	const auto actual = static_cast<int>(std::min<int64_t>(gems,
		std::max<int64_t>(0, GameConstants::PLAYER_RESOURCES_CAP - owner->resources[EGameResID::GEMS])));
	if(actual <= 0)
		return;
	handler.giveResource(winner->getOwner(), EGameResID::GEMS, actual);
	InfoWindow notice;
	notice.player = winner->getOwner();
	notice.text.appendTextID("new-horizons.stronghold.spoilsOfRage.victory");
	notice.text.replaceTextID(winner->getNameTextID());
	notice.text.replaceNumber(actual);
	notice.components.emplace_back(ComponentType::RESOURCE, GameResID(GameResID::GEMS), actual);
	handler.showInfoDialog(&notice);
}
}
