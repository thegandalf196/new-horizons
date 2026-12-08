/* Part of VCMI engine; GNU General Public License v2.0 or later. */
#include "StdInc.h"
#include "CCallback.h"
#include "../networkPacks/EstatesPacks.h"
#include "../networkPacks/GovernorResearchPacks.h"
#include "../networkPacks/ElementalNexusPacks.h"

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

int CCallback::changeElementalNexusMode(ObjectInstanceID town, newHorizonsElementalNexus::Mode mode)
{
	const auto player = getPlayerID();
	if(!player || town.getNum() < 0 || !newHorizonsElementalNexus::validModeValue(static_cast<int>(mode)))
		return -1;
	ChangeElementalNexusMode pack;
	pack.player = *player;
	pack.town = town;
	pack.mode = mode;
	return sendRequest(pack);
}
