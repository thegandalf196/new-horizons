/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "../../lib/constants/EntityIdentifiers.h"

VCMI_LIB_NAMESPACE_BEGIN
struct CPackForClient;
class CGameState;
VCMI_LIB_NAMESPACE_END
class CGameHandler;

/// Shows Immortal Flesh from the server's own result: the rule runs inside the unit's damage
/// (UnitImmortalFlesh), and this reads what a damage packet did to an Immortal Flesh stack,
/// Health after minus Health before minus the damage dealt, then plays the dark-green drain and
/// writes the log line. Nothing is shown for a hit that restored nothing.
namespace battleImmortalFleshPresentation
{
struct Watched
{
	BattleID battle = BattleID::NONE;
	uint32_t unit = 0;
	int64_t healthBefore = 0;
	int64_t damage = 0;
};

/// Immortal Flesh stacks a damage packet is about to hurt; empty for any other packet.
std::vector<Watched> watch(const CGameState & state, const CPackForClient & pack);
/// After the packet applied: one effect and one log line per stack that regenerated.
void present(CGameHandler & handler, const std::vector<Watched> & watched);
}
