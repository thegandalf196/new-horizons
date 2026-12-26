/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "WeeklyDeliveryReport.h"

#include "../CGameHandler.h"

#include "../../lib/CPlayerState.h"
#include "../../lib/gameState/CGameState.h"
#include "../../lib/mapObjects/CRewardableObject.h"
#include "../../lib/networkPacks/PacksForClient.h"

void reportWeeklyDeliveries(CGameHandler & handler, PlayerColor player)
{
	const auto calendar = handler.gameState().getCalendar();
	const auto * state = handler.gameState().getPlayerState(player);
	if(calendar.getDayOfWeek() != 1 || !state || !state->isHuman())
		return;

	std::map<std::string, int> structures; // by the text of the name
	ResourceSet total;
	for(const auto * object : state->getOwnedObjects())
	{
		const auto * structure = dynamic_cast<const CRewardableObject *>(object);
		if(!structure || !structure->isWeeklyStructure())
			continue;
		const auto paid = structure->getPaidThisWeek();
		if(!paid.nonZero())
			continue;
		total += paid;
		++structures[structure->getObjectNameTextID()];
	}
	if(structures.empty())
		return;

	InfoWindow window;
	window.player = player;
	window.type = EInfoWindowMode::AUTO;
	window.text.appendTextID("new-horizons.economy.weekly.report");
	for(const auto & [name, count] : structures)
	{
		window.text.appendEOL();
		window.text.appendTextID(name);
		window.text.appendRawString(": %d");
		window.text.replaceNumber(count);
	}
	for(size_t resource = 0; resource < total.size(); ++resource)
		if(total[resource] > 0)
			window.components.emplace_back(ComponentType::RESOURCE, GameResID(resource), total[resource]);
	handler.sendAndApply(window);
}
