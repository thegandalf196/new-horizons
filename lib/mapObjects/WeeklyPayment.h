/*
 * WeeklyPayment.h, part of New Horizons
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#pragma once

#include "../ResourceSet.h"

/// What a structure that takes a flag paid this week. It pays once a week, whoever holds it.
struct WeeklyPayment
{
	static constexpr int32_t NOT_PAID = -1;
	/// Bonuses of a visiting hero. Each can be taken once from the payment of a week.
	enum Bonus : uint8_t
	{
		TAX_COLLECTOR = 1,
		GOLD_SNIFFER = 2
	};
	static constexpr int32_t BONUS_SETS = 4;

	int32_t reward = NOT_PAID; ///< index in the rewards that were rolled for this week
	uint8_t takenBonuses = 0;

	bool operator==(const WeeklyPayment & other) const = default;

	int32_t toNumber() const { return (reward + 1) * BONUS_SETS + takenBonuses; }
	static WeeklyPayment fromNumber(int32_t number)
	{
		WeeklyPayment result;
		result.reward = number / BONUS_SETS - 1;
		result.takenBonuses = static_cast<uint8_t>(number % BONUS_SETS);
		return result;
	}

	template <typename Handler> void serialize(Handler & h)
	{
		h & reward;
		h & takenBonuses;
	}
};

/// What one visiting hero adds to the payment of the week.
struct WeeklyVisitBonus
{
	uint8_t kinds = 0;
	ResourceSet taxCollector;
	ResourceSet goldSniffer;
};
