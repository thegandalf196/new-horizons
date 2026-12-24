/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "HardLeadershipPresentation.h"

#include "render/Canvas.h"
#include "../render/Colors.h"
#include "../render/EFont.h"
#include "../../lib/GameLibrary.h"
#include "../../lib/texts/CGeneralTextHandler.h"
#include "../../lib/texts/TextOperations.h"

namespace hardLeadershipPresentation
{
namespace
{
// Native palette: the efficiency badge's dark plate with a gold frame and text.
constexpr ColorRGBA PLATE(23, 17, 14, 255);
constexpr ColorRGBA FRAME(214, 167, 74, 255);
constexpr ColorRGBA GOLD(250, 214, 112, 255);

void frame(Canvas & canvas, const Rect & bounds)
{
	canvas.drawColor(bounds, PLATE);
	canvas.drawColor(Rect(bounds.x, bounds.y, bounds.w, 1), FRAME);
	canvas.drawColor(Rect(bounds.x, bounds.y + bounds.h - 1, bounds.w, 1), FRAME);
	canvas.drawColor(Rect(bounds.x, bounds.y + 1, 1, bounds.h - 2), FRAME);
	canvas.drawColor(Rect(bounds.x + bounds.w - 1, bounds.y + 1, 1, bounds.h - 2), FRAME);
}
}

leadershipPresentation::BadgeSize overLimitBadgeSize(leadershipPresentation::BadgeRole role)
{
	if(role == leadershipPresentation::BadgeRole::PORTRAIT) return {44, 11};
	return {7, 9};
}

void drawOverLimitBadge(Canvas & canvas, const Point & position, int fighting, leadershipPresentation::BadgeRole role)
{
	const auto size = overLimitBadgeSize(role);
	const Rect bounds(position.x, position.y, size.width, size.height);
	frame(canvas, bounds);
	if(role == leadershipPresentation::BadgeRole::PORTRAIT)
	{
		auto text = LIBRARY->generaltexth->translate("new-horizons.leadership.hard.fighting.label");
		boost::replace_all(text, "%FIGHTING%", TextOperations::formatMetric(fighting, 4));
		canvas.drawText(position + Point(size.width / 2, size.height / 2), FONT_TINY, GOLD,
			ETextAlignment::CENTER, text);
		return;
	}
	// Miniature slots have no room for words: a gold exclamation mark.
	canvas.drawColor(Rect(position.x + 3, position.y + 2, 1, 3), GOLD);
	canvas.drawColor(Rect(position.x + 3, position.y + 6, 1, 1), GOLD);
}
}
