/* Part of New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/mapObjects/CGTownInstance.h"
#include "../../lib/mapObjects/GovernorFactionPrograms.h"

namespace NK2AI
{
/// Provisional gold equivalents for the faction programs over the remaining horizon. Growth (Phoenix Rookery)
/// is already valued from the quote's weekly growth, so it adds nothing here.
template<typename Callback>
int64_t factionProgramValue(const Callback & callback, const CGTownInstance & town, newHorizonsGovernors::ProjectType type,
	const std::vector<const CGHeroInstance *> & learners, int64_t remaining)
{
	using newHorizonsGovernors::ProjectType;
	const int64_t weeks = remaining / callback.getCalendar().getDaysInWeek();
	const auto heroes = callback.getHeroesInfo();
	const int64_t fieldHeroes = std::min<int64_t>(3, static_cast<int64_t>(heroes.size()));
	const int64_t trainees = std::min<int64_t>(3, static_cast<int64_t>(learners.size()));
	switch(type)
	{
		case ProjectType::POST_HORSES:
			return 150 * weeks * fieldHeroes;
		case ProjectType::ROYAL_STABLES:
		case ProjectType::FOUNTAIN_PILGRIMAGE:
		case ProjectType::INFERNAL_PACT:
		case ProjectType::BLOOD_RITES:
			return fieldHeroes > 0 ? 300 * weeks : 0;
		case ProjectType::FIRE_ADEPTS:
			return 1500 * trainees;
		case ProjectType::BALLISTA_CREWS:
			return 800 * trainees;
		case ProjectType::WAR_SEMINARS:
			return learners.empty() ? 0 : 300 * weeks;
		case ProjectType::AMPLIFIER_ATTUNEMENT:
		{
			// The kingdom-wide Amplifier reaches every hero, but only Necromancers raise.
			const bool necromancer = std::ranges::any_of(heroes, [](const CGHeroInstance * hero) { return hero->usesNewHorizonsNecromancy(); });
			return necromancer ? 300 * weeks : 0;
		}
		case ProjectType::PORTAL_ATTUNEMENT:
		{
			// Worth it only while this Portal has another owned Portal to jump to.
			const auto towns = callback.getTownsInfo();
			const bool linked = newHorizonsTownGate::connects(town) && std::ranges::any_of(towns, [&town](const CGTownInstance * other)
			{
				return other != &town && newHorizonsTownGate::connects(*other);
			});
			return linked ? 200 * weeks : 0;
		}
		default:
			return 0;
	}
}
}
