/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "../../Global.h"
struct Bonus;
class ServerCallback;
class CBattleInfoCallback;
struct SpellCreatedObstacle;
namespace battle { class Unit; }
namespace newHorizonsEarthsinger
{
DLL_LINKAGE bool isQuicksandHold(const Bonus *);
DLL_LINKAGE void trap(ServerCallback &, const CBattleInfoCallback &,
	const SpellCreatedObstacle &, const battle::Unit &);
}
