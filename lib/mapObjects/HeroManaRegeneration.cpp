/*
 * HeroManaRegeneration.cpp, part of VCMI / New Horizons
 * Authors: listed in AUTHORS.h
 * License: GNU General Public License v2.0 or later; see license.txt
 */
#include "StdInc.h"
#include "CGHeroInstance.h"
#include "CGTownInstance.h"
#include "../entities/hero/NewHorizonsHeroRules.h"
#include "../entities/hero/NewHorizonsHoardedPower.h"
#include "../entities/hero/NewHorizonsRecoverySpecialties.h"
#include "../bonuses/BonusList.h"
si32 CGHeroInstance::manaRegain() const
{
	int percentageRegeneration = valOfBonuses(BonusType::MANA_PERCENTAGE_REGENERATION);
	const int64_t regeneratedByPercentage = static_cast<int64_t>(manaLimit()) * percentageRegeneration / 100;
	// Keep the graph's eligibility and duplicate/stacking rules, without changing
	// shared artifact definitions. Sum converted tiers widely before final clamp.
	BonusList otherRecovery;
	int64_t artifactRecovery = 0;
	const auto recoveryBonuses = getAllBonuses(Selector::type()(BonusType::MANA_REGENERATION));
	const auto * compiled = compiledCapabilities();
	for(const auto & bonus : *recoveryBonuses)
	{
		const auto replacement = bonus->source == BonusSource::ARTIFACT && bonus->valType == BonusValueType::BASE_NUMBER
			? (compiled ? compiled->artifactManaRegeneration(bonus->sid.as<ArtifactID>(), manaLimit())
				: newHorizonsHeroes::capabilityArtifactManaRegeneration(capabilityRules, bonus->sid.as<ArtifactID>(), manaLimit()))
			: std::nullopt;
		if(replacement)
			artifactRecovery += *replacement;
		else
			otherRecovery.push_back(bonus);
	}
	const int64_t regeneratedByValue = artifactRecovery + otherRecovery.totalValue();
	int64_t regeneration = std::max(regeneratedByValue, regeneratedByPercentage);
	if(hasActivePerk("new-horizons:wisdom", "new-horizons:wisdom.mysticism"))
		regeneration = std::max(regeneration, newHorizonsHeroes::enhancedMysticismRecovery(*this, false));

	return static_cast<si32>(std::clamp<int64_t>(regeneration,
		std::numeric_limits<si32>::min(), std::numeric_limits<si32>::max()));
}

si32 CGHeroInstance::getManaNewTurn(bool completedDay, std::optional<int>) const
{
	return newHorizonsHeroes::dailySpellPointRecovery(*this, completedDay).normal;
}
