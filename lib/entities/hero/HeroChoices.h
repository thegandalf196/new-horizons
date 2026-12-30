/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "NewHorizonsFourOfferProgression.h"
#include "../../constants/EntityIdentifiers.h"
#include "../../constants/NumericConstants.h"
#include "../../json/JsonNode.h"
#include <array>
#include <optional>
#include <string>
#include <vector>

/// Everything a hero's advancement can ask its player.
enum class HeroChoiceKind : uint8_t
{
	ADVANCEMENT, ///< the Skill or perk of one gained level
	REQUIRED_PERK, ///< a perk tier the older captured rules owe for a Skill rank
	MASTERY, ///< the options are in the hero's MasteryState
	COMMAND_ENHANCEMENT, ///< the options follow from the hero's CommandState
	COMMANDER,
	CHAMPION_CLASS ///< the options are the two champion classes of the hero's rules; cannot be put off
};

/// A level whose attributes are applied and whose choice has not been opened yet.
struct DLL_LINKAGE GainedHeroLevel
{
	int32_t level = 0;
	PrimarySkill primary = PrimarySkill::ATTACK;
	std::array<int, GameConstants::PRIMARY_SKILLS> gains{};
	/// Drawn when the level was gained. The offer follows from it alone and the hero's earlier choices.
	int32_t offerSeed = 0;

	bool operator==(const GainedHeroLevel &) const = default;
	template<typename Handler> void serialize(Handler & h)
	{
		h & level;
		h & primary;
		h & gains;
		h & offerSeed;
	}
};

struct DLL_LINKAGE OwedPerkTier
{
	std::string skillId;
	int32_t rank = 1;

	bool operator==(const OwedPerkTier &) const = default;
	template<typename Handler> void serialize(Handler & h)
	{
		h & skillId;
		h & rank;
	}
};

/// A valid answer given while the player was in a battle. It is applied when the battle is over.
struct DLL_LINKAGE HeroChoiceAnswer
{
	PlayerColor player;
	int32_t option = 0;

	bool operator==(const HeroChoiceAnswer &) const = default;
	template<typename Handler> void serialize(Handler & h)
	{
		h & player;
		h & option;
	}
};

/// The choice a player can make now. Its offer is stored complete: showing it draws nothing.
struct DLL_LINKAGE HeroChoice
{
	/// Shares the server's query numbers, so that windows and controllers tell every request apart.
	QueryID id = QueryID::NONE;
	HeroChoiceKind kind = HeroChoiceKind::ADVANCEMENT;
	GainedHeroLevel gained;
	std::vector<SecondarySkill> skills;
	std::vector<newHorizonsHeroes::PerkOfferCandidate> perks;
	int64_t perkOfferSeed = 0;
	newHorizonsHeroes::FourOfferProgressionOffer fourOffers;
	bool rerollAvailable = false;
	std::vector<ui32> commanderSkills;
	/// The player closed the window without choosing: it does not open by itself again.
	bool postponed = false;
	std::optional<HeroChoiceAnswer> answer;

	bool operator==(const HeroChoice &) const = default;
	template<typename Handler> void serialize(Handler & h)
	{
		h & id;
		h & kind;
		h & gained;
		h & skills;
		h & perks;
		h & perkOfferSeed;
		h & fourOffers;
		h & rerollAvailable;
		h & commanderSkills;
		h & postponed;
		h & answer;
	}
};

/// The hero's unanswered choices, oldest first. They stay with the hero wherever it goes.
struct DLL_LINKAGE HeroChoiceQueue
{
	std::optional<HeroChoice> current;
	std::vector<OwedPerkTier> owedPerks;
	std::vector<GainedHeroLevel> levels;

	bool operator==(const HeroChoiceQueue &) const = default;
	bool empty() const { return !current && owedPerks.empty() && levels.empty(); }
	/// How many choices the player has still to make, as far as they are known already.
	size_t count() const;
	bool isCurrent(QueryID id) const { return current && id.hasValue() && current->id == id; }
	/// The level up to which choices have been opened.
	int32_t openedLevel(int32_t heroLevel) const { return levels.empty() ? heroLevel : levels.front().level - 1; }
	void validate(int32_t heroLevel) const;

	/// Scenario transfer. The numbers of the old game are not carried over.
	JsonNode toJson() const;
	static HeroChoiceQueue fromJson(const JsonNode & node);

	template<typename Handler> void serialize(Handler & h)
	{
		h & current;
		h & owedPerks;
		h & levels;
	}
};
