/*
 * NewHorizonsPerkHelp.h, part of VCMI / New Horizons
 * License: GNU General Public License v2.0 or later; see license.txt.
 */
#pragma once

#include "../../lib/GameLibrary.h"
#include "../../lib/CSkillHandler.h"
#include "../../lib/constants/EntityIdentifiers.h"
#include "../../lib/callback/IGameInfoCallback.h"
#include "../../lib/entities/hero/NewHorizonsPerkRules.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/mapObjects/GovernorProjects.h"
#include "NewHorizonsSkillPresentation.h"

#include <optional>
#include <string>
#include <string_view>

namespace newHorizonsPerkHelp
{
/// Resolve a saved perk's owning Skill without assuming that the current
/// client has the same registry as the server.  Old saves and forged/unknown
/// offer identities must leave a readable popup, not throw from a right-click
/// handler.
inline std::optional<newHorizonsHeroes::SkillDefinition> skillDefinition(const CGHeroInstance * hero,
	std::string_view skillId)
{
	if(!hero)
		return std::nullopt;

	try
	{
		return newHorizonsHeroes::perkSkill(hero->getPerkState().getRules(), skillId);
	}
	catch(const std::exception &)
	{
		// A legacy or partially migrated rules snapshot is still allowed to
		// display a level-up offer.  Continue to the installed-entity fallback.
		return std::nullopt;
	}
}

inline std::optional<newHorizonsHeroes::PerkDefinition> perkDefinition(const CGHeroInstance * hero,
	std::string_view skillId, std::string_view perkId)
{
	if(!hero)
		return std::nullopt;

	try
	{
		return newHorizonsHeroes::perkDefinition(hero->getPerkState().getRules(), skillId, perkId);
	}
	catch(const std::exception &)
	{
		return std::nullopt;
	}
}

/// Resolve the owning Skill to the engine's canonical identifier so callers
/// can reuse the native secondary-skill icon/component presentation.  Keep the
/// exact round-trip check: an unscoped legacy suffix must not be mistaken for
/// a different New Horizons skill with the same display name.
inline std::optional<SecondarySkill> skillEntity(std::string_view skillId)
{
	try
	{
		const int decoded = SecondarySkill::decode(std::string(skillId));
		if(decoded >= 0 && SecondarySkill::encode(decoded) == skillId)
			return SecondarySkill(decoded);
	}
	catch(const std::exception &)
	{
		// Unknown/legacy IDs retain the text-only fallback.
	}
	return std::nullopt;
}

inline std::string skillName(const CGHeroInstance * hero, std::string_view skillId)
{
	if(hero && skillId == "new-horizons:sylvanLuck")
		return newHorizonsSylvanTactics::capturedSkillName(hero->getPerkState().getRules());
	const auto definition = skillDefinition(hero, skillId);
	const auto capturedName = definition ? definition->name : std::string();

	if(LIBRARY)
	{
		try
		{
			const int decoded = SecondarySkill::decode(std::string(skillId));
			if(decoded >= 0 && SecondarySkill::encode(decoded) == skillId)
				return newHorizonsSkillPresentation::perkSkillName(skillId,
					SecondarySkill(decoded).toEntity(LIBRARY)->getNameTranslated(), capturedName);
		}
		catch(const std::exception &)
		{
			// Unknown legacy IDs are expected at this presentation boundary.
		}
	}

	if(!capturedName.empty())
		return capturedName;
	return "Unknown";
}

/// Existing entity labels change meaning only for the captured Sylvan rework.
/// Other Skills retain their translated installed label, including display-only
/// renames that do not introduce a historical mechanics mode.
inline std::string skillLabel(const CGHeroInstance * hero, SecondarySkill skill)
{
	const auto * definition = skill.toSkill();
	const auto fallback = definition->getNameTranslated();
	return hero ? newHorizonsSkillPresentation::skillName(hero->getPerkState().getRules(),
		definition->getJsonKey(), fallback) : fallback;
}

inline constexpr std::string_view governorParagraph = "\n\n{yellowBold|Governor:}";

/// Removes the trailing Governor paragraph from Skill and perk text in a match
/// without Governors; the paragraph describes effects that cannot occur there.
inline std::string governorAwareText(const CGHeroInstance * hero, std::string text)
{
	if(hero && hero->cb && !hero->cb->areGovernorsEnabled())
		if(const auto at = text.find(governorParagraph); at != std::string::npos)
			text.erase(at);
	return text;
}

inline std::string skillDescription(const CGHeroInstance * hero, SecondarySkill skill, int rank)
{
	const auto * definition = skill.toSkill();
	const auto fallback = definition->getDescriptionTranslated(rank);
	if(!hero)
		return fallback;
	const auto id = definition->getJsonKey() == "core:necromancy" && hero->usesNewHorizonsNecromancy()
		? "new-horizons:necromancy" : definition->getJsonKey();
	auto description = newHorizonsSkillPresentation::rankDescription(hero->getPerkState().getRules(), id, rank, fallback);
	const auto installedParagraph = fallback.find(governorParagraph);
	if(installedParagraph != std::string::npos && description.find(governorParagraph) == std::string::npos
		&& hero->cb && newHorizonsGovernors::projectsEnabled(*hero->cb))
		description += fallback.substr(installedParagraph);
	return governorAwareText(hero, std::move(description));
}

inline std::string skillDetails(const CGHeroInstance * hero, SecondarySkill skill, int rank)
{
	if(!hero || rank < 1 || rank > 3)
		return {};
	const auto id = skill.toSkill()->getJsonKey() == "core:necromancy" && hero->usesNewHorizonsNecromancy()
		? "new-horizons:necromancy" : skill.toSkill()->getJsonKey();
	const auto definition = skillDefinition(hero, id);
	if(!definition)
		return {};
	constexpr std::array<const char *, 3> rankKeys = {"basic", "advanced", "expert"};
	const auto & rankText = definition->rankDetails(rankKeys[static_cast<size_t>(rank - 1)]);
	return definition->details + (definition->details.empty() || rankText.empty() ? "" : "\n\n") + rankText;
}

inline std::string tierName(int requiredRank)
{
	switch(requiredRank)
	{
	case 1:
		return "Basic";
	case 2:
		return "Advanced";
	case 3:
		return "Expert";
	default:
		return {};
	}
}

inline std::string tierName(std::string_view prerequisite)
{
	try
	{
		return tierName(newHorizonsHeroes::perkRequiredRank(prerequisite));
	}
	catch(const std::exception &)
	{
		return {};
	}
}

/// Keep the owning Skill and tier first and concise, in the style of the
/// native Heroes III help popups.  The optional name is useful for a card/slot
/// whose title is otherwise only visible in the surrounding widget.
inline std::string format(const CGHeroInstance * hero, std::string_view skillId,
	std::string_view perkName, std::string_view tier, std::string_view description)
{
	std::string result = "Skill: " + skillName(hero, skillId);
	if(!tier.empty())
		result += "\nTier: " + std::string(tier);
	if(!perkName.empty())
		result += "\n\n" + std::string(perkName);
	if(!description.empty())
		result += "\n" + governorAwareText(hero, std::string(description));
	return result;
}
}
