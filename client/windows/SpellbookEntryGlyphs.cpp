/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "SpellbookEntryGlyphs.h"
#include "render/Canvas.h"
#include "../../lib/GameLibrary.h"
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
	// Classic Heroes III spellbook cartouche silhouette: symmetrical soft sepia
	// wash with subtle darker swirl edge arcs, drawn behind transparent NH icons.
	constexpr int halfW = 32;
	constexpr int halfH = 22;
	for(int dy = -halfH; dy <= halfH; ++dy)
	{
		const double ny = static_cast<double>(dy) / static_cast<double>(halfH);
		// Slight scalloped waist taper for a classic scrolled medallion feel
		const double taper = 1.0 - 0.12 * std::abs(ny) - 0.55 * ny * ny;
		if(taper <= 0.05)
			continue;
		const int rowHalfW = static_cast<int>(halfW * std::sqrt(taper));
		if(rowHalfW < 2)
			continue;
		const bool isEdge = std::abs(dy) >= halfH - 2;
		const ColorRGBA fill = isEdge ? ColorRGBA(118, 76, 38, 96) : ColorRGBA(152, 108, 62, 52);
		to.drawColorBlended(Rect(cx - rowHalfW, cy + dy, rowHalfW * 2 + 1, 1), fill);
		// Crisp darker rim pixels left & right
		to.drawColorBlended(Rect(cx - rowHalfW, cy + dy, 2, 1), ColorRGBA(104, 64, 30, 128));
		to.drawColorBlended(Rect(cx + rowHalfW - 1, cy + dy, 2, 1), ColorRGBA(104, 64, 30, 128));
	}
	// Four subtle corner curl accents (top-left, top-right, bottom-left, bottom-right)
	const ColorRGBA curl(104, 62, 28, 128);
	const ColorRGBA curlSoft(128, 84, 42, 88);
	for(const int sx : {-1, 1})
	{
		for(const int sy : {-1, 1})
		{
			const int ax = cx + sx * 16;
			const int ay = cy + sy * 11;
			to.drawColorBlended(Rect(ax - 1, ay - 1, 3, 1), curl);
			to.drawColorBlended(Rect(ax + sx * 2, ay, 2, 1), curl);
			to.drawColorBlended(Rect(ax + sx * 3, ay + sy, 2, 1), curlSoft);
			to.drawColorBlended(Rect(ax - sx * 2, ay + sy * 2, 3, 1), curlSoft);
			to.drawColorBlended(Rect(ax - sx * 4, ay + sy * 3, 2, 1), curl);
		}
	}
}
}
