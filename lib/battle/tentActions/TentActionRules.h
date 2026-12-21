/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "../../constants/EntityIdentifiers.h"
#include <cstdint>

/// Supply-scaled values of the faction First Aid Tent actions (siege machine rework,
/// owner handoff 2026-12-08). Pure arithmetic shared by the server, previews, the AI
/// and the equipment texts. S is the Tent's effective Supply.
namespace tentActions
{
enum class Kind : uint8_t
{
	/// The plain First Aid Tent, or a faction Tent of a hero without the shared rules.
	PLAIN_TREATMENT,
	/// Castle Hospitaller Pavilion: one surviving friendly living stack, 60 + 2S HP.
	HOSPITALLER,
	/// Rampart Grove Sanctuary: friendly stacks in radius 1, 25 + 0.9S per stack from 75 + 2.5S pool.
	GROVE_SANCTUARY,
	/// Academy Arcane Ward Tent: removes the oldest harmful spell effect, 1 + S/20 Mana.
	ARCANE_WARD,
	/// Inferno Pain Altar: sacrifice donor HP (2:3 rounded up) to restore up to 80 + 2.5S HP.
	PAIN_ALTAR,
	/// Necropolis Embalmer's Pavilion: radius 1 fumes (20 + 0.75S) healing Undead and damaging living on both sides.
	EMBALMERS_PAVILION,
	/// Dungeon Shadow Apothecary: treat one ally for 25 + 0.9S HP and optionally relocate 1 + S/30 hexes.
	SHADOW_APOTHECARY,
	/// Stronghold Shaman's Yurt: a tonic restoring a share of the HP its next melee strike removes.
	SHAMAN_TONIC,
	/// Fortress Mire Coven Lodge: 30 + S HP and one random Nature or Shadow buff at Spell Power S.
	WITCH_HUT,
	/// Conflux Elemental Sanctuary: 40 + 1.5S HP to selected Elemental + 30 + 1.25S split to non-opposing allies.
	ELEMENTAL_SANCTUARY
};

DLL_LINKAGE Kind kindOf(FactionID manufacture);
/// Whether the kind restores creature HP under Cure's rules (wounds, then casualties).
DLL_LINKAGE bool restoresHealth(Kind kind);
/// Whether the kind uses the slice-C2 multi-target / area / two-step planner.
DLL_LINKAGE bool isMultiTargetKind(Kind kind);
/// Whether the kind aims at a radius-1 area center hex (Rampart, Necropolis).
DLL_LINKAGE bool isAreaKind(Kind kind);
/// Whether the kind uses a two-step battlefield selector (Inferno, Dungeon).
DLL_LINKAGE bool isTwoStepKind(Kind kind);
/// Opposing Elemental family mask (Air<->Earth, Fire<->Water), or 0 for non-Elementals.
DLL_LINKAGE uint8_t opposingElementalFamily(uint8_t familyMask);

DLL_LINKAGE int64_t hospitallerTreatment(int supply);
DLL_LINKAGE int64_t grovePerStack(int supply);
DLL_LINKAGE int64_t grovePool(int supply);
DLL_LINKAGE int32_t arcaneWardMana(int supply);
DLL_LINKAGE int64_t painAltarBudget(int supply);
/// Donor HP sacrificed for actually restoring restoredHP: ceil(2 * restoredHP / 3).
DLL_LINKAGE int64_t painAltarSacrifice(int64_t restoredHP);
/// Maximum restoration affordable by a donor able to sacrifice up to maxSacrifice HP: floor(3 * maxSacrifice / 2).
DLL_LINKAGE int64_t painAltarMaxAffordableRestore(int64_t maxSacrifice);
DLL_LINKAGE int64_t embalmerFumes(int supply);
DLL_LINKAGE int64_t shadowApothecaryTreatment(int supply);
DLL_LINKAGE int32_t shadowApothecaryRange(int supply);
DLL_LINKAGE int64_t witchHutTreatment(int supply);
DLL_LINKAGE int32_t witchHutSpellPower(int supply);
/// 35% + 0.25 percentage points per Supply.
DLL_LINKAGE int32_t yurtTonicBasisPoints(int supply);
/// 65 + 2.25S HP, rounded down.
DLL_LINKAGE int64_t yurtTonicCap(int supply);
DLL_LINKAGE int64_t elementalSanctuaryPrimary(int supply);
DLL_LINKAGE int64_t elementalSanctuarySecondary(int supply);

/// value × percent / 100, rounded down, without overflow for non-negative inputs.
DLL_LINKAGE int64_t scalePercent(int64_t value, int64_t percent);
/// value × basisPoints / 10000, rounded down, saturating.
DLL_LINKAGE int64_t scaleBasisPoints(int64_t value, int64_t basisPoints);
}
