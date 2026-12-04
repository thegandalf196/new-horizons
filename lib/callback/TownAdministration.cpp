/* Part of VCMI engine; GNU General Public License v2.0 or later. */
#include "StdInc.h"
#include "CCallback.h"
#include "../networkPacks/EstatesPacks.h"
#include "../networkPacks/GovernorResearchPacks.h"

int CCallback::assignTownSteward(ObjectInstanceID town, ObjectInstanceID hero)
{
	const auto player = getPlayerID();
	if(!player || town.getNum() < 0 || (hero != ObjectInstanceID::NONE && hero.getNum() < 0))
		return -1;
	AssignTownSteward pack;
	pack.player = *player;
	pack.town = town;
	pack.hero = hero;
	return sendRequest(pack);
}

int CCallback::commissionGovernorResearch(ObjectInstanceID town, SpellID spell)
{
	const auto player = getPlayerID();
	if(!player || town.getNum() < 0 || spell.getNum() < 0)
		return -1;
	CommissionGovernorResearch pack;
	pack.player = *player;
	pack.town = town;
	pack.spell = spell;
	return sendRequest(pack);
}
