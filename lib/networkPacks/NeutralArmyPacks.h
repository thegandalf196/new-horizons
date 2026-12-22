/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "NetPacksBase.h"

/// The player has seen the exact numbers of a neutral army before a fight. The server
/// records it, so the adventure map names those numbers to that player from then on.
struct DLL_LINKAGE InspectNeutralArmy : CPackForServer
{
	ObjectInstanceID army = ObjectInstanceID::NONE;

	void visitTyped(ICPackVisitor & visitor) override;

	template<typename Handler> void serialize(Handler & h)
	{
		h & static_cast<CPackForServer &>(*this);
		h & army;
	}
};
