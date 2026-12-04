/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "MageGuildHotspots.h"
#include "CCastleInterface.h"
#include "GovernorResearchUI.h"
#include "GUIClasses.h"
#include "InfoWindows.h"
#include "../GameEngine.h"
#include "../CPlayerInterface.h"
#include "../GameInstance.h"
#include "../../lib/callback/CCallback.h"
#include "../../lib/mapObjects/GovernorProjects.h"
#include "../gui/WindowHandler.h"
#include "events/InputHandler.h"
#include "../widgets/Images.h"
#include "render/Canvas.h"
#include "../render/Colors.h"
#include "render/IImage.h"

#include <cmath>

namespace
{
class MageGuildExteriorHotspot final : public CPicture
{
	struct OutlineSegment
	{
		Point from;
		Point to;
	};

	bool hovered = false;
	std::vector<OutlineSegment> hoverOutline;
	std::function<bool(const Point &, int)> excludesInput;
	static constexpr const char * HOVER_TEXT = "Adventure Spells";

	static void appendClosedOutline(const std::vector<Point> & points, std::vector<OutlineSegment> & result)
	{
		if(points.size() < 3)
			return;

		std::vector<Point> simplified;
		simplified.reserve(points.size());
		for(const auto & point : points)
		{
			while(simplified.size() >= 2)
			{
				const auto & a = simplified[simplified.size() - 2];
				const auto & b = simplified.back();
				const auto cross = static_cast<long long>(b.x - a.x) * (point.y - b.y)
					- static_cast<long long>(b.y - a.y) * (point.x - b.x);
				if(cross != 0)
					break;
				simplified.pop_back();
			}
			simplified.push_back(point);
		}

		if(simplified.size() < 3)
			return;

		result.reserve(result.size() + simplified.size());
		for(size_t index = 0; index < simplified.size(); ++index)
			result.push_back({simplified[index], simplified[(index + 1) % simplified.size()]});
	}

	void cacheConfiguredArchOutline()
	{
		if(pos.w <= 2 || pos.h <= 2)
			return;

		// Opaque custom pictures cannot provide a keyed contour, so scale the
		// established arched opening profile to their configured picture bounds.
		const int left = 0;
		const int right = pos.w - 1;
		const int top = 0;
		const int bottom = pos.h - 1;
		const int halfWidth = (right - left) / 2;
		const int rise = std::max(1, std::min(halfWidth * 86 / 100, (pos.h - 1) / 3));
		const int springY = top + rise;
		constexpr int arcSegments = 40;
		std::vector<Point> outline;
		outline.reserve(arcSegments + 3);

		for(int step = 0; step <= arcSegments; ++step)
		{
			const double t = static_cast<double>(step) / arcSegments;
			const double normalized = 2.0 * t - 1.0;
			const double curve = std::sqrt(std::max(0.0, 1.0 - normalized * normalized));
			const int x = left + static_cast<int>(std::lround((right - left) * t));
			const int y = springY - static_cast<int>(std::lround(rise * curve));
			outline.emplace_back(x, y);
		}

		outline.emplace_back(right, bottom);
		outline.emplace_back(left, bottom);
		appendClosedOutline(outline, hoverOutline);
	}

	void cacheImageSilhouette()
	{
		const auto surface = getSurface();
		if(!surface || surface->width() <= 1 || surface->height() <= 1)
			return;

		struct RowExtent
		{
			int left = -1;
			int right = -1;
		};

		const int width = surface->width();
		const int height = surface->height();
		std::vector<RowExtent> rows(static_cast<size_t>(height));
		int firstRow = -1;
		int lastRow = -1;
		int widestRow = -1;
		int widest = 0;

		for(int y = 0; y < height; ++y)
		{
			for(int x = 0; x < width; ++x)
			{
				if(surface->isTransparent(Point(x, y)))
					continue;

				if(rows[static_cast<size_t>(y)].left < 0)
					rows[static_cast<size_t>(y)].left = x;
				rows[static_cast<size_t>(y)].right = x;
			}

			const auto & row = rows[static_cast<size_t>(y)];
			if(row.left < 0)
				continue;

			if(firstRow < 0)
				firstRow = y;
			lastRow = y;
			const int rowWidth = row.right - row.left + 1;
			if(rowWidth > widest)
			{
				widest = rowWidth;
				widestRow = y;
			}
		}

		if(firstRow < 0)
			return;

		const auto & topRow = rows[static_cast<size_t>(firstRow)];
		const auto & bottomRow = rows[static_cast<size_t>(lastRow)];
		const int topWidth = topRow.right - topRow.left + 1;
		const int bottomWidth = bottomRow.right - bottomRow.left + 1;
		const bool hasArchedSilhouette = widestRow > firstRow
			&& widestRow - firstRow < (lastRow - firstRow) / 2
			&& topWidth * 4 < widest * 3
			&& bottomWidth * 4 >= widest * 3;
		if(!hasArchedSilhouette)
			return;

		std::vector<Point> outline;
		outline.reserve(static_cast<size_t>((lastRow - firstRow + 1) * 2));
		for(int y = firstRow; y <= lastRow; ++y)
		{
			const auto & row = rows[static_cast<size_t>(y)];
			if(row.left >= 0)
				outline.emplace_back(row.left, y);
		}
		for(int y = lastRow; y >= firstRow; --y)
		{
			const auto & row = rows[static_cast<size_t>(y)];
			if(row.right >= 0)
				outline.emplace_back(row.right, y);
		}

		appendClosedOutline(outline, hoverOutline);
	}

