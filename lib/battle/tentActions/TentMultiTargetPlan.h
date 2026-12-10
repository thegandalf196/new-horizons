/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "TentActionPlan.h"
#include "../BattleHex.h"
#include "../BattleHexArray.h"
#include "../Destination.h"
#include <cstdint>
#include <vector>

class CBattleInfoCallback;
namespace battle { class Unit; }

/// Validated planner for slice-C2 faction Tent actions (Rampart Grove Sanctuary,
/// Inferno Pain Altar, Necropolis Embalmer's Pavilion, Dungeon Shadow Apothecary
/// and Conflux Elemental Sanctuary). Shared by manual legality, the client UI,
/// automatic Tent control, BattleAI, Quick Combat and server execution.
namespace tentActions
{
struct DLL_LINKAGE HealEntry
{
	uint32_t unitId = 0;
	int64_t healBudget = 0;
	int64_t survivorHealedHP = 0;
	int64_t restoredHP = 0;
	int32_t restoredCount = 0;
	bool friendly = true;
	int64_t totalHealedHP() const { return survivorHealedHP + restoredHP; }
};

struct DLL_LINKAGE DamageEntry
{
	uint32_t unitId = 0;
	int64_t damage = 0;
	bool friendly = false;
};

struct DLL_LINKAGE MultiTargetPlan
{
	Kind kind = Kind::PLAIN_TREATMENT;
	bool valid = false;
	BattleHex centerHex = BattleHex::INVALID;
	std::vector<HealEntry> heals;
	std::vector<DamageEntry> damages;
	/// Inferno Pain Altar: donor losing HP to fund recipient's restoration.
	uint32_t donorUnitId = 0;
	int64_t donorSacrificeHP = 0;
	/// Dungeon Shadow Apothecary: patient and optional relocation landing hex.
	uint32_t patientUnitId = 0;
	BattleHex relocateTo = BattleHex::INVALID;

	int64_t totalHealedHP() const;
	int32_t totalRestoredCount() const;
	bool legal() const { return valid; }
};

/// Radius-1 battlefield hexes (center + available neighbours).
DLL_LINKAGE BattleHexArray areaHexes(const BattleHex & center);
/// Effective Shadow Apothecary relocation range for this activation.
DLL_LINKAGE int32_t effectiveApothecaryRange(const Context & context);
/// Whether unit can serve as Inferno Pain Altar donor (original living friendly stack with > 1 HP).
DLL_LINKAGE bool eligiblePainAltarDonor(const Context & context, const battle::Unit & unit);
/// Whether unit is a legal first-step click for a two-step Tent (Inferno donor or Dungeon patient).
DLL_LINKAGE bool validFirstStep(const Context & context, const battle::Unit & unit);
/// Legal Inferno recipients for a chosen donor.
DLL_LINKAGE std::vector<const battle::Unit *> validPainAltarRecipients(const Context & context, const battle::Unit & donor);
/// Legal Dungeon relocation destinations (excluding patient's own hex) for a chosen patient.
DLL_LINKAGE BattleHexArray validApothecaryDestinations(const Context & context, const battle::Unit & patient);
/// Validate and compute the exact effect of any slice-C2 Tent action target.
DLL_LINKAGE MultiTargetPlan planMultiTarget(const Context & context, const battle::Target & target);
/// Whether the Tent has any legal action (single-target or slice-C2) on the current board.
DLL_LINKAGE bool hasAnyLegalAction(const CBattleInfoCallback & battle, const battle::Unit * healer);
}
