/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "AcceptedHeroSpellRecord.h"
#include "../battle/BattleInfo.h"
#include "../battle/NewHorizonsStaffbreaker.h"
#include "../networkPacks/PacksForClientBattle.h"
#include "AcceptedHeroSpellHistory.h"

void recordAcceptedHeroSpell(BattleInfo & battle, const BattleSpellCast & pack, bool spendsHeroAllowance)
{
	auto & casterSide = battle.getSide(pack.side);
	casterSide.castSpellsCount++;
	if(pack.temporalFieldCast)
		casterSide.temporalFieldUsed = true;
	if(pack.extendedSpell)
		battle.consumeExtendSpell(pack.side);

	if(spendsHeroAllowance)
		casterSide.heroCommandUsed = true;

	recordAcceptedHeroSpellHistory(battle, pack);
	newHorizonsStaffbreaker::recordAcceptedCast(battle, pack);
}
