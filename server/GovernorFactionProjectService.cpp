/* Part of New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "GovernorFactionProjectService.h"
#include "CGameHandler.h"
#include "../lib/callback/IGameInfoCallback.h"
#include "../lib/mapObjects/CGTownInstance.h"
#include "../lib/mapObjects/GovernorProjects.h"
#include "../lib/mapObjects/HouseOfWisdomStock.h"
#include "../lib/networkPacks/PacksForClient.h"
#include <vstd/RNG.h>

namespace newHorizonsGovernors
{
void completeFactionProject(CGameHandler & handler, const CGTownInstance & town, const ProjectState & project)
{
	if(project.type != ProjectType::VISITING_FELLOWS)
		return;
	auto stock = town.getHouseOfWisdomScrolls();
	auto candidates = newHorizonsHouseOfWisdom::candidates(town.cb->getMagicRules(), *town.cb);
	std::erase_if(candidates, [&stock](SpellID spell) { return vstd::contains(stock, spell); });
	if(candidates.empty())
		return;
	const int selected = handler.getRandomGenerator().nextInt(0, static_cast<int>(candidates.size()) - 1);
	stock.push_back(candidates.at(selected));
	SetHouseOfWisdomScrolls update;
	update.townId = town.id;
	update.scrolls = std::move(stock);
	handler.sendAndApply(update);
}
}
