/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "../../Global.h"
#include <cstdint>
#include <string>
#include <vector>
namespace battle { class Unit; }
namespace spells { class Mechanics; }
namespace spells::curePhysical
{
struct DLL_LINKAGE RecoveryOutcome
{
	std::string removedKind;
	int64_t healedHealth = 0;
	int64_t restoredCreatures = 0;
};
/// Every entry has equal probability. Empty kind means healing without an affliction.
/// Only copied unit health and a borrowed, filtered bonus view are used; no cast or RNG.
DLL_LINKAGE std::vector<RecoveryOutcome> recoveryPreview(const Mechanics & mechanics, const battle::Unit & unit);
}
