/*
 * Reward.h, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */

#pragma once

#include "../bonuses/BonusSerializationContext.h"

#include "../ResourceSet.h"
#include "../GameConstants.h"
#include "../bonuses/Bonus.h"
#include "../networkPacks/Component.h"

#include <limits>
#include <stdexcept>

struct Bonus;
struct Component;
class IGameEventCallback;
class CStackBasicDescriptor;
class CGHeroInstance;

namespace Rewardable
{

struct Reward;
using RewardsList = std::vector<std::shared_ptr<Rewardable::Reward>>;

struct RewardRevealTiles
{
	/// Reveal distance, if not positive - reveal entire map
	int radius;
	/// Reveal score of terrains with "surface" flag set
	int scoreSurface;
	/// Reveal score of terrains with "subterra" flag set
	int scoreSubterra;
	/// Reveal score of terrains with "water" flag set
	int scoreWater;
	/// Reveal score of terrains with "rock" flag set
	int scoreRock;
	/// If set, then terrain will be instead hidden for all enemies (Cover of Darkness)
	bool hide;

	void serializeJson(JsonSerializeFormat & handler);

	template <typename Handler> void serialize(Handler &h)
	{
		h & radius;
		h & scoreSurface;
		h & scoreSubterra;
		h & scoreWater;
		h & scoreRock;
		h & hide;
	}
};

/// Reward that can be granted to a hero
struct DLL_LINKAGE Reward final
{
	/// resources that will be given to player
	TResources resources;

	/// received experience
	si32 heroExperience;
	/// Positive Experience from this reward is treated as its primary reward.
	bool primaryExperienceReward = false;
	/// experience as a percentage of the hero's current gap to the next level
	si32 heroExperienceNextLevelPercent = 0;

	/// received levels (converted into XP during grant)
	si32 heroLevel;

	/// mana given to/taken from hero, fixed value
	si32 manaDiff;

	/// independent Buffer Spell Points granted without restoring Normal
	si32 manaBuffer;

	/// if giving mana points puts hero above mana pool, any overflow will be multiplied by specified percentage
	si32 manaOverflowFactor;

	/// fixed value, in form of percentage from max
	si32 manaPercentage;

	/// movement points, only for current day. Bonuses should be used to grant MP on any other day
	si32 movePoints;
	/// fixed value, in form of percentage from max
	si32 movePercentage;

	/// if giving movement points puts hero above movement points limit, any overflow will be multiplied by specified percentage
	si32 moveOverflowFactor;

	/// Guards that must be defeated in order to access this reward, empty if not guarded
	std::vector<CStackBasicDescriptor> guards;

	/// list of bonuses, e.g. morale/luck
	std::vector<std::shared_ptr<Bonus>> heroBonuses;
	std::vector<std::shared_ptr<Bonus>> commanderBonuses;
	std::vector<std::shared_ptr<Bonus>> playerBonuses;

	/// skills that hero may receive or lose
	std::vector<si32> primary;
	std::map<SecondarySkill, si32> secondary;

	/// creatures that will be changed in hero's army
	std::map<CreatureID, CreatureID> creaturesChange;

	/// objects that hero may receive
	std::vector<ArtifactID> grantedArtifacts;
	std::vector<ArtifactID> takenArtifacts;
	std::vector<ArtifactPosition> takenArtifactSlots;
	std::vector<SpellID> grantedScrolls;
	std::vector<SpellID> takenScrolls;
	std::vector<SpellID> spells;
	std::vector<CStackBasicDescriptor> creatures;
	std::vector<CStackBasicDescriptor> takenCreatures;
	
	/// actions that hero may execute and object caster. Pair of spellID and school level
	std::pair<SpellID, int> spellCast;

	/// list of components that will be added to reward description. First entry in list will override displayed component
	std::vector<Component> extraComponents;

	std::optional<RewardRevealTiles> revealTiles;

	/// if set to true, object will be removed after granting reward
	bool removeObject;

	/// Effective resources for an actual map-location visit; other contexts retain base resources.
	ResourceSet visitResources(const CGHeroInstance * hero, std::optional<Obj> sourceObject) const;

	void loadResourceComponents(std::vector<Component> & comps, const CGHeroInstance * hero,
		std::optional<Obj> sourceObject) const;
	void showVisitMessage(IGameEventCallback & gameEvents, const CGHeroInstance * hero,
		std::optional<Obj> sourceObject, const MetaString & text) const;

