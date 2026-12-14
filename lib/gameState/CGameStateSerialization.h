/*
 * CGameStateSerialization.h, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#pragma once

#include "CGameState.h"

template <typename Handler>
inline void CGameState::serialize(Handler &h)
{
	nhLoadProfile::Phase phase(h.saving ? "unclassified-world-write" : "unclassified-world-read");
	nhLoadProfile::Scope measured(h.saving ? nhLoadProfile::Metric::WorldWrite : nhLoadProfile::Metric::WorldRead);
	validateWorldWriteCompatibility(h);
	validateWorldTownWriteCompatibility(h);
	h & scenarioOps;
	std::optional<nativeRules::CapturedRuleWireScope<Handler>> rulesScope;
	if(h.hasFeature(Handler::Version::NEW_HORIZONS_SHARED_CAPTURED_RULES))
	{
		if(h.saving) prepareCapturedRulePool();
		h & capturedRulePool;
		rulesScope.emplace(h, capturedRulePool);
	}

	serializeWorldOptions(h);
	serializeWorldMapAndReplay(h);
	serializeWorldCommandRules(h);
	serializeWorldMagicRules(h);
	serializeWorldDevelopmentRules(h);
	serializeWorldCapabilitiesAndMasteries(h);
	serializeWorldPerks(h);
	serializeWorldCreatureAndArtifactRules(h);
	serializeWorldGovernors(h);
	if(!h.saving && h.loadingGamestate)
		restoreBonusSystemTree();
}

template <typename Handler>
void CGameState::validateWorldTownWriteCompatibility(Handler & h) const
{
	if(h.saving)
	{
		validateTownDevelopmentSerialization(
			h.hasFeature(Handler::Version::NEW_HORIZONS_TOWN_SPECIALIZATIONS),
			h.hasFeature(Handler::Version::NEW_HORIZONS_TOWN_NAME_SPECIALIZATIONS));
		validateGovernorFoundrySerialization(h.hasFeature(Handler::Version::NEW_HORIZONS_GOVERNOR_TERRAIN_PROTOTYPES));
		validateGovernorExpansionSerialization(h.hasFeature(Handler::Version::NEW_HORIZONS_GOVERNOR_PROJECT_EXPANSION) + h.hasFeature(Handler::Version::NEW_HORIZONS_GOVERNOR_FACTION_PROGRAMS));
		validateGovernorProjectTracksSerialization(h.hasFeature(Handler::Version::NEW_HORIZONS_GOVERNOR_PROJECT_TRACKS));
		validateGovernorJurisdictionSerialization(h.hasFeature(Handler::Version::NEW_HORIZONS_GOVERNORS));
		validateGovernorResearchSerialization(h.hasFeature(Handler::Version::NEW_HORIZONS_GOVERNOR_RESEARCH));
		validateFirstTavernHireSerialization(h.hasFeature(Handler::Version::NEW_HORIZONS_FIRST_TAVERN_HIRE));
	}
}

template <typename Handler>
void CGameState::serializeWorldOptions(Handler & h)
{
	h & initialOpts;
	h & actingPlayers;
	h & day;
	if(h.hasFeature(Handler::Version::NEW_HORIZONS_LEADERSHIP_BYPASS))
		h & leadershipBypass;
	else if(!h.saving)
		leadershipBypass = false;
	if(h.hasFeature(Handler::Version::NEW_HORIZONS_LEADERSHIP_MODES))
	{
		int32_t wire = leadershipModes::toWire(leadershipMode);
		h & wire;
		if(!h.saving)
			leadershipMode = leadershipModes::fromWire(wire);
	}
	else if(!h.saving)
		leadershipMode = leadershipModes::DEFAULT;
	if(h.hasFeature(Handler::Version::NEW_HORIZONS_DAYS_MARCH_OPTION))
		h & daysMarchEnabled;
	else if(!h.saving)
		daysMarchEnabled = true;
	if(h.hasFeature(Handler::Version::NEW_HORIZONS_ASTROLOGY_PREVIEW))
		h & nextAstrologyWeek;
	else if(h.saving && nextAstrologyWeek.known())
		throw std::runtime_error("Cannot write New Horizons Astrology preview to an older format");
	else if(!h.saving)
		nextAstrologyWeek = AstrologyWeek();
}

template <typename Handler>
void CGameState::serializeWorldMapAndReplay(Handler & h)
{
	h & map;
	if(!h.saving)
		validateNewHorizonsLegendaryReputationSerialization(true);
	h & players;
	h & teams;
	caravans::serializeState(h, caravanSettings, nextCaravanId, caravans, caravanGovernorDispatches);
	if(!h.saving)
		validateCaravanState();
	h & *heroesPool;
	h & globalEffects;
	h & currentRumor;
	h & campaign;

	if(h.hasFeature(Handler::Version::GAME_REPLAY_RECORDING))
	{
		// battles never survive a day boundary, but the counter must - a recorded
		// BattleStart carries the ID the server had handed out when it was recorded
		h & nextBattleID;
		h & replayLog;
	}
}

template <typename Handler>
void CGameState::serializeWorldCommandRules(Handler & h)
{
	if(h.hasFeature(Handler::Version::HERO_COMMANDS))
	{
		if(h.saving)
			heroCommands::validateRevisedRulesSerialization(heroCommandRules,
				h.hasFeature(Handler::Version::NEW_HORIZONS_REVISED_ORDERS));
		h & heroCommandRules;
		if(!h.saving)
		{
			heroCommands::validateRevisedRulesSerialization(heroCommandRules,
				h.hasFeature(Handler::Version::NEW_HORIZONS_REVISED_ORDERS));
			newHorizonsCommand::validateRulesSerialization(heroCommandRules,
			h.hasFeature(Handler::Version::NEW_HORIZONS_NATIVE_RULES_REDESIGN));
			newHorizonsWarfare::validateRulesSerialization(heroCommandRules,
				h.hasFeature(Handler::Version::NEW_HORIZONS_COMMAND_AUTHORITY));
		newHorizonsElementalAttunement::validateSpellMetadataSerialization(magicRules,
			h.hasFeature(Handler::Version::NEW_HORIZONS_NATIVE_RULES_REDESIGN));
		newHorizonsMagic::validateMagicArrowChargeSerialization(magicRules,
			h.hasFeature(Handler::Version::NEW_HORIZONS_NATIVE_RULES_REDESIGN));
		heroCommands::validateRules(heroCommandRules);
			if(!h.hasFeature(Handler::Version::NEW_HORIZONS_TARGETED_COMMANDS)
				&& heroCommands::supportedByRules(heroCommandRules, HeroCommand::FOCUS_FIRE))
				throw std::runtime_error("Targeted world rules require the new save format");
		}
	}
	else if(!h.saving)
	{
		heroCommandRules = JsonNode();
	}
}

template <typename Handler>
void CGameState::serializeWorldMagicRules(Handler & h)
{
	if(h.hasFeature(Handler::Version::NEW_HORIZONS_MAGIC))
	{
		if(h.saving)
			newHorizonsTheChosen::validateSerialization(magicRules,
				h.hasFeature(Handler::Version::NEW_HORIZONS_REVISED_ORDERS));
		h & magicRules;
		if(!h.saving)
			newHorizonsTheChosen::validateSerialization(magicRules,
				h.hasFeature(Handler::Version::NEW_HORIZONS_REVISED_ORDERS));
		if(!h.saving)
			newHorizonsMagic::validateCanonicalSpellClausesSerialization(magicRules,
				h.hasFeature(Handler::Version::NEW_HORIZONS_IMPLOSION),
			h.hasFeature(Handler::Version::NEW_HORIZONS_SORCERY_REVISION));
		if(!h.saving)
		{
			newHorizonsMagic::validateTravelDayEndSerialization(magicRules,
			h.hasFeature(Handler::Version::NEW_HORIZONS_WATER_WALK_DAY_END),
			h.hasFeature(Handler::Version::NEW_HORIZONS_FLY_DAY_END));
			newHorizonsProtectedMobility::validateRulesSerialization(magicRules,
				h.hasFeature(Handler::Version::NEW_HORIZONS_PROTECTED_ADVENTURE_BARRIERS));
			validateProtectedAdventureMobilitySerialization(h.hasFeature(Handler::Version::NEW_HORIZONS_PROTECTED_ADVENTURE_BARRIERS));
			newHorizonsPlague::validateRuleSerialization(magicRules,
				h.hasFeature(Handler::Version::NEW_HORIZONS_PLAGUEBEARER));
			newHorizonsMagic::validateRules(magicRules);
		}
	}
	else if(!h.saving)
		magicRules = JsonNode();
}

template <typename Handler>
void CGameState::serializeWorldDevelopmentRules(Handler & h)
{
	if(h.hasFeature(Handler::Version::NEW_HORIZONS_HERO_GROWTH))
	{
		if(h.saving)
			h & heroDevelopmentRules;
		else
		{
			nativeRules::CapturedRuleRef<nativeRules::CapturedRuleKind::WorldDevelopment> candidate;
			h & candidate;
			nativeRules::validatePilotCreatures(candidate, h.hasFeature(Handler::Version::NEW_HORIZONS_NATIVE_RULES_REDESIGN));
			heroDevelopmentRules = std::move(candidate);
		}
		if(!h.saving) newHorizonsHeroes::validateNavigationStartSerialization(heroDevelopmentRules,
			h.hasFeature(Handler::Version::NEW_HORIZONS_NAVIGATION_START_REPLACEMENTS));
		if(!h.saving) newHorizonsHeroes::validateDefaultCreatureLineSerialization(heroDevelopmentRules,
			h.hasFeature(Handler::Version::NEW_HORIZONS_DEFAULT_CREATURE_LINE_SUCCESSORS));
		if(!h.saving)
		{
			newHorizonsHeroes::validateStartingDevelopmentSerialization(heroDevelopmentRules,
				h.hasFeature(Handler::Version::NEW_HORIZONS_STARTING_DEVELOPMENT_PROFILES));
			newHorizonsHeroes::validateStartingBookSerialization(heroDevelopmentRules,
				h.hasFeature(Handler::Version::NEW_HORIZONS_STARTING_BOOK_REPLACEMENTS));
			newHorizonsHeroes::startingBookReplacement(heroDevelopmentRules, magicRules,
				HeroTypeID::NONE, SpellID::NONE);
		}
		if(!h.saving)
			newHorizonsHeroes::validateCoroniusHolyWrathSerialization(heroDevelopmentRules,
				h.hasFeature(Handler::Version::NEW_HORIZONS_CORONIUS_HOLY_WRATH));
		if(!h.saving)
		{
			newHorizonsHeroes::validateFrailtySpecialtySerialization(heroDevelopmentRules,
				h.hasFeature(Handler::Version::NEW_HORIZONS_FRAILTY_SPECIALTIES));
			newHorizonsHeroes::validateAenainFrailtySpecialtySerialization(heroDevelopmentRules,
				h.hasFeature(Handler::Version::NEW_HORIZONS_AENAIN_FRAILTY_SPECIALTY));
			newHorizonsHeroes::validateDefensiveStartSpecialtySerialization(heroDevelopmentRules,
				h.hasFeature(Handler::Version::NEW_HORIZONS_DEFENSIVE_START_SPECIALTIES));
			newHorizonsHeroes::validateOffensiveStartSpecialtySerialization(heroDevelopmentRules,
				h.hasFeature(Handler::Version::NEW_HORIZONS_OFFENSIVE_START_SPECIALTIES));
			newHorizonsHeroes::validateRemainingSpellSpecialtySerialization(heroDevelopmentRules,
				h.hasFeature(Handler::Version::NEW_HORIZONS_REMAINING_SPELL_SPECIALTIES));
			newHorizonsLighthouse::validateRulesSerialization(heroDevelopmentRules,
				h.hasFeature(Handler::Version::NEW_HORIZONS_LIGHTHOUSE_DEPARTURE));
			newHorizonsHeroes::validateDruidSpecialtySerialization(heroDevelopmentRules,
				h.hasFeature(Handler::Version::NEW_HORIZONS_WEIGHTED_PERKS_AND_DRUID_SPECIALTIES));
			newHorizonsHeroes::validateCapturedSpecialtiesSerialization(heroDevelopmentRules,
			newHorizonsHeroes::SpecialtySerializationContext::fromHandler(h));
			newHorizonsHeroes::validateBottomlessMindSerialization(heroDevelopmentRules,
				h.hasFeature(Handler::Version::NEW_HORIZONS_BOTTOMLESS_MIND));
			newHorizonsHeroes::validateMasterSpellwardSerialization(heroDevelopmentRules,
				h.hasFeature(Handler::Version::NEW_HORIZONS_MASTER_SPELLWARD));
			newHorizonsHeroes::validateRemainingStartSerialization(heroDevelopmentRules,
				h.hasFeature(Handler::Version::NEW_HORIZONS_REMAINING_START_REPLACEMENTS));
			newHorizonsHeroes::validateReanimateSpecialtySerialization(heroDevelopmentRules,
				h.hasFeature(Handler::Version::NEW_HORIZONS_THANT_REANIMATE));
			newHorizonsHeroes::validateHasteSpecialtySerialization(heroDevelopmentRules,
				h.hasFeature(Handler::Version::NEW_HORIZONS_HASTE_SPECIALTIES));
			newHorizonsHeroes::validateHeroRules(heroDevelopmentRules, false);
		}
	}
	else if(!h.saving)
		heroDevelopmentRules = JsonNode();
}

template <typename Handler>
void CGameState::serializeWorldCapabilitiesAndMasteries(Handler & h)
{
	if(h.hasFeature(Handler::Version::NEW_HORIZONS_CAPABILITIES))
	{
		if(h.saving)
			h & heroCapabilityRules;
		else
		{
			nativeRules::CapturedRuleRef<nativeRules::CapturedRuleKind::WorldCapability> candidate;
			h & candidate;
			newHorizonsHeroes::validateArmyCommandSerialization(candidate,
				h.hasFeature(Handler::Version::NEW_HORIZONS_COMMAND_AUTHORITY));
			newHorizonsHeroes::validateLeadershipEfficiencySerialization(candidate,
				h.hasFeature(Handler::Version::NEW_HORIZONS_LEADERSHIP_EFFICIENCY));
			newHorizonsHeroes::validateArtifactManaRegenerationSerialization(candidate,
				h.hasFeature(Handler::Version::NEW_HORIZONS_ARTIFACT_MANA_REGENERATION));
			newHorizonsHeroes::validateGlyphsOfFearSerialization(candidate,
				h.hasFeature(Handler::Version::NEW_HORIZONS_GLYPHS_OF_FEAR_AURA));
			newHorizonsHeroes::validateCapabilityRules(candidate, false);
			heroCapabilityRules = std::move(candidate);
		}
	}
	else if(!h.saving)
		heroCapabilityRules = JsonNode();

	if(h.hasFeature(Handler::Version::NEW_HORIZONS_MASTERIES))
	{
		h & heroMasteryRules;
		if(!h.saving)
			newHorizonsHeroes::validateMasteryRules(heroMasteryRules);
	}
	else if(!h.saving)
		heroMasteryRules = JsonNode();
}

template <typename Handler>
void CGameState::serializeWorldPerks(Handler & h)
{
	if(h.hasFeature(Handler::Version::NEW_HORIZONS_PERKS))
	{
		if(h.saving)
			h & heroPerkRules;
		else
		{
			nativeRules::CapturedRuleRef<nativeRules::CapturedRuleKind::Perks> candidate;
			h & candidate;
			nativeRules::validatePilotPerks(candidate, h.hasFeature(Handler::Version::NEW_HORIZONS_NATIVE_RULES_REDESIGN));
			newHorizonsHeroes::validateCommandPerkSerialization(candidate,
				h.hasFeature(Handler::Version::NEW_HORIZONS_COMMAND_AUTHORITY),
				h.hasFeature(Handler::Version::NEW_HORIZONS_LEADERSHIP_EFFICIENCY),
				h.hasFeature(Handler::Version::NEW_HORIZONS_FOUR_OFFER_PROGRESSION), h.hasFeature(Handler::Version::NEW_HORIZONS_ESTATES));
			heroPerkRules = std::move(candidate);
		}
		if(!h.saving) newHorizonsNecromancy::validatePolicySerialization(heroPerkRules,
			h.hasFeature(Handler::Version::NEW_HORIZONS_SKELETON_NECROMANCY),
			h.hasFeature(Handler::Version::NEW_HORIZONS_NECROMANCY_POLICY_V2));
		if(!h.saving) newHorizonsHeroes::validateWeightedPerkSerialization(heroPerkRules,
			h.hasFeature(Handler::Version::NEW_HORIZONS_WEIGHTED_PERKS_AND_DRUID_SPECIALTIES), h.hasFeature(Handler::Version::NEW_HORIZONS_R2_PERK_OFFERS),
			h.hasFeature(Handler::Version::NEW_HORIZONS_STRICT_PERK_PROGRESSION),
			h.hasFeature(Handler::Version::NEW_HORIZONS_OPTIONAL_QUICK_STUDY),
			h.hasFeature(Handler::Version::NEW_HORIZONS_PASSIVE_FACTION_SKILLS));
		if(!h.saving) newHorizonsHeroes::validateSylvanTacticsSerialization(heroPerkRules,
			h.hasFeature(Handler::Version::NEW_HORIZONS_SYLVAN_TACTICS));
		if(!h.saving) newHorizonsHeroes::validateCrisisCommandProfileSerialization(heroPerkRules,
			h.hasFeature(Handler::Version::NEW_HORIZONS_CRISIS_COMMAND));
		if(!h.saving)
			newHorizonsHeroes::validatePerkRules(heroPerkRules);
	}
	else
	{
		if(h.saving && newHorizonsHeroes::usesPerkRules(heroPerkRules))
			throw std::runtime_error("New Horizons perk world rules require the new save format");
		if(!h.saving)
			heroPerkRules = JsonNode();
	}
}

template <typename Handler>
void CGameState::serializeWorldCreatureAndArtifactRules(Handler & h)
{
	if(h.hasFeature(Handler::Version::NEW_HORIZONS_CREATURE_CATEGORIES))
	{
		if(h.saving)
			h & creatureCategoryRules;
		else
		{
			newHorizonsCreatures::CreatureCategoryRules candidate;
			h & candidate;
			newHorizonsCreatures::validateCreatureCategoryEntities(candidate);
			creatureCategoryRules = std::move(candidate);
		}
	}
	else if(!h.saving)
		creatureCategoryRules = newHorizonsCreatures::CreatureCategoryRules();

	if(h.hasFeature(Handler::Version::NEW_HORIZONS_RANDOM_ARTIFACT_POOL))
	{
		if(h.saving)
			artifactRandomPool::validateExclusions(randomArtifactPoolExclusions);
		h & randomArtifactPoolExclusions;
		if(!h.saving)
			artifactRandomPool::validateExclusions(randomArtifactPoolExclusions);
	}
	else if(h.saving && !randomArtifactPoolExclusions.empty())
		throw std::runtime_error("Random artifact pool exclusions require the new save format");
	else if(!h.saving)
		randomArtifactPoolExclusions.clear();
}

template <typename Handler>
void CGameState::serializeWorldGovernors(Handler & h)
{
	if(h.hasFeature(Handler::Version::NEW_HORIZONS_GOVERNORS))
		h & governorInterregnum;
	else if(!h.saving)
		governorInterregnum = {};

	if(!h.saving)
	{
		validateGovernorProjectTracksSerialization(h.hasFeature(Handler::Version::NEW_HORIZONS_GOVERNOR_PROJECT_TRACKS));
		validateGovernorJurisdictionSerialization(h.hasFeature(Handler::Version::NEW_HORIZONS_GOVERNORS));
		validateGovernorResearchSerialization(h.hasFeature(Handler::Version::NEW_HORIZONS_GOVERNOR_RESEARCH));
	}
}
