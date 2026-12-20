/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "GameStatePackVisitor.h"
#include "CGameState.h"
#include "../mapObjects/CGTownInstance.h"
#include "../mapObjects/ElementalNexus.h"

void GameStatePackVisitor::visitSetElementalNexusMode(SetElementalNexusMode & pack)
{
	using namespace newHorizonsElementalNexus;
	pack.before.validate();
	pack.after.validate();
	auto * town = gs.getTown(pack.town);
	if(!town)
		throw std::runtime_error("Elemental Nexus update requires a town");
	if(town->elementalNexus != pack.before)
		throw std::runtime_error("Stale Elemental Nexus update");
	const auto reason = refusal(*town, pack.owner, pack.after.mode, pack.after.lastChangeWeek);
	if(!reason.empty() || pack.after.lastChangeWeek != currentWeek(gs))
		throw std::runtime_error("Invalid Elemental Nexus update: " + (reason.empty() ? std::string("wrong week") : reason));
	town->elementalNexus = pack.after;
}
