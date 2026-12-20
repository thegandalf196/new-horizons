/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "../../bonuses/BonusEnum.h"
#include <optional>
#include <span>
#include <string>
#include <string_view>
namespace newHorizonsHeroes::detail
{
struct OrdinaryCreatureSpecialty
{
	const char * hero;
	const char * creature;
	const char * name;
	const char * coefficient;
	BonusType type;
	BonusValueType valueType;
	const char * description;
	std::optional<std::string> artwork = std::nullopt;
	const char * summary = "";
};
/// Internal finite authored rows; capture validation and contextual dispatch stay with their owner.
DLL_LINKAGE std::span<const OrdinaryCreatureSpecialty> ordinaryCreatureSpecialtyRegistry();
/// The one artwork authored for a hero's registered ordinary creature specialty. Faction
/// presentations that describe the same identity take its icon from here, never a copy.
DLL_LINKAGE std::optional<std::string> ordinaryCreatureSpecialtyArtwork(std::string_view hero);
}
