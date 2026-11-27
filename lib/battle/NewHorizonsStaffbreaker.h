/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "BattleSide.h"

#include <optional>

class BattleInfo;
class CBattleInfoCallback;
struct BattleSpellCast;

/// Yog's Staffbreaker in combat (captured revisedSpecialties.staffbreaker). Each
/// accepted enemy hero spell gives his side one stack, up to the captured maximum;
/// his next issued Order captures stacks x per-stack efficiency as an additive
/// Command Efficiency term and consumes every stack. Shared by the authority, the
/// client and the battle AI, which read stacks through the battle callback.
namespace newHorizonsStaffbreaker
{
/// The accepted cast is an actual hero spell: cast by a side's hero as its own
/// Spell Action (Double Cast follow-ups included), not by a creature, a war machine,
/// a reflected effect or an automatic perk-triggered hero cast.
DLL_LINKAGE bool countsAsHeroSpell(const BattleSpellCast & pack);
/// After an accepted cast: the opposing side gains a stack when its fighting hero has
/// Staffbreaker and is below the cap.
DLL_LINKAGE void recordAcceptedCast(BattleInfo & battle, const BattleSpellCast & pack);
/// The term an Order issued now by this side captures (0 without stacks or the specialty).
DLL_LINKAGE int32_t orderEfficiencyBonusPercent(const CBattleInfoCallback & battle, BattleSide side);
/// An accepted Order consumes every stack, whether or not they added value.
DLL_LINKAGE void consumeOnOrder(BattleInfo & battle, BattleSide side);

struct DLL_LINKAGE Readout
{
	int stacks = 0;
	int maximumStacks = 0;
	int percentPerStack = 0;
	int totalPercent() const { return stacks * percentPerStack; }
};
/// Current stacks for presentation; empty unless this side's fighting hero has Staffbreaker.
DLL_LINKAGE std::optional<Readout> readout(const CBattleInfoCallback & battle, BattleSide side);
}
