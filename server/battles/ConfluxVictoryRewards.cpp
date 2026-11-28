/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "ConfluxVictoryRewards.h"
#include "../CGameHandler.h"
#include "../../lib/entities/hero/NewHorizonsConfluxAdventureSpecialties.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/networkPacks/PacksForClient.h"
namespace newHorizonsConflux
{
void grantBattleTested(CGameHandler & handler, const CGHeroInstance * winner)
{
	if(!winner || !winner->getOwner().isValidPlayer())
		return;
	const auto award = newHorizonsHeroes::battleTestedAward(*winner);
	if(award <= 0)
		return;
	SetObjectProperty progress;
	progress.id = winner->id;
	progress.what = ObjProperty::NEW_HORIZONS_BATTLE_TESTED_POWER;
	progress.identifier = NumericID(winner->getBattleTestedSpellPower() + award);
	handler.sendAndApply(progress);
	InfoWindow notice;
	notice.player = winner->getOwner();
	notice.text.appendTextID("new-horizons.conflux.battleTested.victory");
	notice.text.replaceTextID(winner->getNameTextID());
	notice.text.replaceNumber(award);
	notice.components.emplace_back(ComponentType::PRIM_SKILL, PrimarySkill(PrimarySkill::SPELL_POWER), award);
	handler.showInfoDialog(&notice);
}
}
