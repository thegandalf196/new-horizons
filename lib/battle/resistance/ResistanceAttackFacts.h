/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include <cstdint>

VCMI_LIB_NAMESPACE_BEGIN

namespace resistance
{
/// What the payload scalars of the older physical protection cannot say about
/// one attack: which Order, perk or specialty stands behind a number that the
/// older rules only needed as a total. Filled once while the payload is
/// prepared, and only in a battle whose captured rules use Resistance; every
/// value is today's number in today's unit, before the Resistance rules give it
/// its final value (ResistanceSources.cpp).
struct AttackFacts
{
	/// Set by the preparation step in every battle: the captured rules were
	/// asked once, and `prepared` is their answer. A payload without it was
	/// assembled by hand and the calculator asks the rules itself.
	bool rulesChecked = false;
	/// The battle's captured rules use Resistance and the preparation step ran.
	/// Under the Resistance rules a physical payload without it was assembled
	/// outside the ordinary preparation.
	bool prepared = false;
	/// The one reading of "the defender is Defending" that every source tied to
	/// the Defend stance asks (see resistance::countsAsDefending).
	bool defenderDefending = false;
	/// Shield Master lifts the ceiling of Hold the Line!.
	bool shieldMaster = false;
	/// The defending hero's specialty is Armorer: the ceiling of the Skill is 20.
	bool armorerSpecialist = false;
	/// Level of the defending hero, for the specialties that grow with it.
	int16_t defenderHeroLevel = 0;
	/// Battlecraft's Defend value by rank with Entrench, percent, without the
	/// doubling of Battlefield Mastery.
	int16_t battlecraftDefendPercent = 0;
	/// Defense that Battlefield Mastery adds to a doubled Defend in place of
	/// the doubling.
	int16_t masteryDefense = 0;
	/// Hardened on the defender, in thousandths as the marker carries it.
	int16_t hardenedPermille = 0;

	// Orders on the defender, percent.
	int16_t holdTheLinePercent = 0;
	int16_t ripostePercent = 0;
	int16_t protectPercent = 0;
	/// Shield of Faith, the Divine Mandate rider of an active Order.
	int16_t shieldOfFaithPercent = 0;
	/// Feint weakens the retaliation it provoked; not a Resistance.
	int16_t feintPercent = 0;

	/// The defender is a Phantom (Phantom Army).
	bool phantomForm = false;

	// The parts of the older "intrinsic" total, percent.
	int16_t graveplatePercent = 0;
	int16_t stoneSentinelPercent = 0;
	int16_t bedrockPercent = 0;
	/// Korbac's Evasive Flight weakens a retaliation; not a Resistance.
	int16_t evasiveFlightPercent = 0;
	/// Startle weakens the retaliation of the prey; not a Resistance.
	bool startled = false;
	/// Dauntless Assault weakens the retaliation against the praying stack, in
	/// basis points as the prayer carries it; not a Resistance.
	int16_t dauntlessBasisPoints = 0;

	// Bulwark of the Mire, final values in basis points; all zero unless the
	// older Bulwark reduction applies to this attack.
	int16_t bulwarkBasisPoints = 0;
	int16_t mirebornBasisPoints = 0;
	int16_t holdoutBasisPoints = 0;
	int16_t sharedCoverBasisPoints = 0;

	// Sylvan ranged cover, final values in basis points.
	int16_t coveringFireBasisPoints = 0;
	int16_t dappledCoverBasisPoints = 0;
	int16_t luckyRecoveryBasisPoints = 0;

	/// The Magic Resistance a magical creature attack meets, resolved while the
	/// payload is prepared, where the battle can be asked; -1 for every other
	/// attack. The calculator takes it once, before the minimum and the cap.
	int32_t magicUsedBasisPoints = -1;
	/// The attack is a Magic Shot: the calculator strikes it against the
	/// captured reference Defense below and never reads the target's own.
	bool magicShot = false;
	/// Battle-wide negation removes the half damage of an all-magic immunity for this shot.
	bool magicShotImmunityNegated = false;
	int16_t magicShotReferenceDefense = 0;
	/// The all-magical vulnerability of the defender to a magical attack, in
	/// percent; the calculator raises the damage by it before the Resistance.
	int32_t magicVulnerabilityPercent = 0;
};
}

VCMI_LIB_NAMESPACE_END
