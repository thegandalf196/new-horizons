/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "../../lib/battle/BattleHex.h"
#include "../../lib/battle/IBattleInfoCallback.h"

VCMI_LIB_NAMESPACE_BEGIN
class CBattleInfoCallback;
class CSpell;
class CStack;
namespace battle { class Unit; namespace engagement { enum class Chance : uint8_t; struct Forecast; } }
namespace spells { class Caster; enum class Mode; namespace effects { struct SpellEffectValue; } }
VCMI_LIB_NAMESPACE_END

/// What the forecast of a hero spell or a shot must say beyond the plain
/// numbers: a cast that Mirror Scales turn onto another stack, a stack that
/// takes no damage and why, and the shots a stack fires in one volley.
namespace battleSpellHitPreview
{
/// The stack Mirror Scales would turn this cast onto, or null when it lands as aimed.
const CStack * mirrorScalesReceiver(const CBattleInfoCallback & battle, const CSpell & spell,
	const spells::Caster * caster, spells::Mode mode, const battle::Unit & target);
/// "Mirror Scales of the <bearer> will turn this spell onto the <receiver>."
std::string mirrorScalesNote(const battle::Unit & bearer, const CStack & receiver);
/// The short form for the status bar and the Overcharge window: "Mirror Scales turn it onto the <receiver>".
std::string mirrorScalesShortNote(const CStack & receiver);
/// "no damage: Spell Grounding 2" when this damage spell deals nothing to the target; else empty.
std::string zeroDamageNote(const CBattleInfoCallback & battle, const CSpell & spell,
	const spells::Caster * caster, spells::Mode mode, const battle::Unit & target);
/// For a cast aimed at a hex: one sentence per affected stack that takes no damage.
std::string zeroDamageNotesAt(const CBattleInfoCallback & battle, const CSpell & spell,
	const spells::Caster * caster, spells::Mode mode, const BattleHex & hex);
/// The forecast the status bar sums for a spell aimed at the hex, stack by
/// stack: the change of health and of creatures of every stack its effects
/// reach. A recipient's share is what it adds to the effect's running total,
/// so a chain that weakens hop by hop is read in its own order.
std::vector<std::pair<uint32_t, spells::effects::SpellEffectValue>> effectsByStack(const CBattleInfoCallback & battle,
	const CSpell & spell, const spells::Caster * caster, spells::Mode mode, const BattleHex & hex);
/// For a volley of several shots: how many, and the damage of each, which is
/// what each shot's line of the battle log reports; empty for a single shot.
std::string volleyNote(const DamageEstimation & oneShot, int shots);
/// " (with Luck)" when the top of a forecast range needs a lucky strike,
/// " (with double damage)" when it needs a Death Blow or a hero's double damage, and the
/// after-hit chance an end of the range needs after it, as in " (with Luck, Blind)".
std::string chanceNote(battle::engagement::Chance top, const std::string & effect = {});
/// "not forecast (<cause>)" when the fallback has no honest number; empty otherwise.
std::string notForecastText(const battle::engagement::Forecast & shown);
}
