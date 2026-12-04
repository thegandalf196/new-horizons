/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "GovernorBorderOverlay.h"
#include "MapRendererContext.h"
#include "../CPlayerInterface.h"
#include "../../lib/CConfigHandler.h"
#include "../GameInstance.h"
#include "../PlayerLocalState.h"
#include "../../lib/callback/CCallback.h"
#include "../../lib/gameState/CGameState.h"
#include "../../lib/mapping/CMap.h"
#include "../../lib/mapObjects/CGTownInstance.h"
#include "../../lib/mapObjects/EstatesStewardship.h"
#include "../../lib/mapObjects/GovernorResearch.h"
#include "../../lib/mapObjects/GovernorProjects.h"
#include "render/Canvas.h"
#include "render/Graphics.h"

namespace
{
enum BorderEdge : uint8_t
{
	Top = 1,
	Right = 2,
	Bottom = 4,
	Left = 8,
};
}

void GovernorBorderOverlay::prepareFrame(const IMapRendererContext & frameContext)
{
	selectedTown = nullptr;
	callback = nullptr;
	usesClaims = false;
	const auto * interface = GAME->interface();
	if(!dynamic_cast<const MapRendererAdventureContext *>(&frameContext) || !interface
		|| !settings["adventure"]["showTownJurisdiction"].Bool())
		return;

	usesClaims = newHorizonsGovernors::projectsEnabled(*interface->cb);
	if(!usesClaims && !newHorizonsGovernors::enabled(*interface->cb))
		return;
	if(usesClaims)
		selectedTown = interface->localState->getCurrentTown();
	if(!selectedTown)
		if(const auto * hero = interface->localState->getCurrentHero())
			selectedTown = newHorizonsEstates::stewardedTown(*hero);
	if(!selectedTown || !selectedTown->getOwner().isValidPlayer() || selectedTown->getOwner() != interface->playerID)
	{
		selectedTown = nullptr;
		return;
	}
	callback = interface->cb.get();
}

bool GovernorBorderOverlay::contains(const int3 & tile) const
{
	if(!selectedTown)
		return false;
	const auto & map = callback->gameState().getMap();
	if(!map.isInTheMap(tile))
		return false;
	// Only the selected own town's membership is exposed by this overlay.
	// Unlike ordinary callback queries, its outline remains visible over fog.
	if(usesClaims)
		return map.governorJurisdictionTown(tile) == selectedTown->id;
	return newHorizonsGovernors::containsTile(*selectedTown, tile);
}

uint8_t GovernorBorderOverlay::tileEdges(const int3 & tile) const
{
	if(!contains(tile))
		return 0;
	uint8_t edges = 0;
	if(!contains(tile + int3(0, -1, 0)))
		edges |= Top;
	if(!contains(tile + int3(1, 0, 0)))
		edges |= Right;
	if(!contains(tile + int3(0, 1, 0)))
		edges |= Bottom;
	if(!contains(tile + int3(-1, 0, 0)))
		edges |= Left;
	return edges;
}

uint8_t GovernorBorderOverlay::checksum(const int3 & tile) const
{
	const uint8_t edges = tileEdges(tile);
	// Keep the owner alongside the four edge bits so cached tiles repaint
	// when identical jurisdiction outlines belong to different player colors.
	return edges ? static_cast<uint8_t>(edges | ((selectedTown->getOwner().getNum() + 1) << 4)) : 0;
}

void GovernorBorderOverlay::draw(Canvas & target, const int3 & tile) const
{
	const uint8_t edges = tileEdges(tile);
	if(!edges)
		return;
	const auto & color = graphics->playerColors.at(selectedTown->getOwner().getNum());
	constexpr int tileSize = 32;
	constexpr int thickness = 2;
	if(edges & Top)
		target.drawColor(Rect(0, 0, tileSize, thickness), color);
	if(edges & Right)
		target.drawColor(Rect(tileSize - thickness, 0, thickness, tileSize), color);
	if(edges & Bottom)
		target.drawColor(Rect(0, tileSize - thickness, tileSize, thickness), color);
	if(edges & Left)
		target.drawColor(Rect(0, 0, thickness, tileSize), color);
}
