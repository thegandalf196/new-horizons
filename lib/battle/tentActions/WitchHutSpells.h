/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "../../constants/EntityIdentifiers.h"
#include <vcmi/spells/Magic.h>
#include <vector>

class CBattleInfoCallback;
class CGHeroInstance;
namespace battle { class Unit; }

/// The Mire Coven Lodge buff (owner answer Q8, 2026-12-08): one random beneficial
/// single-target Nature or Shadow spell the patient can receive and does not
/// already have, cast at Basic mastery with Spell Power equal to Supply.
namespace tentActions
{
/// The pool, in a stable order: Regeneration, Hydra's Vitality, Vampirism.
DLL_LINKAGE std::vector<SpellID> witchHutSpellPool();
/// Basic mastery, effect power = Supply; the Tent is the (ability) caster.
DLL_LINKAGE void configureWitchHutCast(spells::BattleCast & cast, int spellPower);
/// Pool spells castable on the patient now, in pool order.
DLL_LINKAGE std::vector<SpellID> witchHutBuffs(const CBattleInfoCallback & battle,
	const battle::Unit & healer, const battle::Unit & patient, int spellPower);
/// Regeneration and Hydra's Vitality are otherwise hero-only spells: a hero's cast,
/// or the Mire Coven Lodge casting them as a passive Tent ability.
DLL_LINKAGE bool heroItemOrWitchHutCast(const CBattleInfoCallback & battle, spells::Mode mode,
	const spells::Caster * caster, const CGHeroInstance * castingHero);
}
