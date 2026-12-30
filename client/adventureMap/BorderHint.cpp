/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "BorderHint.h"

#include "../CPlayerInterface.h"
#include "../GameEngine.h"
#include "../GameInstance.h"
#include "../gui/CIntObject.h"

#include "../../lib/GameLibrary.h"
#include "../../lib/callback/CCallback.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/pathfinder/CGPathNode.h"
#include "../../lib/pathfinder/TurnInfo.h"
#include "../../lib/spells/CSpell.h"
#include "../../lib/spells/adventure/DimensionDoorEffect.h"
#include "../../lib/texts/CGeneralTextHandler.h"

namespace
{
bool writeBorderHint()
{
	ENGINE->statusbar()->write(LIBRARY->generaltexth->translate("vcmi.tournament.sealedLands.border"));
	return true;
}
}

bool borderHint::writeForSpell(const CGHeroInstance * hero, const CSpell & spell, const int3 & target)
{
	return hero && spell.getAdventureMechanics().getEffectAs<DimensionDoorEffect>(hero)
		&& GAME->interface()->cb->crossesProtectedBarrier(hero->getSightCenter(), target) && writeBorderHint();
}

bool borderHint::writeForFlight(const CGHeroInstance * hero, const int3 & target)
{
	const auto & cb = *GAME->interface()->cb;
	// The straight line is the quick answer; only a crossed barrier is worth the look at the whole map.
	return hero && hero->getTurnInfo(0)->hasFlyingMovement() && cb.crossesProtectedBarrier(hero->visitablePos(), target)
		&& !GAME->interface()->getPathsInfo(hero)->getPathInfo(target)->reachable()
		&& cb.areSealedApart(hero->visitablePos(), target) && writeBorderHint();
}