	void cacheHoverOutline()
	{
		cacheImageSilhouette();
		if(hoverOutline.empty())
			cacheConfiguredArchOutline();
	}

	void drawHoverBorder(Canvas & to) const
	{
		if(!hovered)
			return;

		const auto origin = pos.topLeft();
		for(const auto & segment : hoverOutline)
			to.drawLine(
				origin + segment.from,
				origin + segment.to,
				Colors::METALLIC_GOLD,
				Colors::METALLIC_GOLD);
	}

public:
	MageGuildExteriorHotspot(const ImagePath & image, const Point & position, ObjectInstanceID townId,
		std::function<bool(const Point &, int)> excludesInput)
		: CPicture(image, position.x, position.y), excludesInput(std::move(excludesInput))
	{
		cacheHoverOutline();
		addUsedEvents(HOVER);
		setRedrawParent(true);
		addLClickCallback([townId]()
		{
			ENGINE->windows().createAndPushWindow<CMageGuildAdventureSpellWindow>(townId);
		});
		addRClickCallback([]()
		{
			CRClickPopup::createAndPush("View and purchase the fixed Adventure Spell unlock for each Mage Guild tier.");
		});
	}

	bool receiveEvent(const Point & position, int eventType) const override
	{
		return CPicture::receiveEvent(position, eventType) && !excludesInput(position, eventType);
	}

	void hover(bool on) override
	{
		if((on && !ENGINE->input().inputModeSupportsHover()) || hovered == on)
			return;

		hovered = on;
		if(on)
			ENGINE->statusbar()->write(HOVER_TEXT);
		else
			ENGINE->statusbar()->clearIfMatching(HOVER_TEXT);
		redraw();
	}

	void show(Canvas & to) override
	{
		CPicture::show(to);
		drawHoverBorder(to);
	}

	void showAll(Canvas & to) override
	{
		CPicture::showAll(to);
		drawHoverBorder(to);
	}
};

class MageGuildResearchHotspot final : public CIntObject
{
	ObjectInstanceID town;
	std::vector<uint8_t> hitMask;
	std::vector<uint8_t> silhouetteMask;
	std::vector<Rect> outline;
	std::vector<Rect> darkOutline;
	bool hovered = false;

