/*
 * HeroManaRegeneration.cpp, part of VCMI / New Horizons
 * Authors: listed in AUTHORS.h
 * License: GNU General Public License v2.0 or later; see license.txt
 */
#include "StdInc.h"
#include "CGHeroInstance.h"
#include "CGTownInstance.h"
#include "../entities/hero/NewHorizonsHoardedPower.h"
#include "../entities/hero/NewHorizonsRecoverySpecialties.h"

si32 CGHeroInstance::manaRegain(bool completedDay) const
{
	const int64_t share = static_cast<int64_t>(manaLimit()) * valOfBonuses(BonusType::MANA_PERCENTAGE_REGENERATION) / 100;
	const int64_t recovered = newHorizonsHeroes::knowledgeManaRecovery(*this)
		+ newHorizonsHeroes::enhancedMysticismRecovery(*this, completedDay)
		+ valOfBonuses(BonusType::MANA_REGENERATION);
	return static_cast<si32>(std::clamp<int64_t>(std::max(recovered, share), 0, std::numeric_limits<si32>::max()));
}

si32 CGHeroInstance::getManaNewTurn(bool completedDay, std::optional<int>) const
{
	return newHorizonsHeroes::dailySpellPointRecovery(*this, completedDay).normal;
}
