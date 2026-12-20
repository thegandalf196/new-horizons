/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "CGameState.h"
#include "../mapping/CMap.h"
#include "../mapObjects/CGHeroInstance.h"
#include "../mapObjects/TownSpecialization.h"
#include "../entities/hero/NewHorizonsQuartermasterMigration.h"
#include "../entities/hero/NewHorizonsHazardousBeastsMigration.h"
#include "../entities/hero/NewHorizonsFortressSpecialties.h"
#include "../IGameSettings.h"
#include "../entities/hero/LeadershipModeContent.h"
#include "../battle/NewHorizonsDebuffStatuses.h"
#include "../battle/resistance/ResistanceRulesBlock.h"
#include "../json/JsonNode.h"

nativeRules::CapturedRulePool * IGameInfoCallback::getCapturedRulePoolForAdmission() const
{
	return nullptr;
}

const nativeRules::CompiledCapabilityRules * IGameInfoCallback::getCompiledHeroCapabilityRules() const
{
	return nullptr;
}

void CGameState::captureFreshWorldRules()
{
	heroCommandRules = getSettings().getValue(EGameSettings::COMBAT_HERO_COMMANDS);
	// Fresh worlds freeze effective scalar rules; binary load has a separate
	// absent-row normalization in GameSettings::serialize.
	map->captureCombatScalarSettings();
	newHorizonsTowns::captureSpecializations(*map);
	const auto developmentPrerequisites = EGameSettings::TOWNS_DEVELOPMENT_PREREQUISITES;
	map->overrideGameSetting(developmentPrerequisites, JsonNode(getSettings().getBoolean(developmentPrerequisites)));
	heroCommands::validateRules(heroCommandRules);
	auto capturedMagicRules = getSettings().getValue(EGameSettings::MAGIC_NEW_HORIZONS);
	// Rules with the Resistance block take the installed effect table here, once;
	// a hostile timed spell without a row refuses the game before it starts.
	if(capturedMagicRules.isStruct() && capturedMagicRules.Struct().contains("resistance"))
		resistance::completeCapturedEffects(capturedMagicRules,
			JsonNode(JsonPath::builtin("config/newHorizonsResistanceEffects"))["effects"],
			newHorizonsDebuffStatuses::hostileTimedSpellKeys());
	magicRules = std::move(capturedMagicRules);
	newHorizonsMagic::validateRules(magicRules);
	auto capturedHeroDevelopmentRules = getSettings().getValue(EGameSettings::HEROES_NEW_HORIZONS);
	newHorizonsHeroes::validateHeroRules(capturedHeroDevelopmentRules, true);
	heroDevelopmentRules = std::move(capturedHeroDevelopmentRules);
	heroCapabilityRules = getSettings().getValue(EGameSettings::HEROES_NEW_HORIZONS_CAPABILITIES);
	newHorizonsHeroes::validateCapabilityRules(heroCapabilityRules, true);
	heroMasteryRules = getSettings().getValue(EGameSettings::HEROES_NEW_HORIZONS_MASTERIES);
	newHorizonsHeroes::validateMasteryRules(heroMasteryRules);
	auto capturedHeroPerkRules = getSettings().getValue(EGameSettings::HEROES_NEW_HORIZONS_PERKS);
	leadershipModeContent::adaptPerkCatalogue(leadershipMode, capturedHeroPerkRules);
	heroPerkRules = std::move(capturedHeroPerkRules);
	newHorizonsHeroes::validateWeightedPerkCapture(heroDevelopmentRules, heroPerkRules);
	admitWorldRuleDocuments();
	creatureCategoryRules = newHorizonsCreatures::captureCreatureCategoryRules(getSettings().getValue(EGameSettings::CREATURES_NEW_HORIZONS_CATEGORIES));
	if(newHorizonsHeroes::usesRules(heroDevelopmentRules) && !newHorizonsHeroes::usesRules(heroCommandRules))
		throw std::runtime_error("New Horizons hero ratings require enabled hero commands");
}

void CGameState::admitWorldRuleDocuments()
{
	const auto admit = [this](auto & reference, nativeRules::CapturedRuleKind kind)
	{
		const auto id = reference.owner() ? capturedRulePool.adopt(reference.owner())
			: capturedRulePool.intern(kind, reference.document());
		reference.bind(capturedRulePool.document(id, kind));
	};
	admit(heroDevelopmentRules, nativeRules::CapturedRuleKind::WorldDevelopment);
	admit(heroCapabilityRules, nativeRules::CapturedRuleKind::WorldCapability);
	admit(heroMasteryRules, nativeRules::CapturedRuleKind::Mastery);
	admit(heroPerkRules, nativeRules::CapturedRuleKind::Perks);
	admit(magicRules, nativeRules::CapturedRuleKind::WorldMagic);
}