	static const std::vector<Point> & workbenchContour()
	{
		// Native TPMAGE workbench contour: telescope, glassware, scrolls,
		// research box and hanging ribbons share one interactive silhouette.
		static const std::vector<Point> contour =
		{
			Point(0, 129), Point(2, 122), Point(8, 118), Point(7, 113),
			Point(9, 111), Point(18, 111), Point(20, 114), Point(19, 118),
			Point(23, 120), Point(26, 115), Point(34, 115), Point(35, 119),
			Point(40, 123), Point(41, 131), Point(43, 131), Point(41, 123),
			Point(42, 105), Point(44, 101), Point(48, 101), Point(51, 105),
			Point(52, 113), Point(54, 110), Point(58, 106), Point(94, 110),
			Point(97, 116), Point(97, 122), Point(100, 127), Point(100, 134),
			Point(99, 137), Point(111, 137), Point(112, 133), Point(122, 131),
			Point(126, 128), Point(126, 85), Point(123, 84), Point(121, 80),
			Point(102, 89), Point(91, 87), Point(84, 91), Point(83, 94),
			Point(78, 95), Point(73, 89), Point(73, 83), Point(75, 81),
			Point(82, 82), Point(88, 79), Point(92, 71), Point(191, 25),
			Point(195, 26), Point(201, 34), Point(202, 39), Point(201, 46),
			Point(190, 49), Point(140, 72), Point(139, 82), Point(135, 85),
			Point(135, 128), Point(138, 131), Point(148, 134), Point(152, 121),
			Point(151, 113), Point(154, 110), Point(153, 97), Point(155, 95),
			Point(155, 86), Point(157, 84), Point(166, 85), Point(166, 94),
			Point(172, 90), Point(180, 89), Point(186, 91), Point(191, 96),
			Point(194, 101), Point(194, 110), Point(191, 115), Point(187, 119),
			Point(187, 122), Point(184, 127), Point(188, 132), Point(193, 133),
			Point(193, 124), Point(200, 112), Point(244, 112), Point(244, 97),
			Point(247, 92), Point(252, 88), Point(250, 82), Point(253, 80),
			Point(252, 74), Point(255, 72), Point(261, 72), Point(264, 74),
			Point(263, 80), Point(266, 83), Point(264, 88), Point(271, 96),
			Point(273, 93), Point(280, 85), Point(279, 81), Point(279, 77),
			Point(281, 76), Point(280, 70), Point(283, 68), Point(289, 68),
			Point(292, 69), Point(292, 75), Point(294, 77), Point(293, 85),
			Point(300, 90), Point(305, 96), Point(307, 119), Point(320, 54),
			Point(323, 15), Point(323, 8), Point(321, 6), Point(321, 3),
			Point(324, 0), Point(330, 0), Point(334, 1), Point(336, 3),
			Point(334, 7), Point(334, 19), Point(334, 56), Point(340, 83),
			Point(343, 89), Point(357, 88), Point(361, 89), Point(362, 92),
			Point(365, 150), Point(359, 153), Point(336, 153), Point(329, 150),
			Point(329, 145), Point(311, 144), Point(305, 141), Point(301, 149),
			Point(298, 152), Point(281, 153), Point(274, 150), Point(269, 144),
			Point(260, 144), Point(253, 155), Point(240, 155), Point(244, 185),
			Point(241, 186), Point(235, 181), Point(231, 186), Point(228, 186),
			Point(222, 155), Point(213, 155), Point(209, 177), Point(206, 177),
			Point(203, 173), Point(197, 177), Point(195, 176), Point(197, 155),
			Point(193, 153), Point(193, 145), Point(184, 149), Point(176, 146),
			Point(171, 149), Point(161, 149), Point(150, 146), Point(148, 144),
			Point(148, 141), Point(146, 141), Point(138, 143), Point(118, 143),
			Point(115, 152), Point(112, 154), Point(20, 154), Point(19, 148),
			Point(23, 138), Point(18, 141), Point(6, 140), Point(2, 137),
		};
		return contour;
	}

	void cacheHitMask(const std::vector<Rect> & protectedScrolls)
	{
		const auto & contour = workbenchContour();
		hitMask.resize(static_cast<size_t>(pos.w * pos.h));
		silhouetteMask.resize(hitMask.size());
		for(int y = 0; y < pos.h; ++y)
			for(int x = 0; x < pos.w; ++x)
			{
				const double pixelX = x + 0.5;
				const double pixelY = y + 0.5;
				bool inside = false;
				for(size_t i = 0, j = contour.size() - 1; i < contour.size(); j = i++)
				{
					const auto & a = contour[i];
					const auto & b = contour[j];
					if((a.y > pixelY) != (b.y > pixelY)
						&& pixelX < (b.x - a.x) * (pixelY - a.y) / (b.y - a.y) + a.x)
						inside = !inside;
				}
				const Point absolutePoint = pos.topLeft() + Point(x, y);
				const bool isScroll = std::any_of(protectedScrolls.begin(), protectedScrolls.end(),
					[&absolutePoint](const Rect & area) { return area.isInside(absolutePoint); });
				const auto index = static_cast<size_t>(y * pos.w + x);
				silhouetteMask[index] = inside;
				hitMask[index] = inside && !isScroll;
			}
	}

	bool containsLocal(const Point & point) const
	{
		return point.x >= 0 && point.y >= 0 && point.x < pos.w && point.y < pos.h
			&& hitMask[static_cast<size_t>(point.y * pos.w + point.x)] != 0;
	}

	bool silhouetteContains(int x, int y) const
	{
		return x >= 0 && y >= 0 && x < pos.w && y < pos.h
			&& silhouetteMask[static_cast<size_t>(y * pos.w + x)] != 0;
	}

