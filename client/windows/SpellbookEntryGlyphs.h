/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "../../lib/constants/EntityIdentifiers.h"
#include "../../lib/spells/SpellEffectPreview.h"

class Canvas;
class CSpell;

namespace spellbookGlyphs
{
/// One icon = one meaning across the native spellbook grid.
enum class EffectGlyph : uint8_t
{
	NONE,
	DAMAGE,
	DURATION,
	SHIELD,
	HEAL,
	RANDOM
};

/// Color for the centered school diamond above a spell name.
ColorRGBA schoolDiamondColor(SpellSchool school);

/// Picks the single unambiguous effect glyph for a spell's readout.
/// Temporary summons and timed buffs/debuffs share DURATION (hourglass).
EffectGlyph effectGlyphFor(const CSpell & spell, const newHorizonsMagic::SpellEffectPreview & preview);

void drawManaOrb(Canvas & to, int x, int y, bool unavailable);
void drawSchoolDiamond(Canvas & to, int cx, int y, SpellSchool school);
void drawDivider(Canvas & to, int cx, int y, int halfWidth);
void drawEffectGlyph(Canvas & to, EffectGlyph glyph, int x, int y, bool unavailable);
void drawBypassMagicResistance(Canvas & to, int x, int y);
/// Draws a warm-brown symmetrical spellbook swirl backdrop behind custom
/// transparent NH spell icons (zero copyrighted pixels redistributed).
void drawSpellSwirlBackdrop(Canvas & to, int cx, int cy);
}
