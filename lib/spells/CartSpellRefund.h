/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "../constants/EntityIdentifiers.h"
class CBattleInfoCallback;
class CGHeroInstance;
class ServerCallback;
namespace newHorizonsCartEffects
{
DLL_LINKAGE void refundPaidSpell(ServerCallback & server, const CBattleInfoCallback & battle,
	const CGHeroInstance & hero, BattleSide side, int paid, int normalBefore,
	int bufferBefore, int temporaryBefore, int64_t preCastBalance);
}
