/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "CreatureAnimation.h"

// Small registered frames (a variant descriptor's margins inside its width and height
// canvas) are drawn where a full creature frame would place their pixels.
void CreatureAnimation::setFrameRegistration(const Point & margins, const Point & canvas)
{
	frameMargins = margins;
	fullWidth = canvas.x;
	fullHeight = canvas.y;
}

Point CreatureAnimation::frameOffset(const IImage & image, bool facingRight) const
{
	if(frameMargins == Point(0, 0))
		return Point(0, 0);
	return Point(facingRight ? frameMargins.x : fullWidth - frameMargins.x - image.width(), frameMargins.y);
}
