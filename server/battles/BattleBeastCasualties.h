/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "../../lib/battle/NewHorizonsBeasts.h"
#include "../../lib/constants/EntityIdentifiers.h"

VCMI_LIB_NAMESPACE_BEGIN
struct CPackForClient;
class CGameState;
VCMI_LIB_NAMESPACE_END
class CGameHandler;

/// Deaths the Handling of Hazardous Beasts abilities feed on. A damage packet is watched before
/// it applies (the counts of the stacks it hits) and read after (who died); the abilities' records
/// are then written as ordinary effect packets, so they need no unit field and save as bonuses.
/// Cannibalism: adjacent Gnolls eat a share of the organic fallen (hazardousBeasts::feastShare).
/// Parasitism: an infested stack's dead fill its pool of flies (hazardousBeasts::parasitePoolShare),
/// counting the hit that infests it; that hit and a refused fourth stack are written to the battle log.
namespace battleBeastCasualties
{
struct Watched
{
	BattleID battle = BattleID::NONE;
	uint32_t unit = 0;
	int64_t countBefore = 0;
	int infesting = 0; ///< Parasitism: fly stacks infesting it before the packet
	CreatureID flies; ///< and the best of their types, the packet's own new infestation included
	/// Parasitism: what the packet's melee primary hit does to this stack's infestation, and by whom.
	hazardousBeasts::Infestation infestation = hazardousBeasts::Infestation::NONE;
	uint32_t infester = 0;
};

/// The stacks a damage packet is about to hit while a beast feeds on deaths; empty otherwise.
std::vector<Watched> watch(const CGameState & state, const CPackForClient & pack);
/// After the packet applied: record what the deaths fed.
void record(CGameHandler & handler, const std::vector<Watched> & watched);
}
