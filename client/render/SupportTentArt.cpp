/*
 * Faction First Aid Tent recolouring, part of VCMI / New Horizons.
 * Authors: listed in AUTHORS; GNU General Public License v2.0 or later.
 * See license.txt for the complete license.
 */
#include "StdInc.h"
#include "SupportTentArt.h"

#include "../../lib/json/JsonNode.h"

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace supportTentArt
{
namespace
{
constexpr std::array<double, 3> LUMA{0.2126, 0.7152, 0.0722};
constexpr int STANDING_DEATH_FRAMES = 2; // later death poses show the flag edge-on: fill only

double luma(const uint8_t * p)
{
	return LUMA[0] * p[0] + LUMA[1] * p[1] + LUMA[2] * p[2];
}

double luma(const RGB & c)
{
	return LUMA[0] * c[0] + LUMA[1] * c[1] + LUMA[2] * c[2];
}

int clampByte(double value)
{
	return static_cast<int>(std::clamp(std::lround(value), 0L, 255L));
}

struct Stop
{
	double at;
	std::array<double, 3> color;
};

std::array<Stop, 4> tones(const RGB & mid, const std::array<double, 3> & light)
{
	std::array<double, 3> low{};
	std::array<double, 3> dark{};
	std::array<double, 3> middle{};
	for(int i = 0; i < 3; ++i)
	{
		low[i] = std::round(mid[i] * 0.27) + 3;
		dark[i] = std::round(mid[i] * 0.08);
		middle[i] = mid[i];
	}
	return {{{0, dark}, {49, low}, {145, middle}, {255, light}}};
}

std::array<double, 3> fade(const RGB & from, const RGB & to, double t)
{
	std::array<double, 3> result{};
	for(int i = 0; i < 3; ++i)
		result[i] = std::round(from[i] + (to[i] - from[i]) * t);
	return result;
}

std::array<double, 3> shade(double gray, const std::array<Stop, 4> & stops)
{
	for(size_t i = 1; i < stops.size(); ++i)
		if(gray <= stops[i].at || i + 1 == stops.size())
		{
			const double t = (gray - stops[i - 1].at) / (stops[i].at - stops[i - 1].at);
			std::array<double, 3> result{};
			for(int c = 0; c < 3; ++c)
				result[c] = stops[i - 1].color[c] + t * (stops[i].color[c] - stops[i - 1].color[c]);
			return result;
		}
	return stops.back().color;
}

RGB rgbOf(const uint8_t * p)
{
	return {p[0], p[1], p[2]};
}

bool isPiping(const RGB & c)
{
	return c[0] - c[2] > 29 && c[0] - c[1] > 26;
}

bool isNeutralCloth(const RGB & c)
{
	return std::max({c[0], c[1], c[2]}) - std::min({c[0], c[1], c[2]}) < 55;
}

void store(uint8_t * p, const std::array<double, 3> & c)
{
	for(int i = 0; i < 3; ++i)
		p[i] = static_cast<uint8_t>(clampByte(c[i]));
}

RGB readRGB(const JsonNode & node, const char * what)
{
	const auto & list = node.Vector();
	if(list.size() != 3)
		throw std::runtime_error(std::string("Support Tent recipe colour must have three channels: ") + what);
	RGB result{};
	for(int i = 0; i < 3; ++i)
	{
		const auto value = list[i].Integer();
		if(value < 0 || value > 255)
			throw std::runtime_error(std::string("Support Tent recipe colour out of range: ") + what);
		result[i] = static_cast<int>(value);
	}
	return result;
}

Placement readPlacement(const JsonNode & node)
{
	const auto & list = node.Vector();
	if(list.size() != 4 || list[2].Integer() <= 0 || list[3].Integer() <= 0)
		throw std::runtime_error("Support Tent recipe placement must be [left, top, width, height]");
	return {static_cast<int>(list[0].Integer()), static_cast<int>(list[1].Integer()),
		static_cast<int>(list[2].Integer()), static_cast<int>(list[3].Integer())};
}

FlagRows readRows(const JsonNode & node)
{
	FlagRows rows;
	rows.top = static_cast<int>(node["top"].Integer());
	rows.bottom = static_cast<int>(node["bottom"].Integer());
	rows.left = static_cast<int>(node["left"].Integer());
	for(const auto & knot : node["rightEdge"].Vector())
		rows.rightEdge.push_back({static_cast<int>(knot.Vector().at(0).Integer()), static_cast<int>(knot.Vector().at(1).Integer())});
	if(rows.bottom <= rows.top || rows.rightEdge.empty())
		throw std::runtime_error("Support Tent recipe flag rows are empty");
	return rows;
}

int rightEdgeAt(const FlagRows & rows, int y)
{
	const auto & k = rows.rightEdge;
	if(y <= k.front()[0])
		return k.front()[1];
	for(size_t i = 1; i < k.size(); ++i)
		if(y <= k[i][0])
		{
			const double t = static_cast<double>(y - k[i - 1][0]) / (k[i][0] - k[i - 1][0]);
			return static_cast<int>(std::floor(k[i - 1][1] + t * (k[i][1] - k[i - 1][1])));
		}
	return k.back()[1];
}

/// The flag cloth of one pose: body pixels within the recipe rows.
std::vector<uint8_t> flagArea(const Pixels & stock, const FlagRows & rows)
{
	std::vector<uint8_t> area(static_cast<size_t>(stock.width) * stock.height, 0);
	for(int y = std::max(0, rows.top); y < std::min(stock.height, rows.bottom); ++y)
		for(int x = std::max(0, rows.left); x <= std::min(stock.width - 1, rightEdgeAt(rows, y)); ++x)
			area[static_cast<size_t>(y) * stock.width + x] = stock.at(x, y)[3] > 0;
	return area;
}

/// Neutral fabric light under the flag, interpolated across darker crest pixels.
std::vector<double> flagLight(const Pixels & stock, const std::vector<uint8_t> & area)
{
	std::vector<double> light(area.size(), 0);
	for(int x = 0; x < stock.width; ++x)
	{
		std::vector<std::pair<int, double>> samples;
		bool any = false;
		for(int y = 0; y < stock.height; ++y)
		{
			const size_t i = static_cast<size_t>(y) * stock.width + x;
			light[i] = luma(stock.at(x, y));
			if(!area[i])
				continue;
			any = true;
			const auto * p = stock.at(x, y);
			if(p[0] - p[2] <= 9 && light[i] >= 138)
				samples.emplace_back(y, light[i]);
		}
		if(!any)
			continue;
		for(int y = 0; y < stock.height; ++y)
		{
			const size_t i = static_cast<size_t>(y) * stock.width + x;
			const auto * p = stock.at(x, y);
			if(!area[i] || (p[0] - p[2] <= 9 && light[i] >= 138))
				continue;
			if(samples.empty())
			{
				light[i] = 181;
				continue;
			}
			auto upper = std::lower_bound(samples.begin(), samples.end(), y,
				[](const auto & s, int row){ return s.first < row; });
			if(upper == samples.begin())
				light[i] = upper->second;
			else if(upper == samples.end())
				light[i] = samples.back().second;
			else
			{
				const auto lower = std::prev(upper);
				const double t = static_cast<double>(y - lower->first) / (upper->first - lower->first);
				light[i] = lower->second + t * (upper->second - lower->second);
			}
		}
	}
	return light;
}

Placement standingPlacement(const Pixels & stock, const std::vector<uint8_t> & area)
{
	int left = stock.width, top = stock.height, right = -1, bottom = -1;
	int areaLeft = stock.width, areaTop = stock.height, areaRight = -1, areaBottom = -1;
	for(int y = 0; y < stock.height; ++y)
		for(int x = 0; x < stock.width; ++x)
		{
			if(!area[static_cast<size_t>(y) * stock.width + x])
				continue;
			areaLeft = std::min(areaLeft, x); areaTop = std::min(areaTop, y);
			areaRight = std::max(areaRight, x); areaBottom = std::max(areaBottom, y);
			const auto * p = stock.at(x, y);
			const bool crest = p[0] - p[2] > 10 || luma(p) < 113;
			if(crest && y >= 151 && y < 161 && x >= 192 && x < 205)
			{
				left = std::min(left, x); top = std::min(top, y);
				right = std::max(right, x); bottom = std::max(bottom, y);
			}
		}
	if(right < 0)
		return {areaLeft + 3, areaTop + 2, std::min(11, areaRight + 1 - areaLeft - 5), std::min(9, areaBottom + 1 - areaTop - 2)};
	return {left, top, std::max(6, std::min(right + 1 - left, 12)), std::max(7, std::min(bottom + 1 - top, 9))};
}

void paintFlag(Pixels & result, const Pixels & stock, const std::vector<uint8_t> & area,
	const FactionRecipe & faction, const std::optional<Pixels> & emblem, const Placement & place, double slope)
{
	const auto light = flagLight(stock, area);
	for(int y = 0; y < stock.height; ++y)
		for(int x = 0; x < stock.width; ++x)
		{
			const size_t i = static_cast<size_t>(y) * stock.width + x;
			if(!area[i])
				continue;
			const double factor = 0.67 + 0.46 * std::clamp((light[i] - 125) / 130, 0.0, 1.0);
			store(result.at(x, y), {faction.flag[0] * factor + 11, faction.flag[1] * factor + 11, faction.flag[2] * factor + 11});
		}
	if(!emblem || place.width <= 0 || place.height <= 0)
		return;
	const auto cover = emblemCoverage(*emblem, place.width, place.height, slope);
	for(int yy = 0; yy < place.height; ++yy)
		for(int xx = 0; xx < place.width; ++xx)
		{
			const double a = cover[static_cast<size_t>(yy) * place.width + xx];
			const int x = place.left + xx;
			const int y = place.top + yy;
			if(a <= 0 || !result.contains(x, y) || !area[static_cast<size_t>(y) * stock.width + x])
				continue;
			const double field = std::clamp((light[static_cast<size_t>(y) * stock.width + x] - 130) / 125, 0.0, 1.0);
			const double lit = (0.56 + 0.60 * field) * (0.98 - 0.27 * yy / std::max(place.height - 1, 1))
				* (1.04 - 0.14 * xx / std::max(place.width - 1, 1));
			const double k = std::clamp(lit - 0.14, 0.0, 1.0);
			auto * p = result.at(x, y);
			std::array<double, 3> blended{};
			for(int c = 0; c < 3; ++c)
				blended[c] = p[c] * (1 - a) + (faction.inkLow[c] + k * (faction.inkHigh[c] - faction.inkLow[c])) * a;
			store(p, blended);
		}
}

/// Edge-on death poses keep a plain shaded flag without an emblem.
void fillEdgeOnFlag(Pixels & result, const Pixels & stock, const std::vector<uint8_t> & area, const RGB & flag)
{
	int left = stock.width, top = stock.height, right = -1, bottom = -1;
	for(int y = 0; y < stock.height; ++y)
		for(int x = 0; x < stock.width; ++x)
			if(area[static_cast<size_t>(y) * stock.width + x])
			{
				left = std::min(left, x); top = std::min(top, y); right = std::max(right, x); bottom = std::max(bottom, y);
			}
	if(right < 0)
		return;
	std::vector<double> highlight(right - left + 1, 180);
	std::vector<int> valid;
	for(int x = left; x <= right; ++x)
	{
		std::vector<double> bright;
		for(int y = top; y <= bottom; ++y)
			if(area[static_cast<size_t>(y) * stock.width + x] && luma(stock.at(x, y)) >= 146)
				bright.push_back(luma(stock.at(x, y)));
		if(bright.empty())
			continue;
		std::sort(bright.begin(), bright.end());
		const double pos = 0.65 * (bright.size() - 1);
		const size_t lo = static_cast<size_t>(std::floor(pos));
		const size_t hi = std::min(bright.size() - 1, lo + 1);
		highlight[x - left] = bright[lo] + (pos - lo) * (bright[hi] - bright[lo]);
		valid.push_back(x - left);
	}
	for(int x = left; x <= right; ++x)
		for(int y = top; y <= bottom; ++y)
		{
			if(!area[static_cast<size_t>(y) * stock.width + x])
				continue;
			double s = valid.empty() ? 0.77 + 0.24 * std::clamp((180.0 - 145) / 110, 0.0, 1.0)
				: 0.77 + 0.24 * std::clamp((highlight[x - left] - 145) / 110, 0.0, 1.0);
			s *= (x == left || x == right) ? 0.86 : 1.0;
			s *= (y == top || y == bottom) ? 0.88 : 1.0;
			store(result.at(x, y), {std::min(255.0, flag[0] * s + 8), std::min(255.0, flag[1] * s + 8), std::min(255.0, flag[2] * s + 8)});
		}
}

/// Conflux: vertical cloth panels following the roof silhouette below the flag.
void paintPanels(Pixels & result, const Pixels & stock, const FactionRecipe & faction, int flagBottom)
{
	const int h = stock.height;
	auto inRoof = [&](int x, int y){ return stock.at(x, y)[3] > 0 && y >= flagBottom - 1 && y < 259 && x >= 170 && x <= 242; };
	int rim = -1;
	for(int y = 0; y < h && rim < 0; ++y)
	{
		int span = 0, red = 0;
		for(int x = 170; x <= std::min(242, stock.width - 1); ++x)
			if(inRoof(x, y))
			{
				++span;
				red += isPiping(rgbOf(stock.at(x, y)));
			}
		if(red >= 4 && span >= 23)
			rim = y + 1;
	}
	if(rim < 0)
		return;
	std::vector<double> left(h, NAN), right(h, NAN);
	for(int y = 0; y <= rim && y < h; ++y)
	{
		std::vector<int> xs;
		for(int x = 170; x <= std::min(242, stock.width - 1); ++x)
			if(inRoof(x, y))
				xs.push_back(x);
		if(xs.size() >= 3)
		{
			left[y] = xs.front();
			right[y] = xs.back();
		}
	}
	int first = -1, last = -1;
	for(int y = 0; y < h; ++y)
		if(!std::isnan(left[y])) { if(first < 0) first = y; last = y; }
	if(first < 0)
		return;
	for(int y = 0; y < h; ++y)
	{
		if(std::isnan(left[y]))
		{
			if(y < first) { left[y] = left[first]; right[y] = right[first]; }
			else if(y > last) { left[y] = left[last]; right[y] = right[last]; }
			else
			{
				int a = y - 1; while(std::isnan(left[a])) --a;
				int b = y + 1; while(std::isnan(left[b])) ++b;
				const double t = static_cast<double>(y - a) / (b - a);
				left[y] = left[a] + t * (left[b] - left[a]);
				right[y] = right[a] + t * (right[b] - right[a]);
			}
		}
	}
	const int panels = static_cast<int>(faction.panels.size());
	const std::array<double, 3> fadeTo{238, 223, 202};
	auto dye = [&](int side, double gray)
	{
		const auto & c = faction.panels[side];
		std::array<double, 3> light{};
		for(int i = 0; i < 3; ++i)
			light[i] = c[i] + (fadeTo[i] - c[i]) * 0.64;
		return shade(gray, tones(c, light));
	};
	for(int y = std::max(0, flagBottom - 1); y < h; ++y)
	{
		const double ramp = std::max(0, y - rim);
		const double l = left[y] - 0.15 * ramp;
		const double r = right[y] + 0.40 * ramp;
		const double width = std::max(r - l + 1, 1.0);
		const double limit = std::min(245.0, 234 + 0.44 * ramp);
		for(int x = 170; x < std::min(static_cast<int>(std::ceil(limit)), stock.width); ++x)
		{
			const auto * p = stock.at(x, y);
			if(p[3] == 0 || x >= limit)
				continue;
			const RGB original = rgbOf(p);
			if(isPiping(original))
			{
				store(result.at(x, y), shade(luma(original), tones(faction.trim, fade(faction.trim, {215, 199, 157}, 0.58))));
				continue;
			}
			if(!isNeutralCloth(original))
				continue;
			const double u = std::clamp((x - l + 0.5) / width, 0.0, 0.999) * panels;
			const int side = std::min(static_cast<int>(u), panels - 1);
			const double frac = u - side;
			const double gray = luma(original);
			const double seam = std::min(0.29, 2.05 / width);
			const double prev = 0.48 * std::clamp((seam - frac) / seam, 0.0, 1.0);
			const double next = 0.48 * std::clamp((frac - (1 - seam)) / seam, 0.0, 1.0);
			const auto mid = dye(side, gray);
			const auto before = dye(std::max(side - 1, 0), gray);
			const auto after = dye(std::min(side + 1, panels - 1), gray);
			std::array<double, 3> mixed{};
			for(int c = 0; c < 3; ++c)
				mixed[c] = mid[c] * (1 - prev - next) + before[c] * prev + after[c] * next;
			store(result.at(x, y), mixed);
		}
	}
}
}

namespace
{
constexpr int SPECIAL_COLOURS = 8;

/// The engine's special-palette shadow alphas: indices 1 and 7 are a shadow border (25%),
/// 4 and 6 a shadow body (50%); 2 and 3 only where the palette still carries their marker colours.
int shadowAlpha(const IndexedFrame & frame, uint8_t index)
{
	switch(index)
	{
		case 1: case 7: return 64;
		case 4: case 6: return 128;
		case 2: return frame.palette[2] == RGB{255, 100, 255} ? 64 : 0;
		case 3: return frame.palette[3] == RGB{255, 50, 255} ? 128 : 0;
		default: return 0;
	}
}

/// No painted pixel may extend beyond the original body.
void keepStockBody(Pixels & result, const Pixels & stock)
{
	for(int y = 0; y < stock.height; ++y)
		for(int x = 0; x < stock.width; ++x)
			if(stock.at(x, y)[3] == 0)
				std::fill_n(result.at(x, y), 4, 0);
}
}

Pixels::Pixels(int width, int height)
	: width(width)
	, height(height)
	, rgba(static_cast<size_t>(width) * height * 4, 0)
{
}

RGB tint(const RGB & original, const FactionRecipe & faction)
{
	const double gray = luma(original);
	if(isPiping(original))
	{
		const auto c = shade(gray, tones(faction.trim, fade(faction.trim, {215, 199, 157}, 0.58)));
		return {clampByte(c[0]), clampByte(c[1]), clampByte(c[2])};
	}
	if(isNeutralCloth(original) && !faction.keepIvoryCloth)
	{
		const std::array<double, 3> light{static_cast<double>(faction.clothLight[0]),
			static_cast<double>(faction.clothLight[1]), static_cast<double>(faction.clothLight[2])};
		const auto c = shade(gray, tones(faction.clothMid, light));
		return {clampByte(c[0]), clampByte(c[1]), clampByte(c[2])};
	}
	return original;
}

RGB panelColour(const RGB & original, const FactionRecipe & faction, double u)
{
	if(faction.panels.empty() || isPiping(original) || !isNeutralCloth(original))
		return isPiping(original) ? tint(original, faction) : original;
	const int panels = static_cast<int>(faction.panels.size());
	const int side = std::min(static_cast<int>(std::clamp(u, 0.0, 0.999) * panels), panels - 1);
	const auto & c = faction.panels[side];
	const std::array<double, 3> light{c[0] + (238 - c[0]) * 0.64, c[1] + (223 - c[1]) * 0.64, c[2] + (202 - c[2]) * 0.64};
	const auto dye = shade(luma(original), tones(c, light));
	return {clampByte(dye[0]), clampByte(dye[1]), clampByte(dye[2])};
}

std::vector<double> emblemCoverage(const Pixels & master, int width, int height, double slope)
{
	std::vector<double> result(static_cast<size_t>(width) * height, 0);
	int left = master.width, top = master.height, right = -1, bottom = -1;
	for(int y = 0; y < master.height; ++y)
		for(int x = 0; x < master.width; ++x)
			if(master.at(x, y)[3] > 0)
			{
				left = std::min(left, x); top = std::min(top, y); right = std::max(right, x); bottom = std::max(bottom, y);
			}
	if(right < 0 || width <= 0 || height <= 0)
		return result;
	const double w = right - left + 1;
	const double h = bottom - top + 1;
	for(int y = 0; y < height; ++y)
		for(int x = 0; x < width; ++x)
		{
			const double sx = slope != 0 ? x - slope * (y - (height - 1) / 2.0) : x;
			const int x0 = std::max(0, static_cast<int>(std::floor(sx * w / width)));
			const int x1 = std::min(static_cast<int>(w), static_cast<int>(std::ceil((sx + 1) * w / width)));
			const int y0 = std::max(0, static_cast<int>(std::floor(y * h / height)));
			const int y1 = std::min(static_cast<int>(h), static_cast<int>(std::ceil((y + 1) * h / height)));
			double sum = 0;
			int count = 0;
			for(int yy = y0; yy < y1; ++yy)
				for(int xx = x0; xx < x1; ++xx)
				{
					sum += master.at(left + xx, top + yy)[3] / 255.0;
					++count;
				}
			const double average = count ? sum / count : 0;
			result[static_cast<size_t>(y) * width + x] = std::clamp((average - 0.06) / 0.85, 0.0, 1.0);
		}
	return result;
}

Pixels paintFrame(const Pixels & stock, const Recipe & recipe, const FactionRecipe & faction,
	const std::optional<Pixels> & emblem, int group, int frame)
{
	Pixels result = stock;
	const bool panels = !faction.panels.empty();
	if(!panels)
		for(int y = 0; y < stock.height; ++y)
			for(int x = 0; x < stock.width; ++x)
			{
				auto * p = result.at(x, y);
				if(p[3] == 0)
					continue;
				const auto c = tint(rgbOf(p), faction);
				p[0] = static_cast<uint8_t>(c[0]); p[1] = static_cast<uint8_t>(c[1]); p[2] = static_cast<uint8_t>(c[2]);
			}

	const bool dying = group == 5;
	if(dying && (frame < 0 || frame >= static_cast<int>(recipe.deathRows.size()) + 4))
		return result;
	const FlagRows & rows = dying ? (frame < STANDING_DEATH_FRAMES ? recipe.deathRows[frame] : recipe.edgeOnRows.at(frame - STANDING_DEATH_FRAMES))
		: recipe.standingRows;
	const auto area = flagArea(stock, rows);
	if(panels)
		paintPanels(result, stock, faction, rows.bottom);
	if(dying && frame >= STANDING_DEATH_FRAMES)
	{
		fillEdgeOnFlag(result, stock, area, faction.flag);
		return result;
	}
	Placement place;
	if(group == 2)
		place = recipe.idlePlacements[frame % recipe.idlePlacements.size()];
	else if(dying)
		place = recipe.deathPlacements[frame];
	else
		place = standingPlacement(stock, area);
	paintFlag(result, stock, area, faction, emblem, place, dying && frame == 0 ? recipe.deathSlope : 0);
	keepStockBody(result, stock);
	return result;
}

Pixels bodyPixels(const IndexedFrame & frame)
{
	Pixels result(frame.width, frame.height);
	for(int y = 0; y < frame.height; ++y)
		for(int x = 0; x < frame.width; ++x)
		{
			const auto index = frame.index[static_cast<size_t>(y) * frame.width + x];
			if(index < SPECIAL_COLOURS)
				continue;
			const auto & c = frame.palette[index];
			auto * p = result.at(x, y);
			p[0] = static_cast<uint8_t>(c[0]); p[1] = static_cast<uint8_t>(c[1]); p[2] = static_cast<uint8_t>(c[2]); p[3] = 255;
		}
	return result;
}

Pixels shadowPixels(const IndexedFrame & frame)
{
	Pixels result(frame.width, frame.height);
	for(int y = 0; y < frame.height; ++y)
		for(int x = 0; x < frame.width; ++x)
		{
			const auto index = frame.index[static_cast<size_t>(y) * frame.width + x];
			const int alpha = index < SPECIAL_COLOURS ? shadowAlpha(frame, index) : 0;
			result.at(x, y)[3] = static_cast<uint8_t>(alpha);
		}
	return result;
}

Recipe Recipe::fromJson(const JsonNode & config)
{
	Recipe recipe;
	recipe.standingRows = readRows(config["standingFlag"]);
	const auto & idle = config["idlePlacements"].Vector();
	const auto & death = config["deathFlags"].Vector();
	const auto & edgeOn = config["edgeOnDeathFlags"].Vector();
	if(idle.size() != recipe.idlePlacements.size() || death.size() != recipe.deathRows.size() || edgeOn.size() != 4)
		throw std::runtime_error("Support Tent recipe pose tables have the wrong size");
	for(size_t i = 0; i < idle.size(); ++i)
		recipe.idlePlacements[i] = readPlacement(idle[i]);
	for(size_t i = 0; i < death.size(); ++i)
	{
		recipe.deathRows[i] = readRows(death[i]);
		recipe.deathPlacements[i] = readPlacement(death[i]["emblem"]);
	}
	for(const auto & rows : edgeOn)
		recipe.edgeOnRows.push_back(readRows(rows));
	recipe.deathSlope = config["deathSlope"].Float();
	return recipe;
}

FactionRecipe Recipe::factionFromJson(const JsonNode & config)
{
	FactionRecipe faction;
	faction.clothMid = readRGB(config["clothMid"], "clothMid");
	faction.clothLight = readRGB(config["clothLight"], "clothLight");
	faction.trim = readRGB(config["trim"], "trim");
	faction.flag = readRGB(config["flag"], "flag");
	faction.inkLow = readRGB(config["inkLow"], "inkLow");
	faction.inkHigh = readRGB(config["inkHigh"], "inkHigh");
	faction.keepIvoryCloth = config["keepIvoryCloth"].Bool();
	for(const auto & panel : config["panels"].Vector())
		faction.panels.push_back(readRGB(panel, "panels"));
	faction.emblem = config["emblem"].String();
	return faction;
}
}
