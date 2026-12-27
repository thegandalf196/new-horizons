/*
 * HeroGhosts.cpp, part of New Horizons
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#include "StdInc.h"
#include "HeroGhosts.h"

#include "../CPlayerInterface.h"
#include "../GameEngine.h"
#include "../GameInstance.h"
#include "../../lib/CConfigHandler.h"
#include "../../lib/CCreatureHandler.h"
#include "../../lib/GameLibrary.h"
#include "../../lib/callback/CCallback.h"
#include "../../lib/callback/Calendar.h"
#include "../../lib/entities/hero/CHero.h"
#include "../../lib/entities/hero/CHeroClass.h"
#include "../../lib/mapObjectConstructors/AObjectTypeHandler.h"
#include "../../lib/mapObjectConstructors/CObjectClassesHandler.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/mapObjects/MiscObjects.h"
#include "../../lib/mapObjects/ObjectTemplate.h"
#include "../../lib/texts/MetaString.h"

namespace heroGhosts
{

std::shared_ptr<CGObjectInstance> create(ObjectInstanceID id, const HeroSighting & sighting)
{
	const bool aboard = sighting.boat != BoatId::NONE;
	const auto handler = aboard
		? LIBRARY->objtypeh->getHandlerFor(Obj::BOAT, sighting.boat)
		: LIBRARY->objtypeh->getHandlerFor(Obj::HERO, sighting.hero.toHeroType()->heroClass->getIndex());
	auto ghost = handler->create(GAME->interface()->cb.get(), handler->getTemplates().front());
	ghost->id = id;
	ghost->tempOwner = sighting.owner;
	if(auto * hero = dynamic_cast<CGHeroInstance *>(ghost.get()))
	{
		hero->setHeroType(sighting.hero);
		hero->moveDir = sighting.direction;
	}
	if(auto * boat = dynamic_cast<CGBoat *>(ghost.get()))
		boat->direction = sighting.direction;
	ghost->setAnchorPos(sighting.place + ghost->getVisitableOffset());
	return ghost;
}

const HeroSighting * at(const int3 & tile)
{
	for(const auto & [id, sighting] : GAME->interface()->cb->getHeroSightings())
		if(sighting.place == tile)
			return &sighting;
	return nullptr;
}

std::string line(const HeroSighting & sighting)
{
	const auto * hero = sighting.hero.toHeroType();
	MetaString name;
	name.appendTextID("core.genrltxt.15"); // "%s the %s"
	name.replaceTextID(hero->getNameTextID());
	name.replaceTextID(hero->heroClass->getNameTextID());

	const int days = GAME->interface()->cb->getCalendar().getCurrentDay() - sighting.day;
	MetaString result;
	result.appendTextID(days <= 0 ? "vcmi.adventureMap.lastSeen.today" : days == 1 ? "vcmi.adventureMap.lastSeen.yesterday" : "vcmi.adventureMap.lastSeen.days");
	result.replaceRawString(name.toString(&GAME->translator()));
	if(days > 1)
		result.replaceNumber(days);
	return result.toString(&GAME->translator());
}

std::string description(const HeroSighting & sighting)
{
	std::string result = line(sighting);
	if(!sighting.army.empty())
		result += "\n";
	for(const auto & [slot, stack] : sighting.army)
	{
		const auto & [creature, quantity] = stack;
		const auto words = settings["gameTweaks"]["numericCreaturesQuantities"].Bool()
			? CCreature::getQuantityRangeStringForId(static_cast<CCreature::CreatureQuantityId>(quantity))
			: GAME->translator().translate("core.arraytxt", 174 + quantity * 3 - 2);
		result += "\n" + words + " " + creature.toCreature()->getNamePluralTranslated();
	}
	return result;
}

}
