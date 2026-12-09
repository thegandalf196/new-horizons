/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "../../lib/battle/ArcaneReprisal.h"
#include "../../lib/battle/BattleSide.h"
#include <span>

struct FrozenAttackContext;
struct FrozenAttackResolution;
namespace battlePrimaryStrikeAftermath { struct Prepared; }
namespace newHorizonsManaLeeches { struct Resolution; }

namespace battlePrimaryAftermathPublication
{
/// Borrowed, already-prepared native receipts for immediate synchronous publication.
/// Named owners in makeAttack outlive this call. Never store, serialize, enqueue or
/// rebuild these inputs from the post-strike battle: some capture pre-injury facts.
struct Prepared
{
	const battlePrimaryStrikeAftermath::Prepared & primary;
	std::span<const arcaneInspiration::Reprisal> reprisals;
	BattleSide divineFurySide;
	bool divineFuryUnderOrder;
	const newHorizonsManaLeeches::Resolution & manaLeech;
	bool * manaLeechSequenceSpent;
	const FrozenAttackContext & frozenContext;
	FrozenAttackResolution & frozenResolution;
	bool * equipmentPoisonSpent = nullptr;
	/// The attacker's own melee strike, which may spend its armed Yurt tonic.
	bool tentTonicStrike = false;
};
}
