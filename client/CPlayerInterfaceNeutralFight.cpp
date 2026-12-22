/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "CPlayerInterface.h"

#include "GameEngine.h"
#include "PlayerLocalState.h"
#include "gui/WindowHandler.h"
#include "windows/NeutralArmyWindow.h"

#include "../lib/CConfigHandler.h"
#include "../lib/callback/CCallback.h"
#include "../lib/mapObjects/CGCreature.h"
#include "../lib/mapObjects/CGHeroInstance.h"
#include "../lib/pathfinder/CGPathNode.h"

// The question before a fight with a neutral army on the adventure map. Until the player agrees,
// the step that starts the fight is simply not requested. The server only notes that this player
// has seen the numbers, whatever the answer is.

void CPlayerInterface::askBeforeNeutralFight(const CGHeroInstance & hero, const CGCreature & army)
{
	if(!army.inspectedBy.contains(playerID))
		cb->inspectNeutralArmy(army.id);
	ENGINE->windows().createAndPushWindow<NeutralArmyWindow>(hero, army,
		[this, heroID = hero.id, armyID = army.id](bool quickCombat)
	{
		const auto * movingHero = cb->getHero(heroID);
		if(!movingHero || !localState->hasPath(movingHero))
			return;

		const auto & path = localState->getPath(movingHero);
		if(path.nextNode().turns == 0)
			moveHero(movingHero, path, neutralEncounter::FightChoice{armyID, quickCombat});
	});
}

bool CPlayerInterface::wantsQuickCombat(const CCreatureSet * army1, const CCreatureSet * army2) const
{
	bool result = settings["adventure"]["quickCombat"].Bool();
	for(const auto * army : {army1, army2})
		if(const auto * object = dynamic_cast<const CArmedInstance *>(army))
			result = neutralEncounter::wantsQuickCombat(neutralFightChoice, object->id, result);
	return result;
}