void CGameState::prepareCapturedRulePool()
{
	admitWorldRuleDocuments();
	if(!map) return;
	// Includes imprisoned/garrisoned heroes, independently of the visible list.
	for(const auto & object : map->objects)
		if(auto * hero = dynamic_cast<CGHeroInstance *>(object.get()))
			hero->admitCapturedRuleSet(capturedRulePool);
	for(const auto identity : map->getHeroesInPool())
		if(auto * hero = map->tryGetFromHeroPool(identity))
			hero->admitCapturedRuleSet(capturedRulePool);
}

void CGameState::replaceCapturedPerkRules(JsonNode rules)
{
	nativeRules::CapturedRuleRef<nativeRules::CapturedRuleKind::Perks> candidate;
	candidate.replace(std::move(rules));
	const auto id = capturedRulePool.adopt(candidate.owner());
	candidate.bind(capturedRulePool.document(id, nativeRules::CapturedRuleKind::Perks));
	heroPerkRules = std::move(candidate);
}

namespace
{
/// Strict progression saves only legal ordered prefixes: a perk needs every lower
/// tier of its Skill filled first. Keep the migrated selections that form such a
/// prefix (reordered by tier) and drop the rest; their tiers reopen as mandatory
/// offers. Returns the number dropped.
int keepLegalQuartermasterMigrationPrefix(const std::shared_ptr<const nativeRules::CapturedPerkRules> & rules,
	std::vector<newHorizonsHeroes::PerkSelection> & selections)
{
	newHorizonsHeroes::PerkState prefix;
	prefix.bindCapturedRules(rules);
	std::vector<newHorizonsHeroes::PerkSelection> kept;
	auto remaining = selections;
	for(bool progressed = true; progressed;)
	{
		progressed = false;
		for(auto entry = remaining.begin(); entry != remaining.end();)
		{
			if(!prefix.canAcquirePerk(entry->skillId, entry->perkId, 3))
			{
				++entry;
				continue;
			}
			kept.push_back(*entry);
			prefix.replaceSelected(kept);
			entry = remaining.erase(entry);
			progressed = true;
		}
	}
	selections = std::move(kept);
	return static_cast<int>(remaining.size());
}
}

void CGameState::migrateQuartermasterRoster()
{
	if(map && newHorizonsQuartermaster::needsRosterMigration(heroPerkRules.document()))
		migrateQuartermasterRoster(getSettings().getValue(EGameSettings::HEROES_NEW_HORIZONS_PERKS),
			getSettings().getValue(EGameSettings::HEROES_NEW_HORIZONS));
	refreshQuartermasterPerkTable(getSettings().getValue(EGameSettings::HEROES_NEW_HORIZONS_PERKS));
}

void CGameState::refreshQuartermasterPerkTable(const JsonNode & shippedPerks)
{
	using nativeRules::CapturedRuleDocument;
	using nativeRules::CapturedRuleKind;
	using newHorizonsQuartermaster::needsPerkTableRefresh;
	if(!map)
		return;
	std::vector<std::pair<CGHeroInstance *, std::shared_ptr<const CapturedRuleDocument>>> plans;
	std::shared_ptr<const CapturedRuleDocument> worldPerks;
	try
	{
		if(needsPerkTableRefresh(heroPerkRules.document(), shippedPerks))
			worldPerks = CapturedRuleDocument::compile(CapturedRuleKind::Perks,
				newHorizonsQuartermaster::refreshedPerkTable(heroPerkRules.document(), shippedPerks));
		std::map<const JsonNode *, std::shared_ptr<const CapturedRuleDocument>> documents;
		const auto plan = [&](CGHeroInstance * hero)
		{
			const auto & perks = hero->getPerkState().getRules();
			if(!needsPerkTableRefresh(perks, shippedPerks))
				return;
			auto & document = documents[&perks];
			if(!document)
				document = CapturedRuleDocument::compile(CapturedRuleKind::Perks,
					newHorizonsQuartermaster::refreshedPerkTable(perks, shippedPerks));
			newHorizonsHeroes::PerkState candidate; // validate before any hero changes
			candidate.bindCapturedRules(document->perks());
			candidate.replaceSelected(hero->getPerkState().getSelected());
			plans.emplace_back(hero, document);
		};
		for(const auto & object : map->objects)
			if(auto * hero = dynamic_cast<CGHeroInstance *>(object.get()))
				plan(hero);
		for(const auto identity : map->getHeroesInPool())
			if(auto * hero = map->tryGetFromHeroPool(identity))
				plan(hero);
	}
	catch(const std::exception & error)
	{
		logGlobal->error("Quartermaster perk table refresh skipped; the game keeps its recorded texts: %s", error.what());
		return;
	}
	if(!worldPerks && plans.empty())
		return;
	for(auto & [hero, document] : plans)
		hero->adoptQuartermasterMigration(document, nullptr, hero->getPerkState().getSelected(), 0);
	if(worldPerks)
		heroPerkRules.bind(worldPerks);
	capturedRulePool = nativeRules::CapturedRulePool();
	prepareCapturedRulePool();
	logGlobal->info("Quartermaster perk table refreshed for %d heroes", plans.size());
}

