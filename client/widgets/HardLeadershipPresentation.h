/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "LeadershipEfficiencyBadge.h"

class Canvas;
class Point;

/// Hard Leadership's "Over limit" marker for preserved overflow. It is a
/// capacity warning, deliberately distinct from the red broken-sword
/// efficiency badge: an over-limit stack still fights at full strength.
namespace hardLeadershipPresentation
{
/// Sentinel returned by a garrison slot's badge query for preserved overflow.
constexpr int OVER_LIMIT_BADGE = -2;

leadershipPresentation::BadgeSize overLimitBadgeSize(leadershipPresentation::BadgeRole role);
void drawOverLimitBadge(Canvas & canvas, const Point & position, leadershipPresentation::BadgeRole role);
}
