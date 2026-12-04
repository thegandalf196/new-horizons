/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include <cstdint>

class Canvas;
class CGTownInstance;
class IMapRendererContext;
class IGameInfoCallback;
class int3;

class GovernorBorderOverlay
{
	const CGTownInstance * selectedTown = nullptr;
	const IGameInfoCallback * callback = nullptr;
	bool usesClaims = false;

	bool contains(const int3 & tile) const;

public:
	void prepareFrame(const IMapRendererContext & context);
	uint8_t tileEdges(const int3 & tile) const;
	uint8_t checksum(const int3 & tile) const;
	void draw(Canvas & target, const int3 & tile) const;
};
