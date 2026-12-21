/*
 * AssetGeneratorPanels.h, part of VCMI / New Horizons
 * License: GNU General Public License v2.0 or later; see license.txt.
 */
#pragma once

#include "render/Canvas.h"
#include "render/IImage.h"

/// Drawing pieces shared by the generated New Horizons hero and exchange window
/// backgrounds: recessed leather panels and window-anchored texture fills.
namespace assetGeneratorPanels
{
inline const ColorRGBA SHADE(45, 31, 20);
inline const ColorRGBA EDGE(128, 100, 75);
inline const ColorRGBA SECTION_LIGHT(174, 139, 82);
inline const ColorRGBA SECTION_INNER(99, 72, 43);

/// Shade on the top/left edges and light on the bottom/right; a section (a major
/// boundary) also gets a brighter light edge and an inner line.
inline void drawRecessed(Canvas & canvas, const Rect & rect, bool section)
{
	const ColorRGBA light = section ? SECTION_LIGHT : EDGE;
	const Point topLeft(rect.x, rect.y);
	const Point topRight(rect.x + rect.w - 1, rect.y);
	const Point bottomLeft(rect.x, rect.y + rect.h - 1);
	const Point bottomRight(rect.x + rect.w - 1, rect.y + rect.h - 1);
	canvas.drawLine(topLeft, topRight, SHADE, SHADE);
	canvas.drawLine(topLeft, bottomLeft, SHADE, SHADE);
	canvas.drawLine(bottomLeft, bottomRight, light, light);
	canvas.drawLine(topRight, bottomRight, light, light);
	if(section)
		canvas.drawBorder(Rect(rect.x + 1, rect.y + 1, rect.w - 2, rect.h - 2), SECTION_INNER);
}

/// A darkened, framed placeholder, as behind army slots and perk icons.
inline void drawSlot(Canvas & canvas, const Rect & rect, bool recessed)
{
	canvas.drawColorBlended(rect, ColorRGBA(0, 0, 0, 36));
	if(recessed)
		drawRecessed(canvas, rect, false);
	else
		canvas.drawBorder(rect, EDGE);
}

/// Fill `region` with `texture` anchored at the canvas origin, so separate
/// regions of one window continue the same texture phase.
inline void drawAnchoredTexture(Canvas & canvas, const std::shared_ptr<IImage> & texture, const Rect & region)
{
	for(int y = region.y; y < region.y + region.h;)
	{
		const int sourceY = y % texture->height();
		const int height = std::min(texture->height() - sourceY, region.y + region.h - y);
		for(int x = region.x; x < region.x + region.w;)
		{
			const int sourceX = x % texture->width();
			const int width = std::min(texture->width() - sourceX, region.x + region.w - x);
			canvas.draw(texture, Point(x, y), Rect(sourceX, sourceY, width, height));
			x += width;
		}
		y += height;
	}
}
}
