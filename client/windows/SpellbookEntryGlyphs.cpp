/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "SpellbookEntryGlyphs.h"
#include "../GameEngine.h"
#include "render/CAnimation.h"
#include "render/Canvas.h"
#include "render/CanvasImage.h"
#include "render/IImage.h"
#include "render/IRenderHandler.h"
#include "../../lib/GameLibrary.h"
#include "../../lib/filesystem/ResourcePath.h"
#include <unordered_map>
#include "../../lib/spells/CSpell.h"
#include "../../lib/spells/SpellSchoolHandler.h"

namespace spellbookGlyphs
{
namespace
{
void plotPattern(Canvas & to, int ox, int oy, const char * const * rows, int h,
	const std::function<ColorRGBA(char)> & palette)
{
	for(int y = 0; y < h; ++y)
	{
		const char * row = rows[y];
		for(int x = 0; row[x] != '\0'; ++x)
		{
			if(row[x] == '.' || row[x] == ' ')
				continue;
			to.drawColor(Rect(ox + x, oy + y, 1, 1), palette(row[x]));
		}
	}
}
}

ColorRGBA schoolDiamondColor(SpellSchool school)
{
	if(!school.hasValue())
		return ColorRGBA(188, 152, 86, 255);
	const auto * handler = LIBRARY->spellSchoolHandler->getById(school);
	if(!handler)
		return ColorRGBA(188, 152, 86, 255);
	const std::string key = handler->getJsonKey();
	if(key.find("light") != std::string::npos)
		return ColorRGBA(236, 198, 74, 255);
	if(key.find("shadow") != std::string::npos)
		return ColorRGBA(116, 68, 152, 255);
	if(key.find("nature") != std::string::npos)
		return ColorRGBA(78, 146, 86, 255);
	if(key.find("havoc") != std::string::npos || key.find("fire") != std::string::npos)
		return ColorRGBA(218, 86, 36, 255);
	if(key.find("sorcery") != std::string::npos || key.find("water") != std::string::npos)
		return ColorRGBA(56, 124, 224, 255);
	if(key.find("chaos") != std::string::npos)
		return ColorRGBA(178, 48, 72, 255);
	if(key.find("air") != std::string::npos)
		return ColorRGBA(88, 188, 196, 255);
	if(key.find("earth") != std::string::npos)
		return ColorRGBA(158, 114, 58, 255);
	return ColorRGBA(188, 152, 86, 255);
}

EffectGlyph effectGlyphFor(const CSpell & spell, const newHorizonsMagic::SpellEffectPreview & preview)
{
	if(preview.labelKey.empty())
		return EffectGlyph::NONE;
	const std::string key = spell.getJsonKey();
	if(key == "new-horizons:confusion")
		return EffectGlyph::RANDOM;
	constexpr std::string_view prefix = "new-horizons.spellbook.effect.";
	if(!preview.labelKey.starts_with(prefix))
		return EffectGlyph::NONE;
	const std::string_view label = std::string_view(preview.labelKey).substr(prefix.size());
	if(label == "healing" || label == "regeneration" || label == "restoration" || label == "restorationPool")
		return EffectGlyph::HEAL;
	if(label == "damage" || label == "lifeDrain" || label == "poison" || label == "plague"
		|| label == "hex" || label == "storm" || label == "naturesWrath" || label == "pandemonium"
		|| label == "implosion" || label == "vines" || label == "holyWrath" || label == "handOfFate"
		|| label == "soulReaper" || label == "earthquakeField" || label == "mines")
		return EffectGlyph::DAMAGE;
	if(label == "guardianSpirit" || label == "transfigure" || label == "holyArmor")
		return EffectGlyph::SHIELD;
	if(label == "sanctuary" || label == "bless" || label == "curse" || label == "livingArmor"
		|| label == "forgetfulness" || label == "heavenlyGale" || label == "vampirism"
		|| label == "doom" || label == "morale" || label == "soulChain")
		return EffectGlyph::DURATION;
	if(key == "new-horizons:summonLivingArmor" || key == "new-horizons:elementalConvergence"
		|| key == "new-horizons:phantomArmy" || key == "new-horizons:entangle"
		|| key == "new-horizons:spellLock" || key == "new-horizons:crusade"
		|| key == "new-horizons:massBless" || key == "new-horizons:massCurse"
		|| key == "new-horizons:massSlow" || key == "new-horizons:massSorrow")
		return EffectGlyph::DURATION;
	return EffectGlyph::NONE;
}

void drawManaOrb(Canvas & to, int x, int y, bool unavailable)
{
	static const char * const orb[7] = {
		"..ooo..",
		".oHllo.",
		"oHlbbbo",
		"olbbbdo",
		"obbdddo",
		".odddo.",
		"..ooo..",
	};
	plotPattern(to, x, y, orb, 7, [unavailable](char ch) {
		if(unavailable)
		{
			switch(ch)
			{
				case 'o': return ColorRGBA(58, 22, 18, 255);
				case 'H': return ColorRGBA(224, 178, 172, 255);
				case 'l': return ColorRGBA(168, 86, 78, 255);
				case 'b': return ColorRGBA(126, 46, 38, 255);
				default:  return ColorRGBA(88, 28, 24, 255);
			}
		}
		switch(ch)
		{
			case 'o': return ColorRGBA(18, 34, 78, 255);
			case 'H': return ColorRGBA(225, 244, 255, 255);
			case 'l': return ColorRGBA(120, 198, 255, 255);
			case 'b': return ColorRGBA(44, 118, 224, 255);
			default:  return ColorRGBA(24, 62, 160, 255);
		}
	});
}

void drawSchoolDiamond(Canvas & to, int cx, int y, SpellSchool school)
{
	const ColorRGBA fill = schoolDiamondColor(school);
	const ColorRGBA rim(36, 22, 10, 255);
	const ColorRGBA highlight(
		static_cast<uint8_t>(std::min(255, fill.r + 70)),
		static_cast<uint8_t>(std::min(255, fill.g + 70)),
		static_cast<uint8_t>(std::min(255, fill.b + 70)), 255);
	static const char * const gem[7] = {
		"...o...",
		"..oho..",
		".ohffo.",
		"offfffo",
		".offfo.",
		"..ofo..",
		"...o...",
	};
	plotPattern(to, cx - 3, y, gem, 7, [&](char ch) {
		if(ch == 'o') return rim;
		if(ch == 'h') return highlight;
		return fill;
	});
}

void drawDivider(Canvas & to, int cx, int y, int halfWidth)
{
	const ColorRGBA rule(118, 86, 50, 200);
	const ColorRGBA pipRim(104, 72, 38, 230);
	const ColorRGBA pipCore(210, 174, 120, 255);
	if(halfWidth > 3)
	{
		to.drawColor(Rect(cx - halfWidth, y, halfWidth - 2, 1), rule);
		to.drawColor(Rect(cx + 3, y, halfWidth - 2, 1), rule);
	}
	to.drawColor(Rect(cx, y - 1, 1, 1), pipRim);
	to.drawColor(Rect(cx - 1, y, 1, 1), pipRim);
	to.drawColor(Rect(cx + 1, y, 1, 1), pipRim);
	to.drawColor(Rect(cx, y + 1, 1, 1), pipRim);
	to.drawColor(Rect(cx, y, 1, 1), pipCore);
}

void drawEffectGlyph(Canvas & to, EffectGlyph glyph, int x, int y, bool unavailable)
{
	if(glyph == EffectGlyph::NONE)
		return;
	if(glyph == EffectGlyph::DAMAGE)
	{
		static const char * const burst[7] = {
			"...r...",
			".r.y.r.",
			"..ryr..",
			"ryyYyr.",
			"..ryr..",
			".r.y.r.",
			"...r...",
		};
		plotPattern(to, x, y, burst, 7, [unavailable](char ch) {
			if(unavailable) return ColorRGBA(108, 42, 32, 255);
			if(ch == 'Y') return ColorRGBA(255, 224, 96, 255);
			if(ch == 'y') return ColorRGBA(236, 138, 38, 255);
			return ColorRGBA(178, 52, 22, 255);
		});
		return;
	}
	if(glyph == EffectGlyph::DURATION)
	{
		static const char * const hourglass[7] = {
			".ooooo.",
			"..oso..",
			"...s...",
			"..oso..",
			"..sss..",
			"..sss..",
			".ooooo.",
		};
		plotPattern(to, x, y, hourglass, 7, [unavailable](char ch) {
			if(unavailable) return ch == 'o' ? ColorRGBA(72, 42, 34, 255) : ColorRGBA(146, 108, 86, 255);
			return ch == 'o' ? ColorRGBA(104, 68, 28, 255) : ColorRGBA(232, 198, 114, 255);
		});
		return;
	}
	if(glyph == EffectGlyph::SHIELD)
	{
		static const char * const shield[7] = {
			"ooooooo",
			"ofhfhfo",
			"ofhhhfo",
			"offfffo",
			".offfo.",
			"..ofo..",
			"...o...",
		};
		plotPattern(to, x, y, shield, 7, [unavailable](char ch) {
			if(unavailable) return ch == 'o' ? ColorRGBA(62, 26, 22, 255) : ColorRGBA(136, 62, 52, 255);
			if(ch == 'o') return ColorRGBA(58, 18, 14, 255);
			if(ch == 'h') return ColorRGBA(240, 184, 124, 255);
			return ColorRGBA(186, 48, 38, 255);
		});
		return;
	}
	if(glyph == EffectGlyph::HEAL)
	{
		static const char * const cross[7] = {
			"..ooo..",
			"..ogo..",
			"oogggoo",
			"oggGggo",
			"oogggoo",
			"..ogo..",
			"..ooo..",
		};
		plotPattern(to, x, y, cross, 7, [unavailable](char ch) {
			if(unavailable) return ch == 'o' ? ColorRGBA(38, 52, 34, 255) : ColorRGBA(98, 118, 88, 255);
			if(ch == 'o') return ColorRGBA(28, 72, 24, 255);
			if(ch == 'G') return ColorRGBA(126, 224, 102, 255);
			return ColorRGBA(58, 152, 54, 255);
		});
		return;
	}
	if(glyph == EffectGlyph::RANDOM)
	{
		static const char * const die[7] = {
			"ooooooo",
			"odwwoow",
			"owwwwww",
			"owwdwww",
			"owwwwww",
			"owdwwdo",
			"ooooooo",
		};
		plotPattern(to, x, y, die, 7, [](char ch) {
			if(ch == 'o' || ch == 'd') return ColorRGBA(56, 36, 20, 255);
			return ColorRGBA(236, 220, 188, 255);
		});
	}
}

void drawBypassMagicResistance(Canvas & to, int x, int y)
{
	static const char * const slashed[7] = {
		"ooooooo",
		"oppppwo",
		"opppwro",
		"oppwrop",
		".owrpo.",
		".wrpo..",
		"..ro...",
	};
	plotPattern(to, x, y, slashed, 7, [](char ch) {
		switch(ch)
		{
			case 'o': return ColorRGBA(42, 24, 58, 255);
			case 'p': return ColorRGBA(112, 74, 152, 255);
			case 'w': return ColorRGBA(242, 224, 196, 255);
			default:  return ColorRGBA(186, 48, 38, 255);
		}
	});
}

void drawSpellSwirlBackdrop(Canvas & to, int cx, int cy)
{
	// Extract the authentic spellbook swirl background at runtime from the
	// player's own installed SPELLS.def via per-pixel mode across original H3
	// spell frames (0..69). Zero copyrighted pixels are stored or redistributed.
	static std::shared_ptr<CanvasImage> cached;
	static bool attempted = false;
	if(!attempted)
	{
		attempted = true;
		auto anim = ENGINE->renderHandler().loadAnimation(AnimationPath::builtin("Spells"), EImageBlitMode::SIMPLE);
		if(anim)
		{
			const size_t frameLimit = std::min<size_t>(anim->size(0), 70);
			Point size(0, 0);
			std::vector<std::shared_ptr<IImage>> frames;
			frames.reserve(frameLimit);
			for(size_t i = 0; i < frameLimit; ++i)
			{
				auto img = anim->getImage(static_cast<int>(i), 0, false);
				if(!img)
					continue;
				const Point dims = img->dimensions();
				if(dims.x <= 0 || dims.y <= 0)
					continue;
				if(size.x == 0)
					size = dims;
				if(dims == size)
					frames.push_back(std::move(img));
			}
			if(size.x > 0 && size.y > 0 && frames.size() >= 8)
			{
				const size_t pixelCount = static_cast<size_t>(size.x) * static_cast<size_t>(size.y);
				std::vector<std::vector<uint32_t>> snapshots;
				snapshots.reserve(frames.size());
				Canvas scratch(size, CanvasScalingPolicy::IGNORE);
				for(const auto & frame : frames)
				{
					scratch.drawColor(Rect(Point(0, 0), size), ColorRGBA(0, 0, 0, 0));
					scratch.draw(frame, Point(0, 0));
					std::vector<uint32_t> row(pixelCount);
					for(int y = 0; y < size.y; ++y)
						for(int x = 0; x < size.x; ++x)
						{
							const ColorRGBA px = scratch.getPixel(Point(x, y));
							row[static_cast<size_t>(y) * size.x + x] =
								(uint32_t(px.r) << 24) | (uint32_t(px.g) << 16) | (uint32_t(px.b) << 8) | uint32_t(px.a);
						}
					snapshots.push_back(std::move(row));
				}

				auto out = ENGINE->renderHandler().createImage(size, CanvasScalingPolicy::IGNORE);
				Canvas outCanvas = out->getCanvas();
				outCanvas.drawColor(Rect(Point(0, 0), size), ColorRGBA(0, 0, 0, 0));

				std::unordered_map<uint32_t, int> freq;
				for(int y = 0; y < size.y; ++y)
				{
					for(int x = 0; x < size.x; ++x)
					{
						const size_t idx = static_cast<size_t>(y) * size.x + x;
						freq.clear();
						uint32_t bestKey = 0;
						int bestCount = 0;
						for(const auto & snap : snapshots)
						{
							const uint32_t key = snap[idx];
							const int cnt = ++freq[key];
							if(cnt > bestCount)
							{
								bestCount = cnt;
								bestKey = key;
							}
						}
						// Require at least 3 matching frames to eliminate unique spell artwork.
						if(bestCount >= 3)
						{
							const ColorRGBA col(
								static_cast<uint8_t>((bestKey >> 24) & 0xFF),
								static_cast<uint8_t>((bestKey >> 16) & 0xFF),
								static_cast<uint8_t>((bestKey >> 8) & 0xFF),
								static_cast<uint8_t>(bestKey & 0xFF));
							if(col.a > 0)
								outCanvas.drawPoint(Point(x, y), col);
						}
					}
				}
				cached = std::move(out);
			}
		}
	}
	if(!cached)
		return;
	const Point size = cached->dimensions();
	to.draw(cached->getCanvas(), Point(cx - size.x / 2, cy - size.y / 2));
}
}
