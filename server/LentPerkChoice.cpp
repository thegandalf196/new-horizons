/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "CGameHandler.h"
#include "ServerNetPackVisitors.h"

#include "../lib/callback/IGameInfoCallback.h"
#include "../lib/entities/hero/LentPerks.h"
#include "../lib/mapObjects/CGHeroInstance.h"

void ApplyGhNetPackVisitor::visitChooseLentPerk(ChooseLentPerk & pack)
{
	gh.throwIfWrongOwner(connection, &pack, pack.hero);
	gh.throwIfPlayerNotActive(connection, &pack);
	const auto * hero = gh.gameInfo().getHero(pack.hero);
	if(!hero || !newHorizonsLentPerks::isChoice(*hero, pack.perkId))
	{
		result = !gh.complain("No item lends this perk to the hero now");
		return;
	}
	// The choice of an earlier week makes room for the new one.
	if(hero->hasBonusFrom(BonusSource::OTHER, newHorizonsLentPerks::chosenSource()))
	{
		RemoveBonus earlier(GiveBonus::ETarget::OBJECT);
		earlier.whoID = hero->id;
		earlier.source = BonusSource::OTHER;
		earlier.id = newHorizonsLentPerks::chosenSource();
		gh.sendAndApply(earlier);
	}
	GiveBonus lent(GiveBonus::ETarget::OBJECT, hero->id, newHorizonsLentPerks::chosenPerk(pack.perkId));
	gh.giveHeroBonus(&lent);
	GiveBonus spent(GiveBonus::ETarget::OBJECT, hero->id, newHorizonsLentPerks::choiceSpent());
	gh.giveHeroBonus(&spent);
	result = true;
}
