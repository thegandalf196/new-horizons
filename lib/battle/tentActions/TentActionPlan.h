/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "TentActionRules.h"
#include "../TentRiderState.h"
#include "../../bonuses/Bonus.h"
#include <optional>
#include <vector>

class CBattleInfoCallback;
class CGHeroInstance;
namespace battle { class Unit; }
/// One validated preview of a single-target Tent action. Manual legality, the
/// server's automatic action, BattleAI, Quick Combat, the hover text and the
/// server's execution all read this plan, so they cannot disagree.
namespace tentActions
{
struct DLL_LINKAGE Context
{
	const CBattleInfoCallback * battle = nullptr;
	const battle::Unit * healer = nullptr;
	const CGHeroInstance * hero = nullptr;
	FactionID faction = FactionID::NONE;
	Kind kind = Kind::PLAIN_TREATMENT;
	/// Effective Supply: actual Supply, +20 with Medical Supplies.
	int supply = 0;
	/// 100, or less for a reduced activation.
	int outputPercent = 100;
};
/// A living First Aid Tent of a hero under the shared Tent rules, else nullopt.
DLL_LINKAGE std::optional<Context> context(const CBattleInfoCallback & battle, const battle::Unit * healer);

struct DLL_LINKAGE Plan
{
	Kind kind = Kind::PLAIN_TREATMENT;
	bool eligible = false;
	/// The Cure-rule pool, spent on surviving wounds and then permanent casualties.
	int64_t healBudget = 0;
	int64_t survivorHealedHP = 0;
	int64_t restoredHP = 0;
	int32_t restoredCount = 0;
	/// Arcane Ward: the oldest eligible harmful spell effect and the Mana it returns.
	SpellID cleansedSpell = SpellID::NONE;
	std::vector<Bonus> cleansedBonuses;
	int32_t mana = 0;
	/// Mire Coven Lodge: the spells the random buff may pick.
	std::vector<SpellID> buffs;
	/// Shaman's Yurt: the recipient's tonic after the grant.
	battle::TentRiderState tonic;
	bool tonicImproved = false;
	/// Restoration the tonic could reach on the patient's current losses.
	int64_t tonicValue = 0;

	int64_t totalHealedHP() const { return survivorHealedHP + restoredHP; }
	bool legal() const;
};
DLL_LINKAGE Plan plan(const Context & context, const battle::Unit & patient);
/// 100 plus the hero's direct Tent restoration specialties (Rion, Verdish, Gem, Vulnavia).
DLL_LINKAGE int restorationPercent(const Context & context, const battle::Unit & patient);
/// The budget of a kind with its own formula (Hospitaller, Mire Coven Lodge), else nullopt.
DLL_LINKAGE std::optional<int64_t> ownTreatmentBudget(const Context & context, const battle::Unit & patient);
/// The Arcane Ward cleanse: the oldest eligible harmful spell effect group.
DLL_LINKAGE std::pair<SpellID, std::vector<Bonus>> arcaneWardCleanse(const CBattleInfoCallback & battle,
	const battle::Unit & patient);
}
