/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "../../lib/pathfinder/CGPathNode.h"

namespace stewardReminder
{
inline bool canEnterToday(const CGPathNode & node)
{
	return node.turns == 0
		&& (node.layer == EPathfindingLayer::LAND || node.layer == EPathfindingLayer::SAIL)
		&& node.accessible != EPathAccessibility::BLOCKED && node.accessible != EPathAccessibility::FLYABLE
		&& node.action != EPathNodeAction::UNKNOWN && node.action != EPathNodeAction::BLOCKING_VISIT
		&& node.action != EPathNodeAction::TELEPORT_BLOCKING_VISIT;
}

inline bool canEnterToday(const CPathsInfo & paths, const int3 & tile)
{
	return canEnterToday(*paths.getPathInfo(tile, EPathfindingLayer::LAND))
		|| canEnterToday(*paths.getPathInfo(tile, EPathfindingLayer::SAIL));
}
}
