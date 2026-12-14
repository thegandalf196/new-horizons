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
DLL_LINKAGE int64_t deferredSpellDamage(int64_t ordinary, const JsonNode * captured,
	const CBattleInfoCallback & battle, const battle::Unit * recipient, PlayerColor spellOwner,
	bool resolvedByMagicResistance = false);
DLL_LINKAGE int64_t factionSpellDamagePreview(int64_t ordinary,
	const CGHeroInstance & hero, const CSpell & spell, const JsonNode & rules);
DLL_LINKAGE int64_t spellDamage(int64_t ordinary, const CastProfile * cast,
	const CBattleInfoCallback & battle, const battle::Unit * recipient, PlayerColor spellOwner, bool magicalDamage = true,
	bool resolvedByMagicResistance = false);
/// Only this cast's new/updated spell bonuses are transformed. Removed bonuses,
/// categorical abilities and non-round lifetime markers remain ordinary.
DLL_LINKAGE void adjustAppliedBonuses(const CastProfile * cast, const CBattleInfoCallback & battle,
	SpellID acceptedSpell, SpellID effectSpell, const std::set<uint32_t> & preexistingRecipientIds,
	SetStackEffect & packet);
}