void CGameState::migrateQuartermasterRoster(const JsonNode & shippedPerks, const JsonNode & shippedHeroes)
{
	using nativeRules::CapturedRuleDocument;
	using nativeRules::CapturedRuleKind;
	if(!map || !newHorizonsQuartermaster::needsRosterMigration(heroPerkRules.document()))
		return;
	struct HeroPlan
	{
		CGHeroInstance * hero;
		std::shared_ptr<const CapturedRuleDocument> perks;
		std::shared_ptr<const CapturedRuleDocument> growth;
		newHorizonsQuartermaster::SelectionMigration selections;
	};
	std::vector<HeroPlan> plans;
	std::shared_ptr<const CapturedRuleDocument> worldPerks;
	std::shared_ptr<const CapturedRuleDocument> worldDevelopment;
	try
	{
		worldPerks = CapturedRuleDocument::compile(CapturedRuleKind::Perks,
			newHorizonsQuartermaster::migratedPerkRules(heroPerkRules.document(), shippedPerks));
		worldDevelopment = CapturedRuleDocument::compile(CapturedRuleKind::WorldDevelopment,
			newHorizonsQuartermaster::migratedWorldDevelopment(heroDevelopmentRules.document(), shippedHeroes));
		std::map<const JsonNode *, std::shared_ptr<const CapturedRuleDocument>> perkDocuments;
		std::map<const JsonNode *, std::shared_ptr<const CapturedRuleDocument>> growthDocuments;
		const auto plan = [&](CGHeroInstance * hero)
		{
			const auto & perks = hero->getPerkState().getRules();
			if(!newHorizonsQuartermaster::needsRosterMigration(perks))
				return;
			auto & perkDocument = perkDocuments[&perks];
			if(!perkDocument)
				perkDocument = CapturedRuleDocument::compile(CapturedRuleKind::Perks,
					newHorizonsQuartermaster::migratedPerkRules(perks, shippedPerks));
			const auto & growth = hero->getPrimaryGrowthRules();
			auto & growthDocument = growthDocuments[&growth];
			if(!growthDocument)
				growthDocument = CapturedRuleDocument::compile(CapturedRuleKind::ResolvedDevelopment,
					newHorizonsQuartermaster::migratedResolvedDevelopment(growth, shippedHeroes,
						HeroClassID::encode(hero->getHeroClassID().getNum())));
			auto selections = newHorizonsQuartermaster::migratedSelections(
				hero->getPerkState().getSelected(), hero->canLearnSkill());
			selections.refunded += keepLegalQuartermasterMigrationPrefix(perkDocument->perks(), selections.selections);
			// Validate the complete hero result before any hero changes.
			newHorizonsHeroes::PerkState candidate;
			candidate.bindCapturedRules(perkDocument->perks());
			candidate.replaceSelected(selections.selections);
			plans.push_back({hero, perkDocument, growthDocument, std::move(selections)});
		};
		for(const auto & object : map->objects)
			if(auto * hero = dynamic_cast<CGHeroInstance *>(object.get()))
				plan(hero);
		for(const auto identity : map->getHeroesInPool())
			if(auto * hero = map->tryGetFromHeroPool(identity))
				plan(hero);
	}
	catch(const std::exception & error)
	{
		logGlobal->error("Quartermaster roster migration skipped; the game keeps its recorded rules: %s", error.what());
		return;
	}
	int moved = 0;
	int refunded = 0;
	for(auto & entry : plans)
	{
		moved += entry.selections.quartermasterRank > 0;
		refunded += entry.selections.refunded;
		entry.hero->adoptQuartermasterMigration(entry.perks, entry.growth,
			std::move(entry.selections.selections), entry.selections.quartermasterRank);
	}
	heroPerkRules.bind(worldPerks);
	heroDevelopmentRules.bind(worldDevelopment);
	capturedRulePool = nativeRules::CapturedRulePool();
	prepareCapturedRulePool();
	logGlobal->info("Quartermaster roster migration: %d heroes upgraded, %d gained Quartermaster, %d perks refunded",
		plans.size(), moved, refunded);
}

