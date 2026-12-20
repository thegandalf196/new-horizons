/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "../../GameConstants.h"
#include "../../constants/EntityIdentifiers.h"
#include <array>
#include <vector>
class CGHeroInstance;
namespace newHorizonsHeroes
{
DLL_LINKAGE int windWitchSpeed(const CGHeroInstance *);
DLL_LINKAGE int windWitchSeaMovementPercent(const CGHeroInstance *);
DLL_LINKAGE int mendingRestoredCreatures(const CGHeroInstance *, CreatureID, int initialCount, int survivingCount);
/// One of the winner's own stacks after a battle: its count before, the survivors and what
/// Mending gives back.
struct FallenStack
{
	CreatureID creature;
	int initial = 0;
	int survivors = 0;
	int mended = 0;
};
inline constexpr int SURVIVAL_OF_THE_FITTEST_PERCENT = 20;
/// Survival of the Fittest: after a victory, a fifth of each Fortress creature type's fallen,
/// rounded down per type, returns to that type's stacks, the largest remaining loss first.
/// It adds to Mending and never gives a stack more than it lost. Per stack, in order.
DLL_LINKAGE std::vector<int> survivalOfTheFittestRestored(const CGHeroInstance *, const std::vector<FallenStack> &);
DLL_LINKAGE int diligentStudentKnowledge(const CGHeroInstance *, int gainedLevel);
DLL_LINKAGE std::array<int, GameConstants::PRIMARY_SKILLS> completeDiligentStudentGrowth(
	const CGHeroInstance &, std::array<int, GameConstants::PRIMARY_SKILLS>);
}
