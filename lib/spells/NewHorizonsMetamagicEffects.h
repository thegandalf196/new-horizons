/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "SpellEffectScalingProfile.h"
#include "../constants/EntityIdentifiers.h"
#include <span>
#include <set>

class JsonNode;
class CSpell;
namespace spells { class Caster; }
class IBattleInfo;
class CBattleInfoCallback;
class ServerCallback;
struct SetStackEffect;
struct Bonus;
namespace battle { class Unit; }

namespace newHorizonsMetamagic
{
/// Whose damage a hit is. A hero's spell meets the stance of the army it hits (Spread Out, Volley),
/// also when it lands later: a tick, a judgment, an obstacle that the cast left. Creatures' spells and
/// abilities, a moat, and a share of damage that another stack already took do not.
enum class DamageAuthor : int8_t { HERO_SPELL, OTHER };
DLL_LINKAGE DamageAuthor damageAuthor(const spells::Caster * caster);
/// The same for damage that a stored effect deals, from the record that its cast left.
DLL_LINKAGE DamageAuthor storedDamageAuthor(const JsonNode * captured);

DLL_LINKAGE bool isNumericalSpellBonus(const Bonus & bonus, SpellID acceptedSpell, SpellID effectSpell);
DLL_LINKAGE CastProfile captureHeroCastProfile(const CGHeroInstance * hero,
	const IBattleInfo * battle, bool genuineHeroCast, SpellID spell = SpellID());
DLL_LINKAGE CastProfile captureDelayedCastProfile(const spells::Caster * caster);
DLL_LINKAGE int32_t targetFreeEffectivenessBonusPercent(const CastProfile * cast);
DLL_LINKAGE int32_t outgoingDuration(int32_t ordinary, const CastProfile * cast,
	const battle::Unit * recipient);
DLL_LINKAGE int64_t outgoingMagnitude(int64_t ordinary, const CastProfile * cast,
	const battle::Unit * recipient);
/// Capture offensive damage, rather than a status coefficient, exactly once.
DLL_LINKAGE int64_t outgoingDamageMagnitude(int64_t ordinary, const CastProfile * cast,
	const battle::Unit * recipient);
/// Deferred damage never re-reads current hero perks or repeats cast-time scaling.
DLL_LINKAGE CastProfile capturedOffensiveProfile(const JsonNode * captured);
DLL_LINKAGE int64_t deferredSpellDamage(int64_t ordinary, const JsonNode * captured, DamageAuthor author,
	const CBattleInfoCallback & battle, const battle::Unit * recipient, PlayerColor spellOwner,
	bool resolvedByMagicResistance = false, bool bonusesCounted = false);
DLL_LINKAGE int32_t factionSpellDamagePreviewPercent(const CGHeroInstance & hero, const CSpell & spell, const JsonNode & rules);
DLL_LINKAGE int64_t factionSpellDamagePreview(int64_t ordinary,
	const CGHeroInstance & hero, const CSpell & spell, const JsonNode & rules);
/// The bonuses that spellDamage() applies: of the cast, of the faction, and the hero's marks on the recipient.
DLL_LINKAGE int32_t offensiveBonusPercent(const CastProfile * cast, const CBattleInfoCallback & battle, const battle::Unit * recipient);
/// The last step of all spell damage on a stack. The author has no default: every new caller must decide.
/// bonusesCounted: the damage already holds offensiveBonusPercent(), as where the bonuses to spell damage add.
DLL_LINKAGE int64_t spellDamage(int64_t ordinary, const CastProfile * cast, DamageAuthor author,
	const CBattleInfoCallback & battle, const battle::Unit * recipient, PlayerColor spellOwner, bool magicalDamage = true,
	bool resolvedByMagicResistance = false, bool bonusesCounted = false);
/// Only this cast's new/updated spell bonuses are transformed. Removed bonuses,
/// categorical abilities and non-round lifetime markers remain ordinary.
DLL_LINKAGE void adjustAppliedBonuses(const CastProfile * cast, const CBattleInfoCallback & battle,
	SpellID acceptedSpell, SpellID effectSpell, const std::set<uint32_t> & preexistingRecipientIds,
	SetStackEffect & packet);
}
