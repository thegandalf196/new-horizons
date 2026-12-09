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
	/// Academy Arcane Ward Tent: removes the oldest harmful spell effect, 1 + S/20 Mana.
	ARCANE_WARD,
	/// Fortress Witch's Hut: 30 + S HP and one random Nature or Shadow buff at Spell Power S.
	WITCH_HUT,
	/// Stronghold Shaman's Yurt: a tonic restoring a share of the HP its next melee strike removes.
	SHAMAN_TONIC,
	/// Rampart, Inferno, Necropolis, Dungeon and Conflux keep their single-target treatment
	/// until their multi-target actions (slice C2) replace it.
	SINGLE_TARGET_TREATMENT
};

DLL_LINKAGE Kind kindOf(FactionID manufacture);
/// Whether the kind restores creature HP under Cure's rules (wounds, then casualties).
DLL_LINKAGE bool restoresHealth(Kind kind);

DLL_LINKAGE int64_t hospitallerTreatment(int supply);
DLL_LINKAGE int32_t arcaneWardMana(int supply);
DLL_LINKAGE int64_t witchHutTreatment(int supply);
DLL_LINKAGE int32_t witchHutSpellPower(int supply);
/// 35% + 0.25 percentage points per Supply.
DLL_LINKAGE int32_t yurtTonicBasisPoints(int supply);
/// 65 + 2.25S HP, rounded down.
DLL_LINKAGE int64_t yurtTonicCap(int supply);

/// value × percent / 100, rounded down, without overflow for non-negative inputs.
DLL_LINKAGE int64_t scalePercent(int64_t value, int64_t percent);
/// value × basisPoints / 10000, rounded down, saturating.
DLL_LINKAGE int64_t scaleBasisPoints(int64_t value, int64_t basisPoints);
}
