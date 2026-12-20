/*
 * HeroStartingPreview.cpp, part of VCMI engine
 * License: GNU General Public License v2.0 or later; see license.txt.
 */
#include "StdInc.h"
#include "HeroStartingPreview.h"
#include "NewHorizonsSkillPresentation.h"
#include "../GameInstance.h"
#include "../CPlayerInterface.h"
#include "../../lib/callback/CCallback.h"
#include "../../lib/GameLibrary.h"
#include "../../lib/CSkillHandler.h"
#include "../../lib/IGameSettings.h"
#include "../../lib/mapping/CMapInfo.h"
#include "../../lib/mapping/CMap.h"
#include "../../lib/mapping/CMapService.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/entities/hero/CHeroHandler.h"
#include "../../lib/entities/hero/CHeroClass.h"
#include "../../lib/entities/artifact/CArtifact.h"
#include "../../lib/texts/CGeneralTextHandler.h"
#include "../../lib/texts/CompositeTranslator.h"

namespace
{
newHorizonsHeroes::StartingHeroOverrides authoredOverrides(const CGHeroInstance & hero, const CMap & map)
{
	return newHorizonsHeroes::authoredStartingHeroOverrides(hero, &map);
}
}

HeroStartingPreview heroStartingPreview(HeroTypeID id, const CMapInfo * selectedMap,
	PlayerColor owner, const CGHeroInstance * capturedHero)
{
	const auto & prototype = *id.toHeroType();
	auto context = newHorizonsHeroes::startingHeroContext(*LIBRARY->engineSettings());
	context.freshEquipmentDefaults = !capturedHero
		&& (!selectedMap || (!selectedMap->campaign && !selectedMap->scenarioOptionsOfSave));
	newHorizonsHeroes::StartingHeroOverrides overrides;
	const IGameSettings * effectiveSettings = LIBRARY->engineSettings();
	std::unique_ptr<CMap> map;
	HeroStartingPreview result;
	const ITranslator & biographyTranslator = capturedHero ? GAME->translator() : *LIBRARY->generaltexth;
	result.biography = heroStartingBiography(prototype, biographyTranslator, capturedHero);
	if(selectedMap && !selectedMap->isRandomMap && !selectedMap->campaign
		&& !selectedMap->scenarioOptionsOfSave && !selectedMap->fileURI.empty())
	{
		// Preparation only: no initHero, simulation, random sampling or world.
		// Full map parsing is necessary: CMapHeader does not carry GameSettings.
		try
		{
			map = CMapService().loadMap(ResourcePath(selectedMap->fileURI, EResType::MAP), nullptr);
			effectiveSettings = &map->getSettings();
			context = newHorizonsHeroes::startingHeroContext(*effectiveSettings);
			result.defaultProfile = false;
			const CGHeroInstance * authored = nullptr;
			for(const auto & object : map->objects)
				if(const auto * hero = dynamic_cast<const CGHeroInstance *>(object.get());
					hero && hero->getHeroTypeID() == id && hero->getOwner() == owner)
				{
					authored = hero;
					break;
				}
			if(!authored && newHorizonsHeroes::defaultStartingFirstAidTent(prototype, context.development, context.capabilities))
				authored = map->tryGetFromHeroPool(id);
			if(authored)
			{
				overrides = authoredOverrides(*authored, *map);
				if(!capturedHero)
				{
					CompositeTranslator mapTranslator;
					mapTranslator.install(map->texts);
					result.biography = heroStartingBiography(prototype, mapTranslator, authored);
				}
			}
		}
		catch(const std::exception & error)
		{
			// Unavailable map context is explicitly a DEFAULT preview, not an
			// assertion that installation policy equals the selected map.
			logGlobal->warn("Cannot prepare selected-map starting hero preview: %s", error.what());
			context = newHorizonsHeroes::startingHeroContext(*LIBRARY->engineSettings());
			effectiveSettings = LIBRARY->engineSettings();
			overrides = {};
			result.biography = heroStartingBiography(prototype, biographyTranslator, capturedHero);
			result.defaultProfile = true;
		}
	}
	else if(!selectedMap && GAME->interface() && GAME->interface()->cb)
	{
		const auto & callback = *GAME->interface()->cb;
		const auto bounds = newHorizonsHeroes::startingHeroContext(*LIBRARY->engineSettings());
		context = {callback.getHeroDevelopmentRules(), callback.getHeroCapabilityRules(),
			callback.getHeroPerkRules(), callback.getMagicRules(), false,
			bounds.minimumPrimary, bounds.maximumPrimary};
		context.freshEquipmentDefaults = false; // An ongoing world is not fresh creation intent.
		effectiveSettings = &callback.getSettings();
	}
	if(capturedHero)
	{
		// A saved hero supplies saved policy, not newly installed defaults.
		// These are START values under that policy, never current equipment,
		// level, learned book or mutated army presented as a starting package.
		context.development = capturedHero->getPrimaryGrowthRules();
		context.capabilities = capturedHero->getCapabilityRules();
		context.perks = capturedHero->getPerkState().getRules();
		context.magic = capturedHero->getMagicRules();
		context.resolved = true;
	}
	result.values = newHorizonsHeroes::projectStartingHero(prototype, context, overrides);
	for(const auto & [skill, rank] : result.values.skills)
	{
		result.skillNames[skill] = newHorizonsSkillPresentation::skillName(context.perks,
			skill.toSkill()->getJsonKey(), skill.toSkill()->getNameTranslated());
		result.skillDescriptions[skill] = newHorizonsSkillPresentation::rankDescription(context.perks,
			skill.toSkill()->getJsonKey(), rank, skill.toSkill()->getDescriptionTranslated(rank));
	}
	std::optional<CreatureID> specialtyTarget;
	if(capturedHero)
		specialtyTarget = capturedHero->getCreatureLineSpecialtyTarget();
	else if(!context.resolved && !overrides.skills)
		specialtyTarget = newHorizonsHeroes::defaultCreatureLineTarget(context.development, id);
	result.specialty = capturedHero ? heroSpecialtyPresentation(*capturedHero)
		: heroSpecialtyPresentation(prototype, context.development, specialtyTarget, context.magic);
	for(const auto & selection : result.values.perks)
		for(const auto & row : context.perks["skills"][selection.skillId]["perks"].Vector())
			if(row["id"].String() == selection.perkId)
				result.perkNames[selection.perkId] = row["name"].String();
	result.stackChances = newHorizonsHeroes::startingArmyChances(result.values, overrides,
		effectiveSettings->getVector(EGameSettings::HEROES_STARTING_STACKS_CHANCES));
	return result;
}

