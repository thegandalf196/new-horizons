/*
 * NewHorizonsPrimaryGrowth.cpp, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#include "StdInc.h"
#include "NewHorizonsPrimaryGrowth.h"
#include <algorithm>
#include <numeric>

namespace newHorizonsHeroes
{
std::array<int, GameConstants::PRIMARY_SKILLS> calculatePrimaryGrowth(
	const PrimaryProfile & profile,
	std::span<const ExtraPrimaryRoll> opportunities,
	std::span<const int> draws)
{
	profile.baseAtLevel(1); // Validate the supplied profile before calculating.
	if(profile.progressionVersion == PRIMARY_PROFILE_VERSION_ROLLED_POINT)
		throw std::invalid_argument("The point of a version 4 level is rolled");
	if(profile.progressionVersion != PRIMARY_PROFILE_VERSION_TWENTY_POINT)
		return profile.growth;
	return withExtraPrimaryGrowth(profile.growth, opportunities, draws);
}

std::array<int, GameConstants::PRIMARY_SKILLS> rolledPrimaryPoint(
	const std::array<int, GameConstants::PRIMARY_SKILLS> & percentages, int32_t seed)
{
	const int total = std::accumulate(percentages.begin(), percentages.end(), 0);
	if(seed < 0 || total <= 0 || std::ranges::any_of(percentages, [](int value) { return value < 0; }))
		throw std::invalid_argument("Invalid primary point roll");
	std::array<int, GameConstants::PRIMARY_SKILLS> gains{};
	int left = seed % total;
	for(size_t i = 0; i < percentages.size(); ++i)
	{
		if(left < percentages[i])
		{
			gains[i] = 1;
			break;
		}
		left -= percentages[i];
	}
	return gains;
}

std::array<int, GameConstants::PRIMARY_SKILLS> withExtraPrimaryGrowth(
	std::array<int, GameConstants::PRIMARY_SKILLS> gains,
	std::span<const ExtraPrimaryRoll> opportunities,
	std::span<const int> draws)
{
	if(opportunities.size() != draws.size())
		throw std::invalid_argument("Each primary growth opportunity requires one draw");
	for(size_t i = 0; i < opportunities.size(); ++i)
	{
		const auto attribute = opportunities[i].attribute.getNum();
		const int chance = opportunities[i].chancePercent;
		if(attribute < 0 || attribute >= GameConstants::PRIMARY_SKILLS
			|| chance < 0 || chance > 100 || draws[i] < 0 || draws[i] >= 100)
			throw std::invalid_argument("Invalid primary growth opportunity or draw");
		if(draws[i] < chance)
		{
			if(gains[attribute] == std::numeric_limits<int>::max())
				throw std::overflow_error("Primary growth bonus overflow");
			++gains[attribute];
		}
	}
	return gains;
}
}
