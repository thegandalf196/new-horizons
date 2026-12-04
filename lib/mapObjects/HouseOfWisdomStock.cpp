/* Part of New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "HouseOfWisdomStock.h"
#include "CGTownInstance.h"
#include "CGMarket.h"
#include "../GameLibrary.h"
#include "../callback/IGameInfoCallback.h"
#include "../callback/IGameRandomizer.h"
#include "../spells/CSpell.h"
#include "../spells/CSpellHandler.h"
#include "../spells/NewHorizonsMagic.h"
#include "../spells/NewHorizonsSpellAvailability.h"
#include <vstd/RNG.h>

namespace newHorizonsHouseOfWisdom
{
bool candidate(const JsonNode & magicRules, SpellID spellId, const IGameInfoCallback & callback)
{
	if(!newHorizonsMagic::rulesActive(magicRules)
		|| !newHorizonsMagic::spellAllowedBySavedRoster(magicRules, spellId)
		|| !newHorizonsMagic::spellAvailableForOrdinaryAcquisition(magicRules, spellId)
		|| !callback.isAllowed(spellId))
		return false;

	const auto * spell = spellId.toSpell();
	return spell && spell->isCommonHeroSpell() && !spell->isAdventure() && spell->getLevel() > 0;
}

std::vector<SpellID> candidates(const JsonNode & magicRules, const IGameInfoCallback & callback)
{
	std::vector<SpellID> result;
	if(!newHorizonsMagic::rulesActive(magicRules))
		return result;

	for(const auto & spell : LIBRARY->spellh->objects)
	{
		if(!spell || !candidate(magicRules, spell->getId(), callback))
			continue;
		result.push_back(spell->getId());
	}
	return result;
}
}

void CGTownInstance::initializeHouseOfWisdomScrolls(IGameRandomizer & gameRandomizer)
{
	if(newHorizonsHouseOfWisdomInitialized
		|| !newHorizonsHouseOfWisdom::eligible(this, cb->getMagicRules()))
		return;

	std::vector<SpellID> remaining = newHorizonsHouseOfWisdom::candidates(cb->getMagicRules(), *cb);
	while(!remaining.empty() && newHorizonsHouseOfWisdomScrolls.size() < newHorizonsHouseOfWisdom::INITIAL_STOCK_SIZE)
	{
		const auto selected = gameRandomizer.getDefault().nextInt(0, static_cast<int>(remaining.size()) - 1);
		newHorizonsHouseOfWisdomScrolls.push_back(remaining[selected]);
		remaining.erase(remaining.begin() + selected);
	}
	newHorizonsHouseOfWisdomInitialized = true;
}
