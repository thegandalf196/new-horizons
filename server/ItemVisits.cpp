/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "ItemVisits.h"

#include "CGameHandler.h"

#include "../lib/bonuses/Bonus.h"
#include "../lib/bonuses/BonusSelector.h"
#include "../lib/mapObjects/CGHeroInstance.h"
#include "../lib/mapObjects/CGTownInstance.h"
#include "../lib/mapObjects/ItemDay.h"
#include "../lib/networkPacks/PacksForClient.h"

namespace itemVisits
{
namespace
{
/// A marker of the same type as the effect, which no item gives.
CSelector spent(BonusType type)
{
	return Selector::type()(type).And(Selector::sourceTypeSel(BonusSource::OTHER));
}

void spend(CGameHandler & handler, ObjectInstanceID bearer, BonusType type, BonusDuration::Type duration)
{
	GiveBonus marker(GiveBonus::ETarget::OBJECT, bearer, Bonus(duration, type, BonusSource::OTHER, 0, BonusSourceID()));
	handler.giveHeroBonus(&marker);
}

bool welcomesPilgrims(const CGObjectInstance & place)
{
	switch(place.ID.toEnum())
	{
		case Obj::TOWN:
		case Obj::SHRINE_OF_MAGIC_INCANTATION:
		case Obj::SHRINE_OF_MAGIC_GESTURE:
		case Obj::SHRINE_OF_MAGIC_THOUGHT:
		case Obj::ARENA:
		case Obj::GARDEN_OF_REVELATION:
		case Obj::LEARNING_STONE:
		case Obj::LIBRARY_OF_ENLIGHTENMENT:
		case Obj::MARLETTO_TOWER:
		case Obj::MERCENARY_CAMP:
		case Obj::SCHOOL_OF_MAGIC:
		case Obj::SCHOOL_OF_WAR:
		case Obj::SCHOLAR:
		case Obj::STAR_AXIS:
		case Obj::TREE_OF_KNOWLEDGE:
		case Obj::UNIVERSITY:
		case Obj::WAR_MACHINE_FACTORY:
		case Obj::WITCH_HUT:
			return true;
		default:
			return false;
	}
}
}

void townPays(CGameHandler & handler, const CGTownInstance & town, const CGHeroInstance & hero)
{
	if(!hero.hasBonusOfType(BonusType::TOWN_VISIT_GOLD) || !hero.getOwner().isValidPlayer() || hero.getOwner() != town.getOwner())
		return;
	const int32_t gold = newHorizonsItemDay::mapEffect(hero, BonusType::TOWN_VISIT_GOLD);
	if(gold <= 0 || town.hasBonus(spent(BonusType::TOWN_VISIT_GOLD)))
		return;
	spend(handler, town.id, BonusType::TOWN_VISIT_GOLD, BonusDuration::ONE_WEEK);
	handler.giveResource(hero.getOwner(), EGameResID::GOLD, gold);
	InfoWindow notice;
	notice.player = hero.getOwner();
	notice.type = EInfoWindowMode::AUTO;
	notice.text.appendTextID("new-horizons.artifact.townPays");
	notice.text.replaceTextID(town.getNameTextID());
	notice.text.replaceNumber(gold);
	notice.components.emplace_back(ComponentType::RESOURCE, GameResID(GameResID::GOLD), gold);
	handler.showInfoDialog(&notice);
}

void refreshOnTheRoad(CGameHandler & handler, const CGObjectInstance & place, const CGHeroInstance & hero)
{
	if(!hero.hasBonusOfType(BonusType::VISIT_MOVEMENT) || !hero.getOwner().isValidPlayer() || !welcomesPilgrims(place)
		|| hero.hasBonus(spent(BonusType::VISIT_MOVEMENT)))
		return;
	const int32_t gained = std::min(newHorizonsItemDay::mapEffect(hero, BonusType::VISIT_MOVEMENT),
		hero.movementPointsLimit() - hero.movementPointsRemaining());
	if(gained <= 0)
		return;
	spend(handler, hero.id, BonusType::VISIT_MOVEMENT, BonusDuration::ONE_DAY);
	handler.setMovePoints(hero.id, hero.movementPointsRemaining() + gained);
}
}
