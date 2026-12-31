/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "LeadershipEfficiencyBadge.h"

class Canvas;
class Point;

/// Hard Leadership's marker for preserved overflow: the number of creatures that go into
/// battle, in gold, deliberately distinct from the red broken-sword efficiency badge.
namespace hardLeadershipPresentation
{
/// A garrison slot's badge query returns this minus the number that fights for preserved overflow.
constexpr int OVER_LIMIT_BADGE = -2;

leadershipPresentation::BadgeSize overLimitBadgeSize(leadershipPresentation::BadgeRole role);
void drawOverLimitBadge(Canvas & canvas, const Point & position, int fighting, leadershipPresentation::BadgeRole role);
}
