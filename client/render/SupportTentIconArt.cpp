/*
 * Faction First Aid Tent icons, part of VCMI / New Horizons.
 * Authors: listed in AUTHORS; GNU General Public License v2.0 or later.
 * See license.txt for the complete license.
 */
#include "StdInc.h"
#include "SupportTentIconArt.h"

#include <algorithm>
#include <cmath>
#include <tuple>

namespace supportTentIconArt
{
namespace
{
constexpr int AGREEMENT = 24;      // channel distance treated as the same scenery
constexpr int TENT_DIFFERENCE = 18;
/// Scenery differences count as Tent only this close to the recipe polygon: farther away
/// they are scenery the neutral consensus failed to match, never part of the Tent.
constexpr int TENT_EDGE_REACH = 2;

int distance(const uint8_t * a, const uint8_t * b)
{
	return std::max({std::abs(a[0] - b[0]), std::abs(a[1] - b[1]), std::abs(a[2] - b[2])});
}

bool insidePolygon(const std::vector<std::array<int, 2>> & polygon, double x, double y)
{
	bool inside = false;
	for(size_t i = 0, j = polygon.size() - 1; i < polygon.size(); j = i++)
	{
		const double xi = polygon[i][0], yi = polygon[i][1], xj = polygon[j][0], yj = polygon[j][1];
		if((yi > y) != (yj > y) && x < (xj - xi) * (y - yi) / (yj - yi) + xi)
			inside = !inside;
	}
	return inside;
}

/// Morphological open then close of a mask with 3x3 and 5x5 squares.
std::vector<uint8_t> morph(const std::vector<uint8_t> & mask, int w, int h, int radius, bool dilate)
{
	std::vector<uint8_t> out(mask.size(), 0);
	for(int y = 0; y < h; ++y)
		for(int x = 0; x < w; ++x)
		{
			bool any = !dilate;
			for(int dy = -radius; dy <= radius; ++dy)
				for(int dx = -radius; dx <= radius; ++dx)
				{
					const int X = std::clamp(x + dx, 0, w - 1), Y = std::clamp(y + dy, 0, h - 1);
					const bool v = mask[static_cast<size_t>(Y) * w + X];
					any = dilate ? (any || v) : (any && v);
				}
			out[static_cast<size_t>(y) * w + x] = any;
		}
	return out;
}

std::vector<uint8_t> fillHoles(std::vector<uint8_t> mask, int w, int h)
{
	std::vector<uint8_t> outside(mask.size(), 0);
	std::vector<int> stack;
	auto push = [&](int x, int y)
	{
		const size_t i = static_cast<size_t>(y) * w + x;
		if(!mask[i] && !outside[i])
		{
			outside[i] = 1;
			stack.push_back(static_cast<int>(i));
		}
	};
	for(int x = 0; x < w; ++x) { push(x, 0); push(x, h - 1); }
	for(int y = 0; y < h; ++y) { push(0, y); push(w - 1, y); }
	while(!stack.empty())
	{
		const int i = stack.back();
		stack.pop_back();
		const int x = i % w, y = i / w;
		if(x > 0) push(x - 1, y);
		if(x + 1 < w) push(x + 1, y);
		if(y > 0) push(x, y - 1);
		if(y + 1 < h) push(x, y + 1);
	}
	for(size_t i = 0; i < mask.size(); ++i)
		mask[i] = !outside[i];
	return mask;
}
}

Pixels consensusBackdrop(const std::vector<Pixels> & portraits, std::vector<double> & support)
{
	if(portraits.empty())
		return {};
	const int w = portraits.front().width, h = portraits.front().height;
	Pixels result(w, h);
	support.assign(static_cast<size_t>(w) * h, 0);
	std::vector<int> channel(portraits.size());
	for(int y = 0; y < h; ++y)
		for(int x = 0; x < w; ++x)
		{
			std::array<double, 3> estimate{};
			for(int c = 0; c < 3; ++c)
			{
				for(size_t i = 0; i < portraits.size(); ++i)
					channel[i] = portraits[i].at(x, y)[c];
				std::nth_element(channel.begin(), channel.begin() + channel.size() / 2, channel.end());
				estimate[c] = channel[channel.size() / 2];
			}
			int kept = 0;
			for(int round = 0; round < 3; ++round)
			{
				std::array<double, 3> sum{};
				kept = 0;
				for(const auto & portrait : portraits)
				{
					const auto * p = portrait.at(x, y);
					const double d = std::max({std::abs(p[0] - estimate[0]), std::abs(p[1] - estimate[1]), std::abs(p[2] - estimate[2])});
					if(d > AGREEMENT)
						continue;
					++kept;
					for(int c = 0; c < 3; ++c)
						sum[c] += p[c];
				}
				if(kept)
					for(int c = 0; c < 3; ++c)
						estimate[c] = sum[c] / kept;
			}
			auto * out = result.at(x, y);
			for(int c = 0; c < 3; ++c)
				out[c] = static_cast<uint8_t>(std::clamp(std::lround(estimate[c]), 0L, 255L));
			out[3] = 255;
			support[static_cast<size_t>(y) * w + x] = static_cast<double>(kept) / portraits.size();
		}
	return result;
}

Pixels framedCrop(const Pixels & source, double scale, int left, int top, int width, int height)
{
	Pixels result(width, height);
	if(scale <= 0 || source.width <= 0 || source.height <= 0)
		return Pixels();
	for(int y = 0; y < height; ++y)
		for(int x = 0; x < width; ++x)
		{
			std::array<double, 4> sum{};
			double weight = 0;
			if(scale >= 1)
			{
				// Enlarging: bilinear between the four nearest stock pixels.
				const double sx = std::clamp((left + x + 0.5) / scale - 0.5, 0.0, source.width - 1.0);
				const double sy = std::clamp((top + y + 0.5) / scale - 0.5, 0.0, source.height - 1.0);
				const int x0 = static_cast<int>(sx), y0 = static_cast<int>(sy);
				const int x1 = std::min(x0 + 1, source.width - 1), y1 = std::min(y0 + 1, source.height - 1);
				const double fx = sx - x0, fy = sy - y0;
				for(const auto & [px, py, w] : {std::tuple{x0, y0, (1 - fx) * (1 - fy)}, std::tuple{x1, y0, fx * (1 - fy)},
						std::tuple{x0, y1, (1 - fx) * fy}, std::tuple{x1, y1, fx * fy}})
				{
					for(int c = 0; c < 4; ++c)
						sum[c] += source.at(px, py)[c] * w;
					weight += w;
				}
			}
			else
			{
				// Reducing: the area average of the stock pixels under this output pixel.
				const double sx0 = (left + x) / scale, sx1 = (left + x + 1) / scale;
				const double sy0 = (top + y) / scale, sy1 = (top + y + 1) / scale;
				for(int py = static_cast<int>(sy0); py < static_cast<int>(std::ceil(sy1)); ++py)
					for(int px = static_cast<int>(sx0); px < static_cast<int>(std::ceil(sx1)); ++px)
					{
						const double w = (std::min<double>(px + 1, sx1) - std::max<double>(px, sx0)) * (std::min<double>(py + 1, sy1) - std::max<double>(py, sy0));
						if(w <= 0)
							continue;
						const auto * p = source.at(std::clamp(px, 0, source.width - 1), std::clamp(py, 0, source.height - 1));
						for(int c = 0; c < 4; ++c)
							sum[c] += p[c] * w;
						weight += w;
					}
			}
			auto * out = result.at(x, y);
			for(int c = 0; c < 4; ++c)
				out[c] = static_cast<uint8_t>(std::clamp(std::lround(weight > 0 ? sum[c] / weight : 0), 0L, 255L));
		}
	return result;
}

void mirrorFill(Pixels & image, const std::vector<uint8_t> & fill)
{
	const Pixels source = image;
	for(int y = 0; y < image.height; ++y)
	{
		int x = 0;
		while(x < image.width)
		{
			if(!fill[static_cast<size_t>(y) * image.width + x]) { ++x; continue; }
			const int start = x;
			while(x < image.width && fill[static_cast<size_t>(y) * image.width + x])
				++x;
			const int end = x, length = end - start;
			std::vector<int> right, left;
			for(int xx = end; xx < std::min(image.width, end + length); ++xx)
				if(!fill[static_cast<size_t>(y) * image.width + xx])
					right.push_back(xx);
			for(int xx = start - 1; xx >= std::max(0, start - length); --xx)
				if(!fill[static_cast<size_t>(y) * image.width + xx])
					left.push_back(xx);
			if(right.empty() && left.empty())
				continue;
			const bool useRight = right.size() >= left.size() && !right.empty();
			const auto & from = useRight ? right : left;
			for(int j = 0; j < length; ++j)
			{
				const int target = useRight ? end - 1 - j : start + j;
				std::copy_n(source.at(from[j % from.size()], y), 4, image.at(target, y));
			}
		}
	}
}

std::vector<uint8_t> tentSilhouette(const Pixels & tent, const Pixels & neutralBackdrop,
	const std::vector<std::array<int, 2>> & polygon, const FlagBox & pole)
{
	const int w = tent.width, h = tent.height;
	std::vector<uint8_t> diff(static_cast<size_t>(w) * h, 0);
	for(int y = 0; y < h; ++y)
		for(int x = 0; x < w; ++x)
			diff[static_cast<size_t>(y) * w + x] = distance(tent.at(x, y), neutralBackdrop.at(x, y)) > TENT_DIFFERENCE;
	auto mask = morph(morph(diff, w, h, 1, false), w, h, 1, true);
	mask = morph(morph(mask, w, h, 2, true), w, h, 2, false);
	mask = fillHoles(std::move(mask), w, h);
	std::vector<uint8_t> inside(mask.size(), 0);
	if(polygon.size() >= 3)
		for(int y = 0; y < h; ++y)
			for(int x = 0; x < w; ++x)
				inside[static_cast<size_t>(y) * w + x] = insidePolygon(polygon, x + 0.5, y + 0.5);
	const auto nearTent = morph(inside, w, h, TENT_EDGE_REACH, true);
	for(int y = 0; y < h; ++y)
		for(int x = 0; x < w; ++x)
		{
			const size_t i = static_cast<size_t>(y) * w + x;
			auto & m = mask[i];
			m = inside[i] || (m && nearTent[i]);
			if(x >= pole.left && x < pole.left + pole.width && y >= pole.top && y < pole.top + pole.height
				&& distance(tent.at(x, y), neutralBackdrop.at(x, y)) > TENT_DIFFERENCE)
				m = 1;
		}
	return mask;
}

void recolourTent(Pixels & image, const std::vector<uint8_t> & mask, const supportTentArt::FactionRecipe & faction)
{
	const bool panels = !faction.panels.empty();
	for(int y = 0; y < image.height; ++y)
	{
		int left = image.width, right = -1;
		for(int x = 0; x < image.width; ++x)
			if(mask[static_cast<size_t>(y) * image.width + x])
			{
				left = std::min(left, x);
				right = std::max(right, x);
			}
		for(int x = left; x <= right; ++x)
		{
			if(!mask[static_cast<size_t>(y) * image.width + x])
				continue;
			auto * p = image.at(x, y);
			const supportTentArt::RGB original{p[0], p[1], p[2]};
			supportTentArt::RGB c = original;
			if(!panels)
				c = supportTentArt::tint(original, faction);
			else if(right - left >= 2)
				c = supportTentArt::panelColour(original, faction, (x - left + 0.5) / (right - left + 1));
			p[0] = static_cast<uint8_t>(c[0]); p[1] = static_cast<uint8_t>(c[1]); p[2] = static_cast<uint8_t>(c[2]);
		}
	}
}

void paintIconFlag(Pixels & image, const FlagBox & box, const supportTentArt::FactionRecipe & faction, const Pixels * folds)
{
	const auto luma = [](const uint8_t * p) { return 0.2126 * p[0] + 0.7152 * p[1] + 0.0722 * p[2]; };
	if(!folds)
	{
		// No stock banner here: a plain flag inside the box (its outermost pixels keep the stock pole edge).
		for(int y = box.top + 1; y < box.top + box.height - 1; ++y)
			for(int x = box.left + 1; x < box.left + box.width - 1; ++x)
				if(image.contains(x, y))
				{
					auto * p = image.at(x, y);
					p[0] = static_cast<uint8_t>(faction.flag[0]); p[1] = static_cast<uint8_t>(faction.flag[1]);
					p[2] = static_cast<uint8_t>(faction.flag[2]); p[3] = 255;
				}
		return;
	}
	// The stock banner: right of the pole column, above the bottom row. Its folds shade the colour as on the
	// battle banner; its dark crest pixels take the light of the surrounding cloth, so no symbol remains.
	double bright = 0;
	int samples = 0;
	for(int y = box.top; y < box.top + box.height - 1; ++y)
		for(int x = box.left + 1; x < box.left + box.width; ++x)
			if(folds->contains(x, y) && folds->at(x, y)[3] > 0 && luma(folds->at(x, y)) >= 138)
			{
				bright += luma(folds->at(x, y));
				++samples;
			}
	const double cloth = samples ? bright / samples : 181;
	for(int y = box.top; y < box.top + box.height - 1; ++y)
		for(int x = box.left + 1; x < box.left + box.width; ++x)
		{
			if(!image.contains(x, y) || !folds->contains(x, y) || folds->at(x, y)[3] == 0)
				continue;
			const double light = luma(folds->at(x, y)) >= 138 ? luma(folds->at(x, y)) : cloth;
			const double factor = 0.67 + 0.46 * std::clamp((light - 125) / 130, 0.0, 1.0);
			auto * p = image.at(x, y);
			for(int c = 0; c < 3; ++c)
				p[c] = static_cast<uint8_t>(std::clamp(std::lround(faction.flag[c] * factor + 11), 0L, 255L));
			p[3] = 255;
		}
}

Pixels composite(const Pixels & backdrop, const Pixels & tent, const std::vector<uint8_t> & mask)
{
	Pixels result = backdrop;
	for(int y = 0; y < result.height; ++y)
		for(int x = 0; x < result.width; ++x)
			if(mask[static_cast<size_t>(y) * result.width + x] && tent.contains(x, y))
				std::copy_n(tent.at(x, y), 4, result.at(x, y));
	return result;
}

std::vector<uint8_t> connectedBody(const Pixels & image, int seedX, int seedY)
{
	std::vector<uint8_t> mask(static_cast<size_t>(image.width) * image.height, 0);
	if(!image.contains(seedX, seedY) || image.at(seedX, seedY)[3] == 0)
		return mask;
	std::vector<std::pair<int, int>> stack{{seedX, seedY}};
	mask[static_cast<size_t>(seedY) * image.width + seedX] = 1;
	while(!stack.empty())
	{
		const auto [x, y] = stack.back();
		stack.pop_back();
		for(int dy = -1; dy <= 1; ++dy)
			for(int dx = -1; dx <= 1; ++dx)
			{
				const int X = x + dx, Y = y + dy;
				if(!image.contains(X, Y) || image.at(X, Y)[3] == 0)
					continue;
				auto & m = mask[static_cast<size_t>(Y) * image.width + X];
				if(!m)
				{
					m = 1;
					stack.emplace_back(X, Y);
				}
			}
	}
	return mask;
}

void neutraliseCloth(Pixels & image, const std::vector<uint8_t> & mask)
{
	for(int y = 0; y < image.height; ++y)
		for(int x = 0; x < image.width; ++x)
			if(mask[static_cast<size_t>(y) * image.width + x])
			{
				auto * p = image.at(x, y);
				const auto grey = static_cast<uint8_t>(std::clamp(std::lround(0.2126 * p[0] + 0.7152 * p[1] + 0.0722 * p[2]), 0L, 255L));
				p[0] = p[1] = p[2] = grey;
			}
}
}
