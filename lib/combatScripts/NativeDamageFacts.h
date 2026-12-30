/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "../bonuses/BonusEnum.h"
#include "NativePhysicalProtection.h"

#include <array>
#include <bitset>
#include <string>
#include <optional>
namespace battle { class Unit; }

class CBattleInfoCallback;
struct DamageAttackInfo;
struct DamageEstimation;

namespace nativeDamage
{
constexpr size_t bonusTypeCount = static_cast<size_t>(BonusType::BUILTIN_BONUSES_COUNT);

/// Owned numeric observations for one calculation. These contain no Unit,
/// callback, bonus-list or borrowed-state references. Prepared forecasts may
/// retain them only inside their explicitly immutable input-frame lifetime.
struct UnitFacts
{
	std::bitset<bonusTypeCount> bonuses;
	std::array<double, bonusTypeCount> values{};
	double minDamage = 0, maxDamage = 0, count = 0;
	double attack = 0, defense = 0;
	double firstHealth = 0, maxHealth = 0, phantomIntegrity = 0;
	double baseAmount = 0, availableHealth = 0;
	bool shooter = false, turret = false;
	std::string creatureKey;
	bool has(BonusType type) const { return bonuses[static_cast<size_t>(type)]; }
	double value(BonusType type) const { return values[static_cast<size_t>(type)]; }
};

/// A finite ordinary-creature projection for one immutable forecast batch.
/// Unknown/pair-specific source families are rejected by prepareUnit; the
/// caller must bind these facts to the exact unit and discard before mutation.
struct PreparedUnit
{
	UnitFacts unit;
	/// Exact branch/current-count value; absent retains native reference policy.
	std::optional<double> leadershipEfficiency;
	double physicalDefense = 0;
	double enemyDefenseReduction = 0, enemyAttackReduction = 0, attackReduction = 0;
	double damageBoost = 0, petrification = 0;
	/// Muster Drum Attack captured from the unit's environment; refreshed Attack keeps it.
	int cartAttack = 0;
	bool shooting = false;
};

struct Facts
{
	UnitFacts attacker, defender;
	PhysicalProtectionFacts physicalProtection;
	double attackerDefenseReduction = 0, defenderDefenseReduction = 0;
	double defenderAttackReduction = 0, attackerAttackReduction = 0;
	double damageBoost = 0, doubleDamageBonus = 0, hatedCreature = 0;
	double petrification = 0, hatedTraits = 0, hatedFaction = 0, hatedLevel = 0, hatedDepleted = 0, fortification = 0;
	double heroSpells = 0; ///< what the spells of the attacker's hero in this round add
	double heroArtifactAttack = 0, heroBaseAttack = 0;
	bool hasSlayer = false;
	double slayerMastery = 0, slayerValue = 0;
	bool distancePenalty = false, wallPenalty = false, toReverse = false;
};

/// Capture fresh engine observations. The calculator below does not access
/// DamageAttackInfo's unit pointers or bonus maps; it reads only its modifiers.
/// The distance and wall penalties of a shot, as every capture observes them.
DLL_LINKAGE void captureRangePenalties(const CBattleInfoCallback & battle, const DamageAttackInfo & info, Facts & facts);
DLL_LINKAGE std::optional<PreparedUnit> prepareUnit(const battle::Unit & unit, bool shooting);
DLL_LINKAGE Facts capturePrepared(const CBattleInfoCallback & battle, const DamageAttackInfo & info,
	const PreparedUnit & attacker, const PreparedUnit & defender);
DLL_LINKAGE Facts capture(const CBattleInfoCallback & battle, const DamageAttackInfo & info);
DLL_LINKAGE DamageEstimation calculate(const DamageAttackInfo & info, const Facts & facts);
}
