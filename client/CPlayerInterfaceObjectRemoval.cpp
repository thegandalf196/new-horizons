/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "CPlayerInterface.h"
#include "GameEngine.h"
#include "GameInstance.h"
#include "mapView/mapHandler.h"
#include "media/ISoundPlayer.h"
#include "../lib/CRandomGenerator.h"
#include "../lib/ConditionalWait.h"
#include "../lib/mapObjects/CGHeroInstance.h"
#include "../lib/mapObjects/CGTownInstance.h"

void CPlayerInterface::objectRemoved(const CGObjectInstance * obj, const PlayerColor & initiator)
{
	if(playerID == initiator)
	{
		auto removalSound = obj->getRemovalSound(CRandomGenerator::getDefault());
		if (removalSound)
		{
			if(showingDialog->isBusy() || !dialogs.empty())
			{
				// The receive thread must still apply the packet that resolves a
				// query-backed dialog. Retain only the sound after object removal.
				createAndQueueDialog(PendingDialog::Type::NonBlocking, [sound = *removalSound]()
				{
					ENGINE->sound().playSound(sound);
				});
			}
			else
				ENGINE->sound().playSound(*removalSound);
		}
	}
	GAME->map().waitForOngoingAnimations();

	if(obj->ID == Obj::HERO && obj->tempOwner == playerID)
	{
		const CGHeroInstance * h = static_cast<const CGHeroInstance *>(obj);
		heroKilled(h);
	}

	if(obj->ID == Obj::TOWN && obj->tempOwner == playerID)
	{
		const CGTownInstance * t = static_cast<const CGTownInstance *>(obj);
		townRemoved(t);
	}
	ENGINE->fakeMouseMove();
}
