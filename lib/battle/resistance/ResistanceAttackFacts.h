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
	/// Set by the preparation step. Under the Resistance rules a physical
	/// payload without it was assembled outside the ordinary preparation.
	bool prepared = false;
	/// The one reading of "the defender is Defending" that every source tied to
	/// the Defend stance asks (see resistance::countsAsDefending).
	bool defenderDefending = false;
	/// Shield Master lifts the ceiling of Hold the Line!.
	bool shieldMaster = false;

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
};
}

VCMI_LIB_NAMESPACE_END