StartingWarMachinePresentation startingWarMachinePresentation(const HeroStartingPreview & preview, const CCreature & creature)
{
	StartingWarMachinePresentation result{AnimationPath::builtin("CPRSMALL"),
		static_cast<size_t>(creature.getIconIndex()), creature.getNameSingularTranslated()};
	if(creature.getId() != CreatureID::FIRST_AID_TENT || !preview.values.firstAidTentArtifact)
		return result;
	const auto * artifact = preview.values.firstAidTentArtifact->toArtifact();
	if(!artifact || artifact->getWarMachine() != CreatureID::FIRST_AID_TENT)
		return result;
	result.artifact = artifact;
	result.name = artifact->getNameTranslated();
	if(artifact->hasCreatureIcons())
		result.frame = artifact->getCreatureIconIndex();
	else if(artifact->getId() != ArtifactID::FIRST_AID_TENT)
	{
		result.animation = AnimationPath::builtin("ARTIFACT");
		result.frame = artifact->getIconIndex();
	}
	return result;
}

std::string startingSkillPerkNames(const HeroStartingPreview & preview, SecondarySkill skill)
{
	std::string result;
	const auto canonical = SecondarySkill::encode(skill.getNum());
	for(const auto & selection : preview.values.perks)
		if(selection.skillId == canonical)
		{
			if(!result.empty())
				result += ", ";
			const auto found = preview.perkNames.find(selection.perkId);
			result += found == preview.perkNames.end() || found->second.empty()
				? selection.perkId : found->second;
		}
	return result;
}

std::string startingSkillName(const HeroStartingPreview & preview, SecondarySkill skill)
{
	const auto found = preview.skillNames.find(skill);
	return found == preview.skillNames.end() ? skill.toSkill()->getNameTranslated() : found->second;
}

std::string startingSkillDescription(const HeroStartingPreview & preview, SecondarySkill skill, int rank)
{
	const auto description = preview.skillDescriptions.find(skill);
	return description == preview.skillDescriptions.end()
		? skill.toSkill()->getDescriptionTranslated(rank) : description->second;
}

