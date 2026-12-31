/*
 * BattleAttackInfo.h, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#pragma once

#include "BattleHex.h"
#include "resistance/DamageKind.h"
#include <cstdint>
#include <optional>

namespace battle
{
	class Unit;
	class CUnitState;
}

struct DLL_LINKAGE BattleAttackInfo
{
	const battle::Unit * attacker;
	const battle::Unit * defender;

	BattleHex attackerPos;
	BattleHex defenderPos;

	/// Already sampled attacker base, including count and Leadership. -1 keeps ordinary sampling.
	int64_t sampledBaseDamage = -1;
	int chargeDistance = 0;
	/// Actual voluntary flight for this exact first blow; unknown, forced or teleported travel is zero.
	/// Simulation and detached callers must supply validated movement facts, never infer this from distance.
	int voluntaryTravelDistance = 0; // Validated voluntary path; never inferred from charge/geometry.
	int defenderVoluntaryTravelDistance = 0; // Matching ordinary retaliation only.
	int voluntaryFlightDistance = 0; // Ephemeral; not serialized or carried by reverse().
	bool shooting      = false;
	/// Whether this is physical creature damage. Spell-like attacks are marked
	/// false by the authoritative attack path so physical-only Orders do not
	/// reduce magical effects.
	bool physicalDamage = true;
	/// Damage kind named by the attack itself; unset derives it from shooting
	/// and physicalDamage (battle::damageKind in resistance/DamageClassification.h).
	/// Nothing sets it yet. Ephemeral; not serialized or carried by reverse().
	std::optional<battle::DamageKind> damageKind;
	/// The shot of a MAGIC_SHOT bearer: magical, and under the Resistance rules
	/// struck against the reference Defense. Set with physicalDamage; ephemeral.
	bool magicShot = false;
	/// Zero-based blow in this accepted ordinary action; new actions/reactions start at zero.
	int ordinaryAttackIndex = 0;
	bool equipmentChosenAttack = true;
	int equipmentAttackIndex = 0; // Exact chosen action index used only by equipment.
	uint8_t runicBoltsPart = 0; // Runic Bolts half of a split Ballista shot; zero for every other attack. // Ephemeral.
	bool equipmentPoisonAvailable = true; // One first qualifying hit of the chosen attack. // Ephemeral; never serialized or inferred from activation history.
	bool secondaryAttack = false; // Collateral cannot inherit a targeted primary-shot Order.
	bool retaliation = false; // The blow is a normal creature retaliation/counterattack.
	bool bracePreemptive = false; // The blow is Stand Ready's strike before the enemy's.
	int preemptiveDamagePercent = 0; // Explicit final multiplier for a pre-emptive reaction.
	int cleaveDamagePercent = 0; // Independent final multiplier for an automatic Cleave strike.
	/// Accepted ordinary Dread Cavalry action output; ephemeral, not a save field.
	int dreadCavalryDamagePercent = 100;
	int enchantedDamagePercent = 0; ///< What an enchanted attack adds (EnchantedAttack.h); never set on an answer.
	int relentlessAssaultDamagePercent = 0; // Side-chain additive bonus for this physical attack action.
	/// Separate damage coefficient for an explicitly reduced-strength ranged
	/// attack (Skirmisher, Counterfire or Battlecraft Overwatch).
	int archeryRangedDamageMultiplierPercent = 100;
	/// Revised Aerial Supremacy counter damage bonus (Edric); ephemeral, not serialized.
	int aerialCounterDamagePercent = 0;
	bool luckyStrike   = false;
	bool unluckyStrike = false;
	bool deathBlow     = false;
	bool doubleDamage  = false;

	BattleAttackInfo(const battle::Unit * Attacker, const battle::Unit * Defender, int chargeDistance, bool Shooting,
		int dreadCavalryPercent = 100);
	BattleAttackInfo reverse() const;
};