	void cacheOutline(const std::vector<Rect> & protectedScrolls)
	{
		const int width = pos.w + 4;
		const int height = pos.h + 4;
		std::vector<uint8_t> stroke(static_cast<size_t>(width * height));
		for(int y = -1; y <= pos.h; ++y)
			for(int x = -1; x <= pos.w; ++x)
			{
				const bool inside = silhouetteContains(x, y);
				if(inside != silhouetteContains(x - 1, y) || inside != silhouetteContains(x + 1, y)
					|| inside != silhouetteContains(x, y - 1) || inside != silhouetteContains(x, y + 1))
					stroke[static_cast<size_t>((y + 2) * width + x + 2)] = 2;
			}
		// The two pixels straddling the contour are gold; one further pixel
		// provides the dark rim. Do this once, independently of input cutouts.
		for(int y = 1; y < height - 1; ++y)
			for(int x = 1; x < width - 1; ++x)
				if(stroke[static_cast<size_t>(y * width + x)] == 2)
					for(int dy = -1; dy <= 1; ++dy)
						for(int dx = -1; dx <= 1; ++dx)
						{
							auto & pixel = stroke[static_cast<size_t>((y + dy) * width + x + dx)];
							if(pixel == 0)
								pixel = 1;
						}
		for(int y = 0; y < height; ++y)
			for(int x = 0; x < width; ++x)
			{
				const Point absolutePoint = pos.topLeft() + Point(x - 2, y - 2);
				if(std::any_of(protectedScrolls.begin(), protectedScrolls.end(),
					[&absolutePoint](const Rect & area) { return area.isInside(absolutePoint); }))
					stroke[static_cast<size_t>(y * width + x)] = 0;
			}
		for(int y = 0; y < height; ++y)
			for(int x = 0; x < width;)
			{
				const auto color = stroke[static_cast<size_t>(y * width + x)];
				const int from = x++;
				while(x < width && stroke[static_cast<size_t>(y * width + x)] == color)
					++x;
				if(color != 0)
					(color == 2 ? outline : darkOutline).emplace_back(from - 2, y - 2, x - from, 1);
			}
	}

	void drawBorder(Canvas & to) const
	{
		if(!hovered)
			return;
		const ColorRGBA rim(70, 43, 10);
		const ColorRGBA gold(255, 215, 0);
		// Fill native pixel strips so one-pixel runs scale to full opaque blocks.
		// Line endpoints leave gaps at integer UI scales, especially singletons.
		for(const auto & strip : darkOutline)
			to.drawColor(strip + pos.topLeft(), rim);
		for(const auto & strip : outline)
			to.drawColor(strip + pos.topLeft(), gold);
	}

public:
	MageGuildResearchHotspot(ObjectInstanceID town, const std::vector<Rect> & protectedScrolls)
		: CIntObject(LCLICK | SHOW_POPUP | HOVER), town(town)
	{
		pos = Rect(186, 234, 366, 187) + pos.topLeft();
		cacheHitMask(protectedScrolls);
		cacheOutline(protectedScrolls);
		setRedrawParent(true);
	}

	bool receiveEvent(const Point & position, int) const override
	{
		return containsLocal(position - pos.topLeft());
	}

	void clickPressed(const Point &) override
	{
		ENGINE->windows().createAndPushWindow<CGovernorResearchWindow>(town);
	}

	void showPopupWindow(const Point &) override
	{
		const auto & callback = *GAME->interface()->cb;
		std::string text = "Commission the Mage Guild to research additional combat spells.";
		if(newHorizonsGovernors::projectTracksEnabled(callback))
			text += " At dawn, the appointed governor advances work, earns administrative XP and grants governor benefits anywhere inside this town's own jurisdiction.";
		else if(newHorizonsGovernors::projectsEnabled(callback))
			text += " Project work advances at dawn anywhere inside this town's own jurisdiction. Administrative XP and appointment benefits require town residence.";
		else
			text += " Your governor must visit or garrison this town at dawn to advance the work.";
		CRClickPopup::createAndPush(text);
	}

	void hover(bool on) override
	{
		if((on && !ENGINE->input().inputModeSupportsHover()) || hovered == on)
			return;
		hovered = on;
		if(on)
			ENGINE->statusbar()->write("Spell Research");
		else
			ENGINE->statusbar()->clearIfMatching("Spell Research");
		redraw();
	}

	void show(Canvas & to) override
	{
		drawBorder(to);
	}

	void showAll(Canvas & to) override
	{
		drawBorder(to);
	}
};
}

std::shared_ptr<CPicture> createMageGuildExteriorHotspot(const ImagePath & image, const Point & position, ObjectInstanceID town,
	std::function<bool(const Point &, int)> excludesInput)
{
	return std::make_shared<MageGuildExteriorHotspot>(image, position, town, std::move(excludesInput));
}

std::shared_ptr<CIntObject> createMageGuildResearchHotspot(ObjectInstanceID town, const std::vector<Rect> & scrollAreas)
{
	return std::make_shared<MageGuildResearchHotspot>(town, scrollAreas);
}
