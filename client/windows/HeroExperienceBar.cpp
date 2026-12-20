/*
 * HeroExperienceBar.cpp, part of VCMI engine / New Horizons
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#include "StdInc.h"
#include "HeroExperienceBar.h"
#include "render/Canvas.h"

HeroExperienceBar::HeroExperienceBar(Point pos_, Point size_, BarTone tone_)
	: CIntObject(0, pos_), tone(tone_)
{
	pos.w = size_.x;
	pos.h = size_.y;
}

void HeroExperienceBar::setProgress(double ratio)
{
	progress = std::clamp(ratio, 0.0, 1.0);
}

void HeroExperienceBar::setTone(BarTone nextTone)
{
	tone = nextTone;
}

void HeroExperienceBar::show(Canvas & to)
{
	const Rect r(pos.x, pos.y, pos.w, pos.h);
	if(r.w <= 0 || r.h <= 0)
		return;

	// Dark trough background
	to.drawColor(r, ColorRGBA(24, 18, 14, 255));

	// Outer beveled frame: shade on top/left, light on bottom/right
	const ColorRGBA shade(45, 31, 20, 255);
	const ColorRGBA light(128, 100, 75, 255);
	to.drawLine(Point(r.x, r.y), Point(r.x + r.w - 1, r.y), shade, shade);
	to.drawLine(Point(r.x, r.y), Point(r.x, r.y + r.h - 1), shade, shade);
	to.drawLine(Point(r.x, r.y + r.h - 1), Point(r.x + r.w - 1, r.y + r.h - 1), light, light);
	to.drawLine(Point(r.x + r.w - 1, r.y), Point(r.x + r.w - 1, r.y + r.h - 1), light, light);

	// Inner bevel edge
	if(r.w > 4 && r.h > 4)
		to.drawBorder(Rect(r.x + 1, r.y + 1, r.w - 2, r.h - 2), ColorRGBA(15, 10, 8, 255));

	ColorRGBA fillColor(28, 108, 228, 255);
	ColorRGBA topColor(96, 178, 255, 255);
	ColorRGBA bottomColor(16, 72, 170, 255);
	if(tone == BarTone::AMBER)
	{
		fillColor = ColorRGBA(212, 146, 28, 255);
		topColor = ColorRGBA(248, 206, 98, 255);
		bottomColor = ColorRGBA(148, 92, 14, 255);
	}
	else if(tone == BarTone::GREY)
	{
		fillColor = ColorRGBA(118, 114, 108, 255);
		topColor = ColorRGBA(164, 160, 154, 255);
		bottomColor = ColorRGBA(74, 70, 66, 255);
	}

	const int innerW = r.w - 4;
	const int innerH = r.h - 4;
	if(innerW > 0 && innerH > 0)
	{
		const int fillW = static_cast<int>(progress * innerW);
		if(fillW > 0)
		{
			const Rect fillRect(r.x + 2, r.y + 2, fillW, innerH);
			to.drawColor(fillRect, fillColor);
			if(innerH >= 4)
			{
				to.drawColor(Rect(fillRect.x, fillRect.y, fillRect.w, std::max(1, innerH / 3)), topColor);
				to.drawColor(Rect(fillRect.x, fillRect.y + innerH - 2, fillRect.w, 2), bottomColor);
			}
		}
	}
}

void HeroExperienceBar::showAll(Canvas & to)
{
	show(to);
}
