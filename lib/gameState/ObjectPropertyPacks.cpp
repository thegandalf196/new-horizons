/* Part of VCMI engine; GNU General Public License v2.0 or later. */
#include "StdInc.h"
#include "GameStatePackVisitor.h"
#include "CGameState.h"
#include "../CPlayerState.h"
#include "../mapObjects/CGTownInstance.h"
#include "../mapObjects/GovernorAppointments.h"
#include "../mapping/CMap.h"

void GameStatePackVisitor::visitSetObjectProperty(SetObjectProperty & pack)
{
	// A weekly use marker does not alter the bonus graph or Mana capacity.
	if(pack.what != ObjProperty::NEW_HORIZONS_LAND_SURVEYOR_LAST_WEEK
		&& pack.what != ObjProperty::NEW_HORIZONS_PROSPECTOR_LAST_WEEK
        && pack.what != ObjProperty::NEW_HORIZONS_HOARDER_LAST_WEEK
        && pack.what != ObjProperty::NEW_HORIZONS_COMPANY_DEFENSE_WEEK
        && pack.what != ObjProperty::NEW_HORIZONS_COMPANY_DEFENSE_OWNER
        && pack.what != ObjProperty::NEW_HORIZONS_COMPANY_DEFENSE_SLOT
        && pack.what != ObjProperty::NEW_HORIZONS_MINE_MERCENARY_WEEK
        && pack.what != ObjProperty::NEW_HORIZONS_MINE_MERCENARY_PENDING
		&& pack.what != ObjProperty::NEW_HORIZONS_WEEKLY_PAYMENT)
		spellPointBonusGraphChanged = true;
	CGObjectInstance *obj = gs.getObjInstance(pack.id);
	if(!obj)
	{
		logNetwork->error("Wrong object ID - property cannot be set!");
		return;
	}

	if(pack.what == ObjProperty::OWNER && obj->asOwnable())
	{
		PlayerColor oldOwner = obj->getOwner();
		PlayerColor newOwner = pack.identifier.as<PlayerColor>();
		if(oldOwner != newOwner)
			gs.getMap().cancelGovernorProjectsForLostObject(obj->id);
		if(oldOwner != newOwner && obj->ID == Obj::TOWN)
			newHorizonsGovernors::recordGovernorTownCapture(gs, *static_cast<CGTownInstance *>(obj));
		if(oldOwner != newOwner && oldOwner.isValidPlayer())
			gs.getPlayerState(oldOwner)->removeOwnedObject(obj);

		if(oldOwner != newOwner && newOwner.isValidPlayer())
			gs.getPlayerState(newOwner)->addOwnedObject(obj);
	}

	if(pack.what == ObjProperty::OWNER)
	{
		if(obj->ID == Obj::TOWN)
		{
			auto * t = dynamic_cast<CGTownInstance *>(obj);
			assert(t);

			PlayerColor oldOwner = t->tempOwner;
			if(oldOwner != pack.identifier.as<PlayerColor>())
			{
				gs.suspendCaravansTo(t->id);
				t->governorResearch.activeSpell = SpellID::NONE;
				t->governorResearch.daysCompleted = 0;
			}
			if(oldOwner.isValidPlayer())
			{
				auto * state = gs.getPlayerState(oldOwner);
				if(state->getTowns().empty())
					state->daysWithoutCastle = 0;
			}
			if(pack.identifier.as<PlayerColor>().isValidPlayer())
			{
				//reset counter before NewTurn to avoid no town message if game loaded at turn when one already captured
				PlayerState * p = gs.getPlayerState(pack.identifier.as<PlayerColor>());
				if(p->daysWithoutCastle)
					p->daysWithoutCastle = std::nullopt;
			}
		}

		obj->detachFromBonusSystem(gs);
		obj->setProperty(pack.what, pack.identifier);
		obj->attachToBonusSystem(gs);
	}
	else //not an armed instance
	{
		obj->setProperty(pack.what, pack.identifier);
	}
}
