/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "GovernorProjectState.h"
#include <algorithm>

namespace newHorizonsGovernors
{
void ProjectState::validate() const
{
	if(type < ProjectType::NONE || type > ProjectType::CHANGE_LIBRARY_FOCUS)
		throw std::runtime_error("Unknown Governor project type");
	for(const auto amount : paidCost)
		if(amount < 0)
			throw std::runtime_error("Negative Governor project payment");
	if(empty())
	{
		if(target != ObjectInstanceID::NONE || spell != SpellID::NONE || owner != PlayerColor::NEUTRAL || targetLevel != 0
			|| requiredWork != 0 || completedWork != 0 || !paidCost.empty() || !targetTiles.empty() || focus != ProjectFocus::NONE)
			throw std::runtime_error("Nonempty inactive Governor project");
		return;
	}
	if(target.getNum() < 0 || !owner.isValidPlayer() || targetLevel < 1 || targetLevel > 5 || requiredWork < 1 || requiredWork > MAX_PROJECT_WORK
		|| completedWork < 0 || completedWork >= requiredWork
		|| (type == ProjectType::MINE_GUARDS && targetLevel != 5)
		|| (type == ProjectType::SPELL_RESEARCH ? spell.getNum() < 0 : spell != SpellID::NONE))
		throw std::runtime_error("Invalid Governor project state");
	if(focus < ProjectFocus::NONE || focus > ProjectFocus::CHAOS
		|| (focus != ProjectFocus::NONE && type != ProjectType::MYSTIC_POND && type != ProjectType::LIBRARY_OBSERVATORY
			&& type != ProjectType::CHANGE_POND_FOCUS && type != ProjectType::CHANGE_LIBRARY_FOCUS))
		throw std::runtime_error("Invalid Governor project focus");
	const bool targeted = type == ProjectType::SALT_THE_EARTH || type == ProjectType::LAND_RECLAMATION;
	if(targeted != !targetTiles.empty() || targetTiles.size() > 5 || targetTiles.size() > static_cast<size_t>(targetLevel)
		|| !std::ranges::is_sorted(targetTiles) || std::adjacent_find(targetTiles.begin(), targetTiles.end()) != targetTiles.end())
		throw std::runtime_error("Invalid Governor project tile batch");
	for(const auto & tile : targetTiles)
		if(tile.x < 0 || tile.y < 0 || tile.z < 0)
			throw std::runtime_error("Invalid Governor project tile");
}

bool ProjectState::requiresProjectTracksFormat() const
{
	return type > ProjectType::MINE_GUARDS || !targetTiles.empty() || focus != ProjectFocus::NONE
		|| ((type == ProjectType::MINE || type == ProjectType::DWELLING || type == ProjectType::FORTIFICATIONS) && targetLevel > 2)
		|| (type == ProjectType::JURISDICTION && targetLevel > 3);
}
}
