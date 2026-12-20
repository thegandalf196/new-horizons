/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "CGameHandler.h"
#include "../lib/CPlayerState.h"
#include "../lib/callback/IGameInfoCallback.h"
#include "../lib/gameState/SpellLearningState.h"
#include "../lib/entities/hero/NewHorizonsConfluxAdventureSpecialties.h"
#include "../lib/entities/hero/NewHorizonsPariahLearning.h"
#include "../lib/mapObjects/CGHeroInstance.h"
#include "../lib/networkPacks/PacksForClient.h"

void CGameHandler::prepareSpellLearning(ChangeSpells & pack)
{
	validateSpellLearningIds(pack.spells);
	pack.learningGoldReward = 0;
	const auto * hero = pack.learn ? gameInfo().getHero(pack.hid) : nullptr;
	if(!hero)
		return;
	for(const auto & spell : newHorizonsHeroes::pariahMirrorSpells(*hero, pack.spells, getRandomGenerator()))
		pack.spells.insert(spell);
	if(hero->getOwner().isValidPlayer())
		pack.learningGoldReward = newHorizonsHeroes::wiseBenefactorReward(hero, pack.spells,
			gameInfo().getPlayerState(hero->getOwner())->resources[EGameResID::GOLD]);
}