	/// Generates list of components that describes reward for a specific hero
	/// If hero is nullptr, then rewards will be generated without accounting for hero
	void loadComponents(std::vector<Component> & comps, const CGHeroInstance * h,
		std::optional<Obj> sourceObject = std::nullopt) const;
	
	Component getDisplayedComponent(const CGHeroInstance * h, std::optional<Obj> sourceObject = std::nullopt) const;
	TExpType calculateHeroExperience(const CGHeroInstance * hero, bool includePrimaryExperienceBonus = true,
		std::optional<Obj> sourceObject = std::nullopt) const;

	/// Ordinary algorithm plus a measured post-mutation study delta, never reprojected.
	TExpType calculateHeroExperienceForAcceptedReward(const CGHeroInstance * hero,
		std::optional<Obj> sourceObject, int64_t acceptedStudyPrimaryPoints) const;
	bool scalesPrimaryLevelExperience(const CGHeroInstance * hero) const;

	si32 calculateManaPoints(const CGHeroInstance * h) const;
	si32 calculateMovePoints(const CGHeroInstance * h) const;
	/// Whether the hero's daily limit measures the Movement granted, rather than a fixed amount.
	bool refillsToDailyLimit() const;

	Reward();
	~Reward();

	void validateBonusSerialization(BonusSerializationContext context) const;

	static constexpr si32 MAX_HERO_EXPERIENCE_NEXT_LEVEL_PERCENT = 100;

	template <typename Handler> void serialize(Handler &h)
	{
		if(h.saving && (heroExperienceNextLevelPercent < 0
			|| heroExperienceNextLevelPercent > MAX_HERO_EXPERIENCE_NEXT_LEVEL_PERCENT))
			throw std::runtime_error("Reward next-level Experience percentage must be between 0 and 100");
		if(h.saving && !h.hasFeature(Handler::Version::NEW_HORIZONS_REWARDABLE_NEXT_LEVEL_EXPERIENCE)
			&& heroExperienceNextLevelPercent != 0)
			throw std::runtime_error("Next-level Experience reward requires the New Horizons reward save format");
		if(h.saving && !h.hasFeature(Handler::Version::NEW_HORIZONS_PRIMARY_EXPERIENCE_REWARD)
			&& primaryExperienceReward)
			throw std::runtime_error("Primary Experience reward requires the New Horizons primary Experience save format");

		if(h.saving)
			validateBonusSerialization(BonusSerializationContext::fromHandler(h));
		h & resources;
		h & extraComponents;
		h & removeObject;
		h & manaPercentage;
		h & movePercentage;
		h & guards;
		h & heroExperience;
		h & heroLevel;
		h & manaDiff;
		h & manaOverflowFactor;
		h & movePoints;
		if (h.version >= Handler::Version::REWARDABLE_EXTENSIONS_2)
			h & moveOverflowFactor;

		h & primary;
		h & secondary;
		h & heroBonuses;
		h & playerBonuses;
		h & commanderBonuses;

		h & grantedArtifacts;
		h & takenArtifacts;
		h & takenArtifactSlots;
		h & grantedScrolls;
		h & takenScrolls;
		h & spells;
		h & creatures;
		h & takenCreatures;
		h & creaturesChange;
		h & revealTiles;
		h & spellCast;
		if(h.hasFeature(Handler::Version::NEW_HORIZONS_SPELL_POINTS))
		{
			h & manaBuffer;
			if(!h.saving && manaBuffer < 0)
				throw std::runtime_error("Invalid negative Buffer Spell Point reward");
		}
		else if(h.saving && manaBuffer != 0)
			throw std::runtime_error("Buffer reward requires the New Horizons Spell Point save format");
		else if(!h.saving)
			manaBuffer = 0;

		if(h.hasFeature(Handler::Version::NEW_HORIZONS_REWARDABLE_NEXT_LEVEL_EXPERIENCE))
		{
			h & heroExperienceNextLevelPercent;
			if(!h.saving && (heroExperienceNextLevelPercent < 0
				|| heroExperienceNextLevelPercent > MAX_HERO_EXPERIENCE_NEXT_LEVEL_PERCENT))
				throw std::runtime_error("Invalid next-level Experience reward percentage");
		}
		else if(!h.saving)
			heroExperienceNextLevelPercent = 0;

		if(h.hasFeature(Handler::Version::NEW_HORIZONS_PRIMARY_EXPERIENCE_REWARD))
			h & primaryExperienceReward;
		else if(!h.saving)
			primaryExperienceReward = false;
	}
	
	void serializeJson(JsonSerializeFormat & handler);
};
}