void CGameState::migrateHazardousBeasts()
{
	if(map && newHorizonsBeastsMigration::needsMigration(heroPerkRules.document()))
		migrateHazardousBeasts(getSettings().getValue(EGameSettings::HEROES_NEW_HORIZONS_PERKS),
			getSettings().getValue(EGameSettings::HEROES_NEW_HORIZONS));
}

void CGameState::migrateHazardousBeasts(const JsonNode & shippedPerks, const JsonNode & shippedHeroes)
{
	using nativeRules::CapturedRuleDocument;
	using nativeRules::CapturedRuleKind;
	if(!map || !newHorizonsBeastsMigration::needsMigration(heroPerkRules.document()))
		return;
	struct HeroPlan
	{
		CGHeroInstance * hero;
		std::shared_ptr<const CapturedRuleDocument> perks;
		std::shared_ptr<const CapturedRuleDocument> growth;
		newHorizonsBeastsMigration::SelectionMigration selections;
	};
	std::vector<HeroPlan> plans;
	std::shared_ptr<const CapturedRuleDocument> worldPerks;
	std::shared_ptr<const CapturedRuleDocument> worldDevelopment;
	try
	{
		worldPerks = CapturedRuleDocument::compile(CapturedRuleKind::Perks,
			newHorizonsBeastsMigration::migratedPerkRules(heroPerkRules.document(), shippedPerks));
		worldDevelopment = CapturedRuleDocument::compile(CapturedRuleKind::WorldDevelopment,
			newHorizonsBeastsMigration::migratedDevelopment(heroDevelopmentRules.document(), shippedHeroes));
		std::map<const JsonNode *, std::shared_ptr<const CapturedRuleDocument>> perkDocuments;
		std::map<const JsonNode *, std::shared_ptr<const CapturedRuleDocument>> growthDocuments;
		const auto plan = [&](CGHeroInstance * hero)
		{
			const auto & perks = hero->getPerkState().getRules();
			if(!newHorizonsBeastsMigration::needsMigration(perks))
				return;
			auto & perkDocument = perkDocuments[&perks];
			if(!perkDocument)
				perkDocument = CapturedRuleDocument::compile(CapturedRuleKind::Perks,
					newHorizonsBeastsMigration::migratedPerkRules(perks, shippedPerks));
			const auto & growth = hero->getPrimaryGrowthRules();
			auto & growthDocument = growthDocuments[&growth];
			if(!growthDocument)
				growthDocument = CapturedRuleDocument::compile(CapturedRuleKind::ResolvedDevelopment,
					newHorizonsBeastsMigration::migratedDevelopment(growth, shippedHeroes));
			auto selections = newHorizonsBeastsMigration::migratedSelections(hero->getPerkState().getSelected());
			selections.refunded += keepLegalQuartermasterMigrationPrefix(perkDocument->perks(), selections.selections);
			// Validate the complete hero result before any hero changes.
			newHorizonsHeroes::PerkState candidate;
			candidate.bindCapturedRules(perkDocument->perks());
			candidate.replaceSelected(selections.selections);
			plans.push_back({hero, perkDocument, growthDocument, std::move(selections)});
		};
		for(const auto & object : map->objects)
			if(auto * hero = dynamic_cast<CGHeroInstance *>(object.get()))
				plan(hero);
		for(const auto identity : map->getHeroesInPool())
			if(auto * hero = map->tryGetFromHeroPool(identity))
				plan(hero);
	}
	catch(const std::exception & error)
	{
		logGlobal->error("Hazardous Beasts migration skipped; the game keeps its recorded rules: %s", error.what());
		return;
	}
	int refunded = 0;
	int mapped = 0;
	for(auto & entry : plans)
	{
		refunded += entry.selections.refunded;
		mapped += entry.selections.mapped;
		entry.hero->adoptQuartermasterMigration(entry.perks, entry.growth, std::move(entry.selections.selections), 0);
		// Rank and perk bonuses follow the new Skill block; Merist's Hydras gain Immortal Flesh early.
		entry.hero->recreateSecondarySkillsBonuses();
		newHorizonsHeroes::installFortressSpecialtyBonuses(*entry.hero);
	}
	heroPerkRules.bind(worldPerks);
	heroDevelopmentRules.bind(worldDevelopment);
	capturedRulePool = nativeRules::CapturedRulePool();
	prepareCapturedRulePool();
	logGlobal->info("Hazardous Beasts migration: %d heroes upgraded, %d Bulwark perks refunded, %d Vanish perks became Permanent Shadow",
		plans.size(), refunded, mapped);
}
