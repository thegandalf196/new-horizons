/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "ResistanceTypes.h"
#include "../../bonuses/BonusEnum.h"

VCMI_LIB_NAMESPACE_BEGIN

class JsonNode;

/// The `resistance` block of the captured New Horizons magic rules: its keys,
/// their ranges and the table that says how Magic Resistance treats each
/// hostile timed effect. A game keeps the block it was started with, so a key
/// is read from the captured rules and never from the installed files.
///
/// `rulesetVersion` stays 1 until the rules are installed for players: until
/// then only tests and developer saves hold a block, and one written before a
/// key existed is refused when it is loaded.
namespace resistance
{
/// One row of `resistance.effects`. The key of a row is a spell identifier or
/// `status:<identity>` for an effect built in code.
struct EffectRow
{
	EffectKind kind = EffectKind::UNAFFECTED;
	/// Bonus type names whose value is the magnitude; NUMERIC rows only.
	std::vector<std::string> magnitude;
	MagnitudeRounding rounding = MagnitudeRounding::TOWARD_ZERO;

	bool operator==(const EffectRow &) const = default;
};

/// The numbers of the block that magical damage and hostile effects read.
/// All zero for rules without the block.
struct MagicRules
{
	/// Defense a Magic Shot is measured against instead of the target's own.
	int32_t magicShotReferenceDefense = 0;
	/// Points Precise Casting removes from the Magic Resistance an effect meets.
	int32_t effectPenetrationBasisPoints = 0;
	/// Share of an effect that Insistent Formula keeps, by rank; index 0 is no rank.
	std::array<int32_t, 4> insistentFloorPercentByRank = {};
	/// Divisor of the Spell Points returned for resisted damage; 0 without the block.
	int32_t refundDivisor = 0;

	bool operator==(const MagicRules &) const = default;

	DLL_LINKAGE static MagicRules fromCapturedRules(const JsonNode & magicRules);
};

/// Refuses a malformed `resistance` block and one in an older magic ruleset,
/// naming the key or the effect row at fault. Rules without the block are
/// valid, whatever their ruleset.
DLL_LINKAGE void validateRules(const JsonNode & magicRules);

/// Refuses a malformed effect table, naming the row. Also used for the
/// installed table before it is merged into a block.
DLL_LINKAGE void validateEffectRows(const JsonNode & effects);

/// The row of one effect in the captured rules; empty when the rules have no
/// row for it, which a caller treats as UNAFFECTED and reports.
DLL_LINKAGE std::optional<EffectRow> effectRow(const JsonNode & magicRules, const std::string & key);

/// Copies the rows of the installed table into the block's `effects`. A row
/// the block already has is kept, so a game's own rows win.
DLL_LINKAGE void mergeInstalledEffects(JsonNode & block, const JsonNode & installedEffects);

/// True when a numeric row names the bonus type as its magnitude.
DLL_LINKAGE bool rowScales(const EffectRow & row, BonusType type);

/// Refuses an effect table that leaves one of the required keys (the hostile
/// timed spells of the game) without a row, or holds a `status:` row with no
/// runtime binding (ResistanceEffects.h). Names every key at fault. Rules
/// without the block are not read.
DLL_LINKAGE void refuseIncompleteEffects(const JsonNode & magicRules, const std::vector<std::string> & requiredKeys);

/// At the start of a game whose rules hold the block: merges the installed
/// table into the block, then refuses as above. Rules without the block are
/// left as they are.
DLL_LINKAGE void completeCapturedEffects(JsonNode & magicRules, const JsonNode & installedEffects,
	const std::vector<std::string> & requiredKeys);
}

VCMI_LIB_NAMESPACE_END
