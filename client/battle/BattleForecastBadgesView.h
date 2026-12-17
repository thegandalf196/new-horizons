/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "../../lib/Point.h"

class BattleInterface;
class Canvas;

/// The battlefield's casualty badges: the controller fills them from the
/// forecasts of the hovered action, and this draws them. The hop numbers of a
/// Chain Lightning preview are drawn here too.
namespace battleForecastBadges
{
/// Draws the badges of the hovered action on the battlefield canvas, whose
/// origin is the battlefield's corner; the cursor is given in the same terms.
void draw(Canvas & canvas, BattleInterface & owner, const Point & cursor);
}
