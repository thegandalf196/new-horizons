/*
 * GameRandomizer.h, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#pragma once

#include "callback/IGameRandomizer.h"
#include "HeroLevelDraws.h"
#include "CRandomGenerator.h"
#include "../battle/NewHorizonsHeroLuck.h"

#include <functional>
#include <optional>

enum class EGameSettings;

class CGHeroInstance;
class IBonusBearer;

class DLL_LINKAGE RandomizationBias
{
	int32_t accumulatedBias = 0;

public:
	/// Performs coin flip with specified success chance
	/// Returns true with probability successChance percents, and false with probability totalWeight-successChance percents
	bool roll(vstd::RNG & generator, int successChance, int totalWeight, int biasValue);
	newHorizonsHeroLuck::Receipt rollReceipt(vstd::RNG & generator, int successChance, int totalWeight, int biasValue);
	void validateRoll(int successChance, int totalWeight, int biasValue) const;

	template<typename Handler>
	void serialize(Handler & h)
	{
		h & accumulatedBias;
	}
};

/// Biased randomizer that has following properties:
/// - at bias value of 0 it acts as statistical random generator, just like vstd::RNG
/// - at bias value of 100 it guarantees that it will take at most 100/chance rolls till succesfull roll
/// - at bias value between 1..99 similar guarantee is also provided, but with larger number of rolls
/// No matter what bias is, statistical probability on large number of rolls remains the same
/// Its goal is to simulate human expectations of random distributions and reduce frustration from "bad" rolls
class DLL_LINKAGE RandomGeneratorWithBias
{
	CRandomGenerator generator;
	RandomizationBias bias;

public:
	explicit RandomGeneratorWithBias(int seed = 0);
	/// Performs coin flip with specified success chance
	/// Returns true with probability successChance percents, and false with probability 100-successChance percents
	bool roll(int successChance, int totalWeight, int biasValue);
	newHorizonsHeroLuck::Receipt rollReceipt(int successChance, int totalWeight, int biasValue);
	void validateRoll(int successChance, int totalWeight, int biasValue) const;

	template<typename Handler>
	void serialize(Handler & h)
	{
		h & generator;
		h & bias;
	}
};

class DLL_LINKAGE GameRandomizer final : public IGameRandomizer
{
	struct HeroSkillRandomizer
	{
		explicit HeroSkillRandomizer(int seed = 0)
			: seed(seed)
		{}

		CRandomGenerator seed;
		/// Draws the offer of one gained level while it is set; never saved.
		std::optional<CRandomGenerator> offer;
		int8_t magicSchoolCounter = 1;
		int8_t wisdomCounter = 1;

		CRandomGenerator & offerStream() { return offer ? *offer : seed; }

		template<typename Handler>
		void serialize(Handler & h)
		{
			h & seed;
			h & magicSchoolCounter;
			h & wisdomCounter;
		}
	};

	const IGameInfoCallback & gameInfo;

	/// Global RNG, for use when there is no specialized instance
	CRandomGenerator globalRandomNumberGenerator;

	/// Stores number of times each artifact was placed on map via randomization
	std::map<ArtifactID, int> allocatedArtifacts;

	/// Decides the draws of every hero's levels (HeroLevelDraws.h). Fixed when the match begins.
	int32_t heroSeed;
	std::map<HeroTypeID, HeroSkillRandomizer> heroSkillSeed;
	HeroSkillRandomizer & heroStream(const CGHeroInstance * hero);

	std::map<ObjectInstanceID, RandomGeneratorWithBias> goodMoraleSeed;
	std::map<ObjectInstanceID, RandomGeneratorWithBias> badMoraleSeed;
	std::map<ObjectInstanceID, RandomGeneratorWithBias> goodLuckSeed;
	std::map<ObjectInstanceID, RandomGeneratorWithBias> badLuckSeed;
	std::map<ObjectInstanceID, RandomGeneratorWithBias> combatAbilitySeed;
	// Separate from physical creature fortune even when the army actor ID matches.
	std::map<ObjectInstanceID, RandomGeneratorWithBias> heroLuckSeed;
	std::map<ObjectInstanceID, RandomGeneratorWithBias> heroMoraleSeed;

	bool rollMoraleLuck(std::map<ObjectInstanceID, RandomGeneratorWithBias> & seeds, ObjectInstanceID actor, int moraleLuckValue, EGameSettings biasValue, EGameSettings diceSize, EGameSettings diceWeights);
	bool isMoraleLuckRollStochastic(int magnitude, EGameSettings diceSize, EGameSettings diceWeights) const;

public:
	explicit GameRandomizer(const IGameInfoCallback & gameInfo);
	~GameRandomizer();

	PrimarySkill rollPrimarySkillForLevelup(const CGHeroInstance * hero) override;
	std::array<int, GameConstants::PRIMARY_SKILLS> rollPrimarySkillsForLevelup(const CGHeroInstance * hero) override;
	SecondarySkill rollSecondarySkillForLevelup(const CGHeroInstance * hero, const std::set<SecondarySkill> & candidates) override;
	std::vector<SecondarySkill> rollSecondarySkills(const CGHeroInstance * hero) override;
	newHorizonsHeroes::FourOfferProgressionOffer rollFourOfferProgression(const CGHeroInstance * hero) override;

	/// Seed of one draw that this level of the hero decides, whenever it is made.
	int32_t heroLevelSeed(heroLevelDraws::Kind kind, const CGHeroInstance * hero, int32_t level) const;
	/// Every offer roll for this hero inside `generate` follows from the seed.
	void withHeroOfferSeed(const CGHeroInstance * hero, int32_t offerSeed, const std::function<void()> & generate);

	bool rollGoodMorale(ObjectInstanceID actor, int moraleValue);
	bool rollBadMorale(ObjectInstanceID actor, int moraleValue);
	bool rollGoodLuck(ObjectInstanceID actor, int luckValue);
	bool rollBadLuck(ObjectInstanceID actor, int luckValue);
	std::optional<newHorizonsHeroLuck::Receipt> rollHeroLuck(ObjectInstanceID actor, int luckValue);
	std::optional<newHorizonsHeroLuck::Receipt> rollHeroMorale(ObjectInstanceID actor, int moraleValue);
	bool isBadLuckRollStochastic(int magnitude) const;
	bool isBadMoraleRollStochastic(int magnitude) const;

	bool rollCombatAbility(ObjectInstanceID actor, int percentageChance);
	/// Freeze fractional favorable-ability rounding once when a roll may be retried.
	int prepareFavorableCreatureAbilityChance(const IBonusBearer & unit, int percentageChance);
	bool rollFavorableCreatureAbility(ObjectInstanceID actor, const IBonusBearer & unit, int percentageChance);

	CreatureID rollCreature() override;
	CreatureID rollCreature(int tier) override;

	ArtifactID rollArtifact() override;
	ArtifactID rollArtifact(EArtifactClass type) override;
	ArtifactID rollArtifact(std::set<ArtifactID> filtered) override;
	std::vector<ArtifactID> rollMarketArtifactSet() override;

	vstd::RNG & getDefault() override;

	/// Fixes every later draw of the match, those of the heroes' levels too.
	void setSeed(int newSeed);

	template<typename Handler>
	void serialize(Handler & h)
	{
		if(h.saving && !h.hasFeature(Handler::Version::NEW_HORIZONS_HERO_LUCK)
			&& (!heroLuckSeed.empty() || !heroMoraleSeed.empty()))
			throw std::runtime_error("Cannot discard Hero Luck or Morale random streams");
		h & globalRandomNumberGenerator;

		h & allocatedArtifacts;
		h & heroSkillSeed;
		h & goodMoraleSeed;
		h & badMoraleSeed;
		h & goodLuckSeed;
		h & badLuckSeed;
		h & combatAbilitySeed;
		if(h.hasFeature(Handler::Version::NEW_HORIZONS_HERO_LUCK))
		{
			h & heroLuckSeed;
			h & heroMoraleSeed;
		}
		else if(!h.saving)
		{
			heroLuckSeed.clear();
			heroMoraleSeed.clear();
		}
		if(h.hasFeature(Handler::Version::NEW_HORIZONS_SMALL_ATTRIBUTES))
			h & heroSeed;
	}
};
