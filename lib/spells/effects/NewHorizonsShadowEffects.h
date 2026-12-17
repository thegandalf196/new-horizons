/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "Effect.h"
#include "../../bonuses/Bonus.h"

namespace spells
{
namespace effects
{
/// What a Curse effect leaves on a stack: its own bonus under the current Curse rules, or
/// the legacy timed effect it hands the cast to.
struct CurseForecast
{
	const Effect * legacy = nullptr;
	std::optional<Bonus> bonus;
};
/// Empty when `effect` is not Curse's.
DLL_LINKAGE std::optional<CurseForecast> curseForecast(const Effect & effect, const Mechanics * mechanics);
/// Curse and Sorrow under the current Shadow rules wrap their legacy timed effect; any other
/// effect is returned as it is.
std::shared_ptr<Effect> wrapShadowEffect(std::shared_ptr<Effect> effect, const std::string & scope,
	const std::string & identifier, const std::string & name);
}
}
