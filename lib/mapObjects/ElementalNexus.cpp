/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "ElementalNexus.h"

#include "CGTownInstance.h"
#include "../callback/Calendar.h"
#include "../CCreatureHandler.h"
#include "../callback/IGameInfoCallback.h"
#include "../entities/creature/NewHorizonsMusterRules.h"
#include "../entities/faction/CTown.h"

namespace newHorizonsElementalNexus
{
namespace
{
/// Base creature of each focused mode's line, indexed by Mode.
constexpr std::array<const char *, MODE_COUNT> lineBases = {
	nullptr, "core:airElemental", "core:waterElemental", "core:fireElemental", "core:earthElemental"};
}

bool isBuilt(const CGTownInstance & town)
{
	return town.getFactionID() == FactionID::CONFLUX && town.hasBuilt(BuildingID::SPECIAL_3);
}

std::optional<Mode> elementalLine(const CGTownInstance & town, CreatureID creature)
{
	if(town.getFactionID() != FactionID::CONFLUX || !creature.hasValue())
		return std::nullopt;
	// A line is the town row whose first form is the Elemental base, so every form shares the bonus.
	for(const auto & row : town.getTown()->creatures)
	{
		if(row.empty() || !vstd::contains(row, creature))
			continue;
		const auto * base = row.front().toCreature();
		for(const auto mode : allModes)
		{
			const auto * key = lineBases.at(static_cast<size_t>(mode));
			if(key && base && base->getJsonKey() == key)
				return mode;
		}
	}
	return std::nullopt;
}

int modeGrowth(const CGTownInstance & town, Mode mode, CreatureID creature)
{
	const auto line = elementalLine(town, creature);
	if(!line)
		return 0;
	if(mode == Mode::RAINBOW)
		return RAINBOW_GROWTH;
	return *line == mode ? FOCUSED_GROWTH : 0;
}

int prospectiveGrowth(const CGTownInstance & town, CreatureID creature)
{
	return modeGrowth(town, town.elementalNexus.mode, creature);
}

int32_t currentWeek(const IGameInfoCallback & callback)
{
	const auto calendar = callback.getCalendar();
	return newHorizonsMuster::absoluteWeek(calendar.getCurrentDay(), calendar.getDaysInWeek());
}

bool changedThisWeek(const CGTownInstance & town, int32_t week)
{
	return town.elementalNexus.lastChangeWeek == week;
}

std::string refusal(const CGTownInstance & town, PlayerColor player, Mode requested, int32_t week)
{
	if(!validModeValue(static_cast<int>(requested)))
		return "Unknown Elemental Nexus mode";
	if(!player.isValidPlayer() || town.getOwner() != player)
		return "Only the town's owner can change its Elemental Nexus";
	if(!isBuilt(town))
		return "This town has no Elemental Nexus";
	if(town.elementalNexus.mode == requested)
		return "The Elemental Nexus already uses this mode";
	if(changedThisWeek(town, week))
		return "The Elemental Nexus has already changed its mode this week";
	return {};
}

std::string modeNameTextId(Mode mode)
{
	static constexpr std::array<const char *, MODE_COUNT> names = {"rainbow", "air", "water", "fire", "earth"};
	return std::string("new-horizons.conflux.nexus.mode.") + names.at(static_cast<size_t>(mode));
}
}
