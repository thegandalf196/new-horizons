/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "../../lib/battle/NewHorizonsCartEffects.h"
#include <optional>
class HypotheticBattle;
namespace cartEffectsAI
{
/// Native bonus formulas over projected state. No new attack or reflection is produced.
std::optional<uint32_t> applyPrimary(HypotheticBattle & battle,
	const newHorizonsCartEffects::PrimaryHit & hit);
}
