/*
 * NewHorizonsHeroGrowthTest.cpp, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#include "StdInc.h"
#include "../../PerkStateFixture.h"
#include "../../PerkTestSetup.h"
#include "HeroCommandFixture.h"
#include "../../../AI/BattleAI/BattleEvaluator.h"
#include "../../../lib/callback/CBattleCallback.h"
#include "../../hero/NewHorizonsHeroRulesFixture.h"
#include "../../../lib/callback/GameRandomizer.h"
#include "../../../lib/pathfinder/CPathfinder.h"
#include "../../../lib/pathfinder/PathfinderOptions.h"
#include "../../../lib/pathfinder/TurnInfo.h"
#include "../../../lib/mapping/TerrainTile.h"
#include "../../../lib/spells/CSpell.h"
#include "../../../lib/battle/Destination.h"
#include "../../../server/ServerSpellCastEnvironment.h"
#include "../../../server/battles/BattleProcessor.h"
#include "../../../server/queries/MapQueries.h"
#include "../../../server/queries/QueriesProcessor.h"
#include "../../../lib/spells/ProxyCaster.h"
#include "../../../lib/spells/ObstacleCasterProxy.h"
#include "../../../lib/bonuses/Bonus.h"
#include "../../../lib/networkPacks/PacksForClient.h"
#include "../../../lib/networkPacks/StackLocation.h"
#include "../../../lib/entities/hero/CHeroHandler.h"
#include "../../../lib/entities/hero/CHero.h"
#include "../../../lib/entities/hero/CHeroClass.h"
#include "../../../lib/entities/hero/NewHorizonsPerkState.h"
#include "../../../lib/entities/hero/NewHorizonsPrimaryGrowth.h"
#include "../../../lib/entities/hero/NewHorizonsFourOfferProgression.h"
#include "../../../lib/entities/hero/NewHorizonsCapabilityRules.h"
#include "../../../lib/CPlayerState.h"
#include "../../../lib/CSkillHandler.h"
#include "../../../lib/gameState/CGameState.h"
#include "../../../lib/GameConstants.h"
#include "../../../lib/GameSettings.h"
#include "../../../lib/filesystem/ResourcePath.h"
#include "../../../lib/bonuses/BonusParameters.h"
#include "../../../lib/bonuses/Limiters.h"
#include "../../../lib/bonuses/Propagators.h"
#include "../../../lib/bonuses/Updaters.h"
#include "../../../lib/campaign/CampaignState.h"
#include "../../../lib/gameState/CGameStateCampaign.h"
#include "../../../lib/gameState/TavernHeroesPool.h"
#include "../../../lib/mapObjects/MiscObjects.h"
#include "../../../lib/mapObjects/ObjectTemplate.h"
#include "../../../lib/mapObjects/Quest.h"
#include "../../../lib/mapObjects/CGTownInstance.h"
#include "../../../lib/mapObjects/TownBuildingInstance.h"
#include "../../../lib/mapping/CCastleEvent.h"
#include "../../../lib/modding/CModHandler.h"
#include "../../../lib/rmg/CMapGenOptions.h"
#include "../../../lib/serializer/CMemorySerializer.h"

#include <functional>
#include <algorithm>
#include <array>
#include <memory>
#include <string>
#include <string_view>

// Growth formula fixtures retain the finite Orders-only historical coefficients.
// The issuance marker is part of that complete capture, independent of current
// Warfare defaults; installed-profile fixtures below opt into current Orders.
class GrowthCommandFixture : public HeroCommandFixture
{
protected:
	void mapLoaded(CMap * loaded) override
	{
		if(!useCommands || useRevisedOrders)
			return HeroCommandFixture::mapLoaded(loaded);
		TinyMapGameTest::mapLoaded(loaded);
		JsonNode file(JsonPath::builtin("config/newHorizonsCombatV3"));
		auto rules = file["combat"]["heroCommands"];
		rules["commandResourcePolicyVersion"].Integer() = 1;
		rules.setOverrideFlag(true);
		heroCommands::validateRules(rules);
		loaded->overrideGameSetting(EGameSettings::COMBAT_HERO_COMMANDS, rules);
	}
};

class NewHorizonsHeroGrowthTest : public GrowthCommandFixture
{
protected:
	void prepareScaledExpert(SpellID spell)
	{
		prepareCommands(true);
		attackerSideHero->setPrimarySkill(PrimarySkill::SPELL_POWER, 43, ChangeValueMode::ABSOLUTE);
		attackerSideHero->setPrimarySkill(PrimarySkill::KNOWLEDGE, 100, ChangeValueMode::ABSOLUTE);
		setTestSpellPointTotal(attackerSideHero, attackerSideHero->manaLimit());
		attackerSideHero->addNewBonus(std::make_shared<Bonus>(BonusDuration::PERMANENT, BonusType::MAGIC_SCHOOL_SKILL,
			BonusSource::OTHER, 3, BonusSourceID(), BonusSubtypeID(SpellSchool::ANY)));
		attackerSideHero->addSpellToSpellbook(spell);
	}

	bool growthEnabled = true;
	int extraChance = 100;
	bool legacyMagicRules = false;
	void mapLoaded(CMap * map) override
	{
		GrowthCommandFixture::mapLoaded(map);
		// Real turn processing needs a usable Calendar.  Tiny maps do not carry
		// the global calendar settings reliably, so pin the canonical Heroes III
		// week/month lengths in this server-side fixture before state init.
		JsonNode daysPerWeek;
		daysPerWeek.Integer() = 7;
		map->overrideGameSetting(EGameSettings::GENERAL_DAYS_PER_WEEK, daysPerWeek);
		JsonNode weeksPerMonth;
		weeksPerMonth.Integer() = 4;
		map->overrideGameSetting(EGameSettings::GENERAL_WEEKS_PER_MONTH, weeksPerMonth);
		auto rules = growthEnabled ? testHeroRules() : JsonNode();
		if(growthEnabled)
			for(auto & extra : rules["extraGrowth"].Vector())
				for(int rank = 1; rank <= 3; ++rank)
					extra["chances"].Vector()[rank].Integer() = extraChance;
		map->overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS, rules);
		if(legacyMagicRules)
		{
			// Keep the legacy Fire Wall trigger/divisor regression isolated from
			// the v2 placement and damage-snapshot protocol.
			map->overrideGameSetting(EGameSettings::MAGIC_NEW_HORIZONS, JsonNode());
		}
		captureLegacyPerkOfferPolicy(*map);
	}

};

class NewHorizonsVersionThreeHeroGrowthTest : public NewHorizonsHeroGrowthTest
{
protected:
	void mapLoaded(CMap * map) override
	{
		NewHorizonsHeroGrowthTest::mapLoaded(map);
		auto rules = testHeroRules();
		for(auto & [id, profile] : rules["classProfiles"].Struct())
		{
			profile["progressionVersion"].Integer() = newHorizonsHeroes::PRIMARY_PROFILE_VERSION_TWENTY_POINT;
			profile["starting"].Vector().clear();
			profile["growth"].Vector().clear();
			for(int value : {30, 45, 10, 15})
				profile["starting"].Vector().emplace_back(value);
			for(int value : {6, 9, 2, 3})
				profile["growth"].Vector().emplace_back(value);
		}
		map->overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS, rules);
	}
};

TEST_F(NewHorizonsVersionThreeHeroGrowthTest, GuaranteedConfiguredSkillBonusesReachLevelupRolls)
{
	startGame();
	attackerSideHero->setSecSkillLevel(SecondarySkill::OFFENCE, 3, ChangeValueMode::ABSOLUTE);
	attackerSideHero->setSecSkillLevel(SecondarySkill::ARMORER, 3, ChangeValueMode::ABSOLUTE);
	const auto view = attackerSideHero->getPrimaryGrowthView();
	ASSERT_TRUE(view);
	ASSERT_EQ(view->extraGrowth.size(), 2);
	EXPECT_EQ(gameHandler->randomizer->rollPrimarySkillsForLevelup(attackerSideHero), (std::array<int, 4>{7, 10, 2, 3}));
	const auto before = view->base;
	gameHandler->onAdvInterfaceReady(attackerSideHero->getOwner());
	attackerSideHero->setExperience(LIBRARY->heroh->reqExp(2), ChangeValueMode::ABSOLUTE);
	gameHandler->levelUpHero(attackerSideHero);
	const auto after = attackerSideHero->getPrimaryGrowthView();
	ASSERT_TRUE(after);
	const std::array<int, 4> expected{7, 10, 2, 3};
	EXPECT_EQ(after->lastGains, expected);
	for(size_t attribute = 0; attribute < expected.size(); ++attribute)
		EXPECT_EQ(after->base[attribute] - before[attribute], expected[attribute]);
	attackerSideHero->setSecSkillLevel(SecondarySkill::OFFENCE, 0, ChangeValueMode::ABSOLUTE);
	attackerSideHero->setSecSkillLevel(SecondarySkill::ARMORER, 0, ChangeValueMode::ABSOLUTE);
	EXPECT_EQ(gameHandler->randomizer->rollPrimarySkillsForLevelup(attackerSideHero), (std::array<int, 4>{6, 9, 2, 3}));
}

namespace
{
constexpr auto WISDOM_SKILL_ID = "new-horizons:wisdom";
constexpr auto ARCANE_INSIGHT_ID = "new-horizons:wisdom.arcaneInsight";

bool setArcaneInsightStatus(JsonNode & rules, std::string_view status)
{
	auto & perks = rules["skills"][WISDOM_SKILL_ID]["perks"].Vector();
	const auto arcaneInsight = std::find_if(perks.begin(), perks.end(), [](const JsonNode & perk)
	{
		return perk["id"].String() == ARCANE_INSIGHT_ID;
	});
	if(arcaneInsight == perks.end())
		return false;
	(*arcaneInsight)["effect"]["status"].String() = std::string(status);
	return true;
}

int growthChance(const newHorizonsHeroes::PrimaryGrowthView & view, SecondarySkill skill)
{
	const auto opportunity = std::find_if(view.extraGrowth.begin(), view.extraGrowth.end(), [skill](const auto & entry)
	{
		return entry.skill == skill;
	});
	return opportunity == view.extraGrowth.end() ? -1 : opportunity->chancePercent;
}
}

class NewHorizonsInstalledSkillGrowthTest : public GrowthCommandFixture
{
public:
	NewHorizonsInstalledSkillGrowthTest() { useRevisedOrders = true; }
	protected:
	bool wisdomGrowthChanceAtHundred = false;

	void mapLoaded(CMap * map) override
	{
		GrowthCommandFixture::mapLoaded(map);
		JsonNode perkRules(JsonPath::builtin("config/newHorizonsPerks"));
		map->overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS_PERKS, perkRules);

		if(wisdomGrowthChanceAtHundred)
		{
			JsonNode growthRules(JsonPath::builtin("config/newHorizonsHeroes"));
			auto & opportunities = growthRules["extraGrowth"].Vector();
			const auto wisdom = std::find_if(opportunities.begin(), opportunities.end(), [](const JsonNode & entry)
			{
				return entry["skill"].String() == WISDOM_SKILL_ID;
			});
			if(wisdom == opportunities.end())
				throw std::runtime_error("Missing Wisdom growth opportunity in installed hero rules");
			for(int rank = 1; rank <= 3; ++rank)
				(*wisdom)["chances"].Vector().at(static_cast<size_t>(rank)).Integer() = 100;
			map->overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS, growthRules);
		}
	}

	void startGameWithWizard()
	{
		const CreatureID token(0);
		TinyH3M::TinyH3MBuilder builder(EMapFormat::SOD);
		builder.size(36, false).playerActive(PlayerColor(0)).playerActive(PlayerColor(1))
			.hero({5, 5, 0}, HeroTypeID(HeroTypeID::decode("core:solmyr")), PlayerColor(0))
			.heroGarrison({{token, 1}})
			.hero({7, 7, 0}, HeroTypeID(1), PlayerColor(1))
			.heroGarrison({{token, 1}});
		startWithMap(std::move(builder));

		server.gameState = gameState();
		gameHandler = std::make_shared<CGameHandler>(server, gameState());
		gameHandler->randomizer->setSeed(seed);
		attackerSideHero = findHeroByOwner(PlayerColor(0));
		ASSERT_NE(attackerSideHero, nullptr);
		ASSERT_EQ(attackerSideHero->getHeroClass()->getJsonKey(), "core:wizard");
	}

	SecondarySkill wisdomSkill() const
	{
		const auto decoded = SecondarySkill::decode(WISDOM_SKILL_ID);
		return decoded < 0 ? SecondarySkill::NONE : SecondarySkill(decoded);
	}

	bool chooseOfferedPerk(CGHeroInstance * hero, const std::function<bool(const newHorizonsHeroes::PerkOfferCandidate &)> & matches)
	{
		const auto rankLookup = [hero](const std::string & skillId)
		{
			return hero->getPerkSkillRank(skillId);
		};
		for(uint64_t offerSeed = 0; offerSeed < perkTestSetup::seedLimit(hero->getPerkState(), 4096); ++offerSeed)
		{
			const auto offer = perkTestSetup::matching(hero->getPerkState(), matches, rankLookup, offerSeed, hero->getPerkOfferWeightContext());
			const auto candidate = std::find_if(offer.begin(), offer.end(), matches);
			if(candidate == offer.end())
				continue;
			const auto choice = static_cast<size_t>(std::distance(offer.begin(), candidate));
			gameHandler->levelUpHero(hero, offer, choice, offerSeed, false);
			return true;
		}
		return false;
	}

	bool chooseBasicWisdomPerk(CGHeroInstance * hero)
	{
		return chooseOfferedPerk(hero, [](const auto & candidate)
		{
			return candidate.selection.skillId == WISDOM_SKILL_ID && candidate.requiredRank == 1;
		});
	}

	bool chooseArcaneInsight(CGHeroInstance * hero)
	{
		return chooseOfferedPerk(hero, [](const auto & candidate)
		{
			return candidate.selection.perkId == ARCANE_INSIGHT_ID;
		});
	}
};

TEST_F(NewHorizonsInstalledSkillGrowthTest, ScopedSkillRanksUseInstalledGrowthMappings)
{
	const auto rules = LIBRARY->engineSettings()->getValue(EGameSettings::HEROES_NEW_HORIZONS);
	if(!newHorizonsHeroes::usesRules(rules))
		GTEST_SKIP() << "Requires the activated New Horizons preset";

	startGame();
	auto * hero = attackerSideHero;
	ASSERT_NE(hero, nullptr);
	const auto initialView = hero->getPrimaryGrowthView();
	ASSERT_TRUE(initialView);
	ASSERT_EQ(initialView->profile.progressionVersion, newHorizonsHeroes::PRIMARY_PROFILE_VERSION_TWENTY_POINT);

	struct ExpectedSkillGrowth
	{
		const char * id;
		PrimarySkill attribute;
	};
	const std::array<ExpectedSkillGrowth, 5> configuredSkills = {{
		{"new-horizons:offense", PrimarySkill::ATTACK},
		{"new-horizons:archery", PrimarySkill::ATTACK},
		{"new-horizons:armorer", PrimarySkill::DEFENSE},
		{"new-horizons:spellcraft", PrimarySkill::SPELL_POWER},
		{"new-horizons:wisdom", PrimarySkill::KNOWLEDGE}
	}};
	std::array<SecondarySkill, 5> skills;
	for(size_t index = 0; index < configuredSkills.size(); ++index)
	{
		const auto decoded = SecondarySkill::decode(configuredSkills[index].id);
		ASSERT_GE(decoded, 0) << configuredSkills[index].id;
		skills[index] = SecondarySkill(decoded);
		hero->setSecSkillLevel(skills[index], 0, ChangeValueMode::ABSOLUTE);
	}

	for(size_t index = 0; index < configuredSkills.size(); ++index)
	{
		for(int rank = 1; rank <= 3; ++rank)
		{
			hero->setSecSkillLevel(skills[index], rank, ChangeValueMode::ABSOLUTE);
			const auto view = hero->getPrimaryGrowthView();
			ASSERT_TRUE(view);
			ASSERT_EQ(view->extraGrowth.size(), 1u) << configuredSkills[index].id << " at rank " << rank;
			EXPECT_EQ(view->extraGrowth.front().skill, skills[index]);
			EXPECT_EQ(view->extraGrowth.front().attribute, configuredSkills[index].attribute);
			const auto & authored = rules["extraGrowth"].Vector();
			const auto row = std::find_if(authored.begin(), authored.end(), [&](const auto & entry)
				{ return entry["skill"].String() == configuredSkills[index].id; });
			ASSERT_NE(row, authored.end());
			// Volley Command (installed revisedSpecialties row) retires Orrin's historical
			// Archery skill specialty, so no skill earns a specialty growth bonus.
			const int specialty = 0;
			EXPECT_EQ(hero->getHeroType()->getJsonKey(), "core:orrin");
			EXPECT_EQ(hero->getSkillSpecialtyCoreBonusPercent(SecondarySkill(SecondarySkill::ARCHERY)), 0);
			const int authoredChance = (*row)["chances"].Vector().at(rank).Integer();
			EXPECT_EQ(view->extraGrowth.front().chancePercent, std::min(100, authoredChance * (100 + specialty) / 100));
		}
		hero->setSecSkillLevel(skills[index], 0, ChangeValueMode::ABSOLUTE);
	}
}

TEST_F(NewHorizonsInstalledSkillGrowthTest, ScopedSkillGrowthRandomizerContinuesAcrossSerialization)
{
	const auto rules = LIBRARY->engineSettings()->getValue(EGameSettings::HEROES_NEW_HORIZONS);
	if(!newHorizonsHeroes::usesRules(rules))
		GTEST_SKIP() << "Requires the activated New Horizons preset";

	startGame();
	auto * hero = attackerSideHero;
	ASSERT_NE(hero, nullptr);
	for(const auto * id : {"new-horizons:offense", "new-horizons:archery", "new-horizons:armorer",
		"new-horizons:spellcraft", "new-horizons:wisdom"})
	{
		const auto decoded = SecondarySkill::decode(id);
		ASSERT_GE(decoded, 0) << id;
		hero->setSecSkillLevel(SecondarySkill(decoded), 1, ChangeValueMode::ABSOLUTE);
	}

	const auto view = hero->getPrimaryGrowthView();
	ASSERT_TRUE(view);
	ASSERT_EQ(view->profile.progressionVersion, newHorizonsHeroes::PRIMARY_PROFILE_VERSION_TWENTY_POINT);
	ASSERT_EQ(view->extraGrowth.size(), 5u);
	const auto fixedGrowth = view->profile.growth;
	std::array<int, GameConstants::PRIMARY_SKILLS> maximumSkillBonus{};
	for(const auto & opportunity : view->extraGrowth)
		++maximumSkillBonus[opportunity.attribute.getNum()];
	const auto expectWithinGrowthBounds = [&](const auto & gains)
	{
		for(int attribute = 0; attribute < GameConstants::PRIMARY_SKILLS; ++attribute)
		{
			EXPECT_GE(gains[attribute], fixedGrowth[attribute]);
			EXPECT_LE(gains[attribute], fixedGrowth[attribute] + maximumSkillBonus[attribute]);
		}
	};

	const auto firstRoll = gameHandler->randomizer->rollPrimarySkillsForLevelup(hero);
	expectWithinGrowthBounds(firstRoll);
	CMemorySerializer memory;
	memory.oser & *gameHandler->randomizer;
	GameRandomizer restored(*gameState());
	memory.iser & restored;

	bool sawFixedOnlyRoll = firstRoll == fixedGrowth;
	bool sawBonusRoll = firstRoll != fixedGrowth;
	for(int roll = 0; roll < 128; ++roll)
	{
		const auto expected = gameHandler->randomizer->rollPrimarySkillsForLevelup(hero);
		const auto actual = restored.rollPrimarySkillsForLevelup(hero);
		EXPECT_EQ(actual, expected) << "roll " << roll;
		expectWithinGrowthBounds(expected);
		sawFixedOnlyRoll |= expected == fixedGrowth;
		sawBonusRoll |= expected != fixedGrowth;
	}
	EXPECT_TRUE(sawFixedOnlyRoll) << "10% skill chances should also preserve failed rolls";
	EXPECT_TRUE(sawBonusRoll) << "10% skill chances should produce successful rolls";
}

TEST_F(NewHorizonsInstalledSkillGrowthTest, ArcaneInsightUsesLegalWisdomRanksAndCapturedSavedPerkState)
{
	const auto rules = LIBRARY->engineSettings()->getValue(EGameSettings::HEROES_NEW_HORIZONS);
	if(!newHorizonsHeroes::usesRules(rules))
		GTEST_SKIP() << "Requires the activated New Horizons preset";

	startGameWithWizard();
	auto * hero = attackerSideHero;
	ASSERT_NE(hero, nullptr);
	const auto wisdom = wisdomSkill();
	ASSERT_NE(wisdom, SecondarySkill::NONE);

	for(const auto * id : {"new-horizons:offense", "new-horizons:archery", "new-horizons:armorer",
		"new-horizons:spellcraft", WISDOM_SKILL_ID})
	{
		const auto decoded = SecondarySkill::decode(id);
		ASSERT_GE(decoded, 0) << id;
		hero->setSecSkillLevel(SecondarySkill(decoded), MasteryLevel::BASIC, ChangeValueMode::ABSOLUTE);
	}

	const auto rankLookup = [hero](const std::string & skillId)
	{
		return hero->getPerkSkillRank(skillId);
	};
	const auto wisdomRules = hero->getPerkState().getRules()["skills"][WISDOM_SKILL_ID]["perks"].Vector();
	const auto insightDefinition = std::find_if(wisdomRules.begin(), wisdomRules.end(), [](const JsonNode & perk)
	{
		return perk["id"].String() == ARCANE_INSIGHT_ID;
	});
	ASSERT_NE(insightDefinition, wisdomRules.end());
	ASSERT_EQ((*insightDefinition)["effect"]["status"].String(), "active");

	const auto initialView = hero->getPrimaryGrowthView();
	ASSERT_TRUE(initialView);
	ASSERT_EQ(initialView->extraGrowth.size(), 5u);
	EXPECT_EQ(growthChance(*initialView, wisdom), 10);
	EXPECT_FALSE(hero->getPerkState().canAdvanceSkillNormally(WISDOM_SKILL_ID, MasteryLevel::BASIC));
	const auto basicOffer = perkTestSetup::forSkill(hero->getPerkState(), WISDOM_SKILL_ID, rankLookup, 0, hero->getPerkOfferWeightContext());
	EXPECT_FALSE(std::any_of(basicOffer.begin(), basicOffer.end(), [](const auto & candidate)
	{
		return candidate.selection.perkId == ARCANE_INSIGHT_ID;
	}));

	ASSERT_TRUE(chooseBasicWisdomPerk(hero)) << "A Basic Wisdom perk should be selectable through the ordinary offer";
	EXPECT_TRUE(hero->getPerkState().canAdvanceSkillNormally(WISDOM_SKILL_ID, MasteryLevel::BASIC));
	gameHandler->levelUpHero(hero, wisdom, false);
	EXPECT_EQ(hero->getPerkSkillRank(WISDOM_SKILL_ID), MasteryLevel::ADVANCED);
	EXPECT_FALSE(hero->getPerkState().canAdvanceSkillNormally(WISDOM_SKILL_ID, MasteryLevel::ADVANCED));

	const auto advancedView = hero->getPrimaryGrowthView();
	ASSERT_TRUE(advancedView);
	ASSERT_EQ(advancedView->extraGrowth.size(), initialView->extraGrowth.size());
	EXPECT_EQ(growthChance(*advancedView, wisdom), 20);
	ASSERT_TRUE(chooseArcaneInsight(hero)) << "Arcane Insight should be offered after Basic perk selection and Advanced Wisdom";
	EXPECT_TRUE(hero->hasActivePerk(WISDOM_SKILL_ID, ARCANE_INSIGHT_ID));
	EXPECT_TRUE(hero->getPerkState().canAdvanceSkillNormally(WISDOM_SKILL_ID, MasteryLevel::ADVANCED));

	const auto insightView = hero->getPrimaryGrowthView();
	ASSERT_TRUE(insightView);
	ASSERT_EQ(insightView->extraGrowth.size(), advancedView->extraGrowth.size());
	EXPECT_EQ(insightView->profile.growth, advancedView->profile.growth);
	for(size_t index = 0; index < insightView->extraGrowth.size(); ++index)
	{
		const auto & before = advancedView->extraGrowth[index];
		const auto & after = insightView->extraGrowth[index];
		EXPECT_EQ(after.skill, before.skill) << "row " << index;
		EXPECT_EQ(after.attribute, before.attribute) << "row " << index;
		EXPECT_EQ(after.chancePercent, before.chancePercent) << "row " << index;
	}
	EXPECT_EQ(growthChance(*insightView, wisdom), 20);

	gameHandler->levelUpHero(hero, wisdom, false);
	EXPECT_EQ(hero->getPerkSkillRank(WISDOM_SKILL_ID), MasteryLevel::EXPERT);
	ASSERT_TRUE(hero->getPrimaryGrowthView());
	EXPECT_EQ(growthChance(*hero->getPrimaryGrowthView(), wisdom), 30);

	CMemorySerializer memory;
	memory.oser & *gameState();
	CGameState restored;
	memory.iser.cb = &restored;
	memory.iser.loadingGamestate = true;
	memory.iser & restored;
	auto * loaded = restored.getHero(hero->id);
	ASSERT_NE(loaded, nullptr);
	ASSERT_TRUE(loaded->hasActivePerk(WISDOM_SKILL_ID, ARCANE_INSIGHT_ID));
	ASSERT_TRUE(loaded->getPrimaryGrowthView());
	EXPECT_EQ(growthChance(*loaded->getPrimaryGrowthView(), wisdom), 30);

	loaded->setSecSkillLevel(wisdom, MasteryLevel::BASIC, ChangeValueMode::ABSOLUTE);
	EXPECT_FALSE(loaded->hasActivePerk(WISDOM_SKILL_ID, ARCANE_INSIGHT_ID));
	ASSERT_TRUE(loaded->getPrimaryGrowthView());
	EXPECT_EQ(growthChance(*loaded->getPrimaryGrowthView(), wisdom), 10);
	loaded->setSecSkillLevel(wisdom, MasteryLevel::ADVANCED, ChangeValueMode::ABSOLUTE);
	EXPECT_TRUE(loaded->hasActivePerk(WISDOM_SKILL_ID, ARCANE_INSIGHT_ID));
	ASSERT_TRUE(loaded->getPrimaryGrowthView());
	EXPECT_EQ(growthChance(*loaded->getPrimaryGrowthView(), wisdom), 20);

	EXPECT_TRUE(std::any_of(loaded->getPerkState().getSelected().begin(), loaded->getPerkState().getSelected().end(),
		[](const auto & selection) { return selection.skillId == WISDOM_SKILL_ID && selection.perkId != ARCANE_INSIGHT_ID; }));
	auto plannedState = loaded->getPerkState();
	// Remove the selected perk before marking its definition planned, keeping
	// the current ordered four-offer policy and remaining selections valid.
	auto plannedRules = plannedState.getRules();
	ASSERT_TRUE(setArcaneInsightStatus(plannedRules, "planned"));
	perkStateFixture::editSelected(plannedState, [&](auto & selected)
	{
		std::erase_if(selected, [](const auto & selection)
		{
			return selection.perkId == ARCANE_INSIGHT_ID;
		});
	});
	plannedState.replaceRules(std::move(plannedRules));
	const auto plannedOffer = plannedState.prepareOffer([loaded](const std::string & skillId)
	{
		return loaded->getPerkSkillRank(skillId);
	}, 7, loaded->getPerkOfferWeightContext());
	EXPECT_FALSE(std::any_of(plannedOffer.begin(), plannedOffer.end(), [](const auto & candidate)
	{
		return candidate.selection.perkId == ARCANE_INSIGHT_ID;
	}));
	// Current strict captures reject a selected planned entry; rejection keeps
	// the valid Basic-only selection and its compiled projection unchanged.
	const auto selectedBeforeRejection = plannedState.getSelected();
	EXPECT_THROW(perkStateFixture::editSelected(plannedState, [&](auto & selected)
	{
		selected.push_back({WISDOM_SKILL_ID, ARCANE_INSIGHT_ID});
	}), std::runtime_error);
	EXPECT_EQ(plannedState.getSelected(), selectedBeforeRejection);
	const_cast<newHorizonsHeroes::PerkState &>(loaded->getPerkState()) = std::move(plannedState);
	EXPECT_FALSE(loaded->hasActivePerk(WISDOM_SKILL_ID, ARCANE_INSIGHT_ID));
	ASSERT_TRUE(loaded->getPrimaryGrowthView());
	EXPECT_EQ(growthChance(*loaded->getPrimaryGrowthView(), wisdom), 20)
		<< "a saved selected identity does not activate when its captured rules mark it planned";
}

TEST_F(NewHorizonsInstalledSkillGrowthTest, ArcaneInsightPreservesExactTwentyAndThirtyPercentDrawBoundaries)
{
	const auto rules = LIBRARY->engineSettings()->getValue(EGameSettings::HEROES_NEW_HORIZONS);
	if(!newHorizonsHeroes::usesRules(rules))
		GTEST_SKIP() << "Requires the activated New Horizons preset";

	startGameWithWizard();
	auto * hero = attackerSideHero;
	ASSERT_NE(hero, nullptr);
	const auto wisdom = wisdomSkill();
	ASSERT_NE(wisdom, SecondarySkill::NONE);
	for(const auto * id : {"new-horizons:offense", "new-horizons:archery", "new-horizons:armorer",
		"new-horizons:spellcraft"})
	{
		const auto decoded = SecondarySkill::decode(id);
		ASSERT_GE(decoded, 0) << id;
		hero->setSecSkillLevel(SecondarySkill(decoded), MasteryLevel::NONE, ChangeValueMode::ABSOLUTE);
	}
	hero->setSecSkillLevel(wisdom, MasteryLevel::BASIC, ChangeValueMode::ABSOLUTE);
	ASSERT_TRUE(chooseBasicWisdomPerk(hero));
	gameHandler->levelUpHero(hero, wisdom, false);
	ASSERT_TRUE(chooseArcaneInsight(hero));

	const auto verifyBoundary = [&](int chance, int successfulDraw, int failedDraw)
	{
		const auto view = hero->getPrimaryGrowthView();
		ASSERT_TRUE(view);
		ASSERT_EQ(view->extraGrowth.size(), 1u);
		ASSERT_EQ(growthChance(*view, wisdom), chance);
		std::vector<newHorizonsHeroes::ExtraPrimaryRoll> opportunities;
		std::vector<int> draws;
		for(const auto & opportunity : view->extraGrowth)
		{
			opportunities.push_back({opportunity.attribute, opportunity.chancePercent});
			draws.push_back(opportunity.chancePercent);
		}
		const auto wisdomIndex = static_cast<size_t>(std::distance(view->extraGrowth.begin(),
			std::find_if(view->extraGrowth.begin(), view->extraGrowth.end(), [wisdom](const auto & opportunity)
			{
				return opportunity.skill == wisdom;
			})));
		ASSERT_LT(wisdomIndex, draws.size());
		const auto fixedGrowth = view->profile.growth;
		auto expectedWithKnowledge = fixedGrowth;
		++expectedWithKnowledge[PrimarySkill(PrimarySkill::KNOWLEDGE).getNum()];
		draws[wisdomIndex] = successfulDraw;
		EXPECT_EQ(newHorizonsHeroes::calculatePrimaryGrowth(view->profile, opportunities, draws), expectedWithKnowledge);
		draws[wisdomIndex] = failedDraw;
		EXPECT_EQ(newHorizonsHeroes::calculatePrimaryGrowth(view->profile, opportunities, draws), fixedGrowth);
	};

	verifyBoundary(20, 19, 20);
	gameHandler->levelUpHero(hero, wisdom, false);
	verifyBoundary(30, 29, 30);
}

TEST_F(NewHorizonsInstalledSkillGrowthTest, AuthoritativeLevelUpUsesPreOfferViewAndPreservesGrowthAfterArcaneInsight)
{
	const auto rules = LIBRARY->engineSettings()->getValue(EGameSettings::HEROES_NEW_HORIZONS);
	if(!newHorizonsHeroes::usesRules(rules))
		GTEST_SKIP() << "Requires the activated New Horizons preset";

	startGameWithWizard();
	auto * hero = attackerSideHero;
	ASSERT_NE(hero, nullptr);
	for(int index = 0; index < LIBRARY->skillh->size(); ++index)
		hero->setSecSkillLevel(SecondarySkill(index), MasteryLevel::NONE, ChangeValueMode::ABSOLUTE);
	const auto wisdom = wisdomSkill();
	ASSERT_NE(wisdom, SecondarySkill::NONE);
	hero->setSecSkillLevel(wisdom, MasteryLevel::BASIC, ChangeValueMode::ABSOLUTE);
	ASSERT_TRUE(chooseBasicWisdomPerk(hero));
	gameHandler->levelUpHero(hero, wisdom, false);
	ASSERT_TRUE(hero->getPrimaryGrowthView());
	EXPECT_EQ(growthChance(*hero->getPrimaryGrowthView(), wisdom), 20);

	const auto owner = hero->getOwner();
	hero->setExperience(LIBRARY->heroh->reqExp(hero->level + 1), ChangeValueMode::ABSOLUTE);
	CMemorySerializer beforeLevelUp;
	beforeLevelUp.oser & *gameHandler->randomizer;
	GameRandomizer expectedBeforeChoice(*gameState());
	beforeLevelUp.iser & expectedBeforeChoice;
	const auto expectedPrimaryGains = expectedBeforeChoice.rollPrimarySkillsForLevelup(hero);

	gameHandler->levelUpHero(hero);
	gameHandler->onAdvInterfaceReady(owner);
	const auto query = std::dynamic_pointer_cast<CHeroLevelUpDialogQuery>(gameHandler->queries->topQuery(owner));
	ASSERT_NE(query, nullptr);
	const auto groups = newHorizonsHeroes::fourOfferPerkGroups(query->hlu.fourOffers,
		newHorizonsHeroes::fourOfferCandidates(*gameState(), *hero));
	std::optional<int32_t> insightReply;
	for(size_t group = 0; group < groups.size(); ++group)
		for(const auto & candidate : groups[group])
			if(candidate.selection.perkId == ARCANE_INSIGHT_ID)
				insightReply = newHorizonsHeroes::fourOfferPerkReply(query->hlu.fourOffers,
					hero->getPerkState(), group, ARCANE_INSIGHT_ID);
	ASSERT_TRUE(insightReply);
	ASSERT_EQ(query->hlu.primaryGains, expectedPrimaryGains)
		<< "the authoritative primary roll is captured before the level-up perk offer";
	const auto gainsBeforePerkChoice = query->hlu.primaryGains;

	CMemorySerializer atChoice;
	atChoice.oser & *gameHandler->randomizer;
	GameRandomizer expectedNextRoll(*gameState());
	atChoice.iser & expectedNextRoll;
	ASSERT_TRUE(gameHandler->queryReply(query->queryID, *insightReply, owner));
	EXPECT_TRUE(hero->hasActivePerk(WISDOM_SKILL_ID, ARCANE_INSIGHT_ID));
	ASSERT_TRUE(hero->getPrimaryGrowthView());
	EXPECT_EQ(growthChance(*hero->getPrimaryGrowthView(), wisdom), 20);
	EXPECT_EQ(hero->getPrimaryGrowthView()->lastGains, gainsBeforePerkChoice);
	EXPECT_EQ(gameHandler->randomizer->rollPrimarySkillsForLevelup(hero),
		expectedNextRoll.rollPrimarySkillsForLevelup(hero));
}

TEST_F(NewHorizonsInstalledSkillGrowthTest, ArcaneInsightLeavesCustomHundredPercentWisdomChanceUnchanged)
{
	wisdomGrowthChanceAtHundred = true;
	const auto rules = LIBRARY->engineSettings()->getValue(EGameSettings::HEROES_NEW_HORIZONS);
	if(!newHorizonsHeroes::usesRules(rules))
		GTEST_SKIP() << "Requires the activated New Horizons preset";

	startGameWithWizard();
	auto * hero = attackerSideHero;
	ASSERT_NE(hero, nullptr);
	for(const auto * id : {"new-horizons:offense", "new-horizons:archery", "new-horizons:armorer",
		"new-horizons:spellcraft"})
	{
		const auto decoded = SecondarySkill::decode(id);
		ASSERT_GE(decoded, 0) << id;
		hero->setSecSkillLevel(SecondarySkill(decoded), MasteryLevel::NONE, ChangeValueMode::ABSOLUTE);
	}
	const auto wisdom = wisdomSkill();
	ASSERT_NE(wisdom, SecondarySkill::NONE);
	hero->setSecSkillLevel(wisdom, MasteryLevel::BASIC, ChangeValueMode::ABSOLUTE);
	ASSERT_TRUE(chooseBasicWisdomPerk(hero));
	gameHandler->levelUpHero(hero, wisdom, false);
	ASSERT_TRUE(hero->getPrimaryGrowthView());
	EXPECT_EQ(growthChance(*hero->getPrimaryGrowthView(), wisdom), 100);
	ASSERT_TRUE(chooseArcaneInsight(hero));
	ASSERT_TRUE(hero->getPrimaryGrowthView());
	EXPECT_EQ(growthChance(*hero->getPrimaryGrowthView(), wisdom), 100)
		<< "Arcane Insight leaves the configured 100% growth chance unchanged";
	ASSERT_EQ(hero->getPrimaryGrowthView()->extraGrowth.size(), 1u);
	auto expected = hero->getPrimaryGrowthView()->profile.growth;
	++expected[PrimarySkill(PrimarySkill::KNOWLEDGE).getNum()];
	EXPECT_EQ(gameHandler->randomizer->rollPrimarySkillsForLevelup(hero), expected)
		<< "the authoritative helper must treat a capped 100% Wisdom roll as guaranteed Knowledge";
}

TEST_F(NewHorizonsInstalledSkillGrowthTest, SageCurrentWorldRoundtripPreservesBaseKnowledgeAndAddsEffectiveFiftyOnce)
{
	startGameWithWizard();
	auto * hero = attackerSideHero;
	const auto wisdom = wisdomSkill();
	hero->setSecSkillLevel(wisdom, MasteryLevel::BASIC, ChangeValueMode::ABSOLUTE);
	ASSERT_TRUE(chooseBasicWisdomPerk(hero));
	gameHandler->levelUpHero(hero, wisdom, false);
	ASSERT_TRUE(chooseArcaneInsight(hero));
	gameHandler->levelUpHero(hero, wisdom, false);
	const auto before = hero->getPrimaryGrowthView();
	ASSERT_TRUE(before);
	ASSERT_TRUE(chooseOfferedPerk(hero, [](const auto & candidate)
		{ return candidate.selection.perkId == "new-horizons:wisdom.sage"; }));
	const auto current = hero->getPrimaryGrowthView();
	ASSERT_TRUE(current);
	EXPECT_EQ(current->base, before->base);
	EXPECT_EQ(current->modified[PrimarySkill::KNOWLEDGE], before->modified[PrimarySkill::KNOWLEDGE] + 50);
	const auto saved = gameState()->saveToMemory();
	auto restored = std::make_shared<CGameState>();
	restored->preInit(LIBRARY);
	restored->loadFromMemory(saved);
	auto * loaded = restored->getHero(hero->id);
	ASSERT_NE(loaded, nullptr);
	EXPECT_EQ(loaded->getPrimaryGrowthView()->base, before->base);
	EXPECT_EQ(loaded->getPrimSkillLevel(PrimarySkill::KNOWLEDGE), current->modified[PrimarySkill::KNOWLEDGE]);
	EXPECT_EQ(loaded->getPrimSkillLevel(PrimarySkill::KNOWLEDGE), current->modified[PrimarySkill::KNOWLEDGE]);
	loaded->setSecSkillLevel(wisdom, MasteryLevel::ADVANCED, ChangeValueMode::ABSOLUTE);
	EXPECT_EQ(loaded->getPrimaryGrowthView()->base, before->base);
	EXPECT_EQ(loaded->getPrimSkillLevel(PrimarySkill::KNOWLEDGE), before->modified[PrimarySkill::KNOWLEDGE]);
}

class NewHorizonsVersionTwoHeroGrowthTest : public NewHorizonsHeroGrowthTest
{
protected:
	JsonNode versionTwoKnightRules() const
	{
		auto rules = testHeroRules();
		auto & profile = rules["classProfiles"]["core:knight"];
		profile["progressionVersion"].Integer() = newHorizonsHeroes::PRIMARY_PROFILE_VERSION_STARTING_AND_GROWTH;
		profile["starting"].Vector().clear();
		for(int value : {30, 45, 10, 15})
			profile["starting"].Vector().emplace_back(value);
		profile["growth"].Vector().clear();
		for(int value : {6, 7, 2, 3})
			profile["growth"].Vector().emplace_back(value);
		return rules;
	}

	void mapLoaded(CMap * map) override
	{
		NewHorizonsHeroGrowthTest::mapLoaded(map);
		map->overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS, versionTwoKnightRules());
	}

	void startMixedClassGame()
	{
		const CreatureID token(0);
		TinyH3M::TinyH3MBuilder builder(EMapFormat::SOD);
		builder.size(36, false).playerActive(PlayerColor(0)).playerActive(PlayerColor(1))
			.hero({5, 5, 0}, HeroTypeID(HeroTypeID::decode("core:orrin")), PlayerColor(0)).heroGarrison({{token, 1}})
			.hero({7, 7, 0}, HeroTypeID(HeroTypeID::decode("core:adela")), PlayerColor(1)).heroGarrison({{token, 1}});
		startWithMap(std::move(builder));

		server.gameState = gameState();
		gameHandler = std::make_shared<CGameHandler>(server, gameState());
		gameHandler->randomizer->setSeed(seed);
		attackerSideHero = findHeroByOwner(PlayerColor(0));
		defenderSideHero = findHeroByOwner(PlayerColor(1));
	}
};

class NewHorizonsCanonicalClassGrowthTest : public GrowthCommandFixture, public ::testing::WithParamInterface<int>
{
public:
	NewHorizonsCanonicalClassGrowthTest() { useRevisedOrders = true; }
protected:
	void finishProgressionQueries()
	{
		int answered = 0;
		const PlayerColor owner(0);
		while(const auto top = gameHandler->queries->topQuery(owner))
		{
			ASSERT_LT(answered++, 2000);
			if(const auto query = std::dynamic_pointer_cast<CHeroLevelUpDialogQuery>(top))
			{
				const auto * hero = gameState()->getHero(query->hlu.heroId);
				ASSERT_NE(hero, nullptr);
				const auto legal = newHorizonsHeroes::legalFourOfferReplies(query->hlu.fourOffers,
					hero->getPerkState(), newHorizonsHeroes::fourOfferCandidates(*gameState(), *hero));
				int32_t reply = 0;
				if(!legal.empty())
				{
					// This fixture measures a fixed authored XP level. Prodigy is
					// separately tested and intentionally grants three extra levels.
					const auto ordinary = std::find_if(legal.begin(), legal.end(), [&](int32_t candidate)
					{
						const auto choice = newHorizonsHeroes::fourOfferSelection(query->hlu.fourOffers,
							hero->getPerkState(), candidate);
						return choice && (!choice->perk
							|| choice->perk->selection.perkId != "new-horizons:learning.prodigy");
					});
					ASSERT_NE(ordinary, legal.end());
					reply = *ordinary;
				}
				ASSERT_TRUE(gameHandler->queryReply(query->queryID, reply, owner));
			}
			else
			{
				const auto masteryQuery = std::dynamic_pointer_cast<CHeroMasteryDialogQuery>(top);
				ASSERT_NE(masteryQuery, nullptr);
				const auto * hero = gameState()->getHero(masteryQuery->heroId);
				ASSERT_NE(hero, nullptr);
				ASSERT_TRUE(hero->getMasteryState().pending);
				ASSERT_TRUE(gameHandler->heroMasteryReply(masteryQuery->queryID, hero->id,
					hero->getMasteryState().pending->sequence, 0, owner));
			}
		}
	}
};

TEST_P(NewHorizonsCanonicalClassGrowthTest, InstalledProfilesInitializeAllClassesAndSurviveReload)
{
	if(!newHorizonsHeroes::usesRules(LIBRARY->engineSettings()->getValue(EGameSettings::HEROES_NEW_HORIZONS)))
		GTEST_SKIP() << "Requires the activated New Horizons preset";
	const JsonNode canonical(JsonPath::builtin("config/newHorizonsHeroes"));
	const auto expectedManaLimit = [](const CGHeroInstance * hero)
	{
		const auto knowledge = hero->getPrimSkillLevel(PrimarySkill::KNOWLEDGE);
		const int percent = hero->hasActivePerk("new-horizons:wisdom", "new-horizons:wisdom.intelligence") ? 130 : 100;
		return knowledge * percent / 100;
	};
	std::array<int, GameConstants::PRIMARY_SKILLS> maximumSkillBonusPerLevel{};
	for(const auto & opportunity : canonical["extraGrowth"].Vector())
		++maximumSkillBonusPerLevel[opportunity["primary"].Integer()];
	ASSERT_EQ(canonical["classProfiles"].Struct().size(), 18u);
	TinyH3M::TinyH3MBuilder builder(EMapFormat::SOD);
	builder.size(36, false).playerActive(PlayerColor(0));
	size_t index = 0;
	for(const auto & [classKey, profile] : canonical["classProfiles"].Struct())
	{
		SCOPED_TRACE(classKey);
		const auto found = std::find_if(LIBRARY->heroh->objects.begin(), LIBRARY->heroh->objects.end(),
			[&](const auto & hero)
			{
				return hero && hero->heroClass->getJsonKey() == classKey
					&& (classKey != "core:wizard" || hero->getJsonKey() == "core:solmyr");
			});
		ASSERT_NE(found, LIBRARY->heroh->objects.end());
		builder.hero({5 + static_cast<int>(index % 6) * 4, 5 + static_cast<int>(index / 6) * 5, 0},
			HeroTypeID((*found)->getIndex()), PlayerColor(0))
			.heroExperience(LIBRARY->heroh->reqExp(GetParam()))
			.heroGarrison({{CreatureID(0), 1}});
		++index;
	}
	// No hero-rule override or authored primary ratings: exercise installed data.
	startWithMap(std::move(builder));
	ASSERT_EQ(gameState()->getHeroDevelopmentRules(), canonical);
	ASSERT_EQ(map()->getHeroesOnMap().size(), 18u);
	server.gameState = gameState();
	gameHandler = std::make_shared<CGameHandler>(server, gameState());
	gameHandler->randomizer->setSeed(seed);
	gameHandler->onAdvInterfaceReady(PlayerColor(0));
	for(const auto heroId : map()->getHeroesOnMap())
	{
		gameHandler->levelUpHero(gameState()->getHero(heroId));
		ASSERT_NO_FATAL_FAILURE(finishProgressionQueries());
	}
	std::set<std::string> seen;
	for(const auto heroId : map()->getHeroesOnMap())
	{
		const auto * hero = gameState()->getHero(heroId);
		ASSERT_NE(hero, nullptr);
		const auto classKey = hero->getHeroClass()->getJsonKey();
		SCOPED_TRACE(classKey);
		ASSERT_TRUE(seen.insert(classKey).second);
		const auto expected = newHorizonsHeroes::parsePrimaryProfile(canonical["classProfiles"][classKey]);
		const auto view = hero->getPrimaryGrowthView();
		ASSERT_TRUE(view);
		EXPECT_EQ(hero->level, GetParam());
		EXPECT_EQ(view->profile.progressionVersion, newHorizonsHeroes::PRIMARY_PROFILE_VERSION_TWENTY_POINT);
		EXPECT_EQ(view->profile.starting, expected.starting);
		EXPECT_EQ(view->profile.growth, expected.growth);
		const auto expectedBase = expected.baseAtLevel(GetParam());
		for(int attribute = 0; attribute < GameConstants::PRIMARY_SKILLS; ++attribute)
		{
			const auto maximumAccumulatedSkillBonus = maximumSkillBonusPerLevel[attribute] * (GetParam() - 1);
			EXPECT_GE(view->base[attribute], expectedBase[attribute]);
			EXPECT_LE(view->base[attribute], expectedBase[attribute] + maximumAccumulatedSkillBonus);
			if(GetParam() > 1)
			{
				EXPECT_GE(view->lastGains[attribute], expected.growth[attribute]);
				EXPECT_LE(view->lastGains[attribute], expected.growth[attribute] + maximumSkillBonusPerLevel[attribute]);
			}
		}
		EXPECT_EQ(hero->manaLimit(), expectedManaLimit(hero));
		if(classKey == "core:wizard")
		{
			EXPECT_EQ(hero->getHeroType()->getJsonKey(), "core:solmyr");
		}
	}

	if(GetParam() == 1)
	{
		for(const auto heroId : map()->getHeroesOnMap())
		{
			auto * hero = gameState()->getHero(heroId);
			SCOPED_TRACE(hero->getHeroClass()->getJsonKey());
			const auto before = *hero->getPrimaryGrowthView();
			const auto manaBefore = hero->getManaAvailable();
			std::array<int, GameConstants::PRIMARY_SKILLS> maximumSkillBonus{};
			for(const auto & opportunity : before.extraGrowth)
				++maximumSkillBonus[opportunity.attribute.getNum()];
			hero->setExperience(LIBRARY->heroh->reqExp(2), ChangeValueMode::ABSOLUTE);
			gameHandler->levelUpHero(hero);
			ASSERT_EQ(hero->level, 2);
			ASSERT_TRUE(hero->getPrimaryGrowthView());
			const auto after = *hero->getPrimaryGrowthView();
			for(int attribute = 0; attribute < GameConstants::PRIMARY_SKILLS; ++attribute)
			{
				EXPECT_GE(after.lastGains[attribute], before.profile.growth[attribute]);
				EXPECT_LE(after.lastGains[attribute], before.profile.growth[attribute] + maximumSkillBonus[attribute]);
				EXPECT_EQ(after.base[attribute] - before.base[attribute], after.lastGains[attribute]);
			}
			EXPECT_EQ(hero->getManaAvailable(), manaBefore);
			EXPECT_EQ(hero->manaLimit(), expectedManaLimit(hero));
			ASSERT_NO_FATAL_FAILURE(finishProgressionQueries());
		}
	}

	CMemorySerializer memory;
	memory.oser & *gameState();
	CGameState restored;
	memory.iser.cb = &restored;
	memory.iser.loadingGamestate = true;
	memory.iser & restored;
	EXPECT_EQ(restored.getHeroDevelopmentRules(), canonical);
	for(const auto heroId : map()->getHeroesOnMap())
	{
		const auto * hero = gameState()->getHero(heroId);
		ASSERT_NE(hero, nullptr);
		const auto * loaded = restored.getHero(hero->id);
		ASSERT_NE(loaded, nullptr);
		ASSERT_TRUE(loaded->getPrimaryGrowthView());
		EXPECT_EQ(loaded->getPrimaryGrowthRules(), hero->getPrimaryGrowthRules());
		EXPECT_EQ(loaded->getPrimaryGrowthView()->base, hero->getPrimaryGrowthView()->base);
		EXPECT_EQ(loaded->manaLimit(), hero->manaLimit());
	}
}

INSTANTIATE_TEST_SUITE_P(AuthoredLevels, NewHorizonsCanonicalClassGrowthTest, ::testing::Values(1, 2, 20));

class LegacySpellCostTest : public GrowthCommandFixture
{
protected:
	void mapLoaded(CMap * map) override
	{
		GrowthCommandFixture::mapLoaded(map);
		map->overrideGameSetting(EGameSettings::MAGIC_NEW_HORIZONS, JsonNode());
		map->overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS, testHeroRules());
		captureLegacyPerkOfferPolicy(*map);
	}
};

class NewHorizonsCapabilityStateTest : public NewHorizonsHeroGrowthTest
{
protected:
	bool capabilitiesEnabled = true;
	JsonNode capabilityWorldRules() const
	{
		JsonNode result;
		result["schemaVersion"].Integer() = 1;
		result["rulesetVersion"].Integer() = 1;
		const auto primary = testHeroRules();
		for(const auto & [key, ignored] : primary["classProfiles"].Struct())
		{
			result["classProfiles"][key]["base"].Integer() = 2000;
			result["classProfiles"][key]["perLevel"].Integer() = 200;
		}
		for(int value : {0, 10, 20, 30})
			result["leadership"]["skillBonusPercent"].Vector().emplace_back(value);
		result["leadership"]["minimumMovementPercent"].Integer() = 50;
		for(int value : {1, 2, 3, 4})
			result["siege"]["ballistaDamageMultiplier"].Vector().emplace_back(value);
		// This is a complete legacy world snapshot, not a partial patch over the
		// installed v3 capability rules. Replace the authored context as a whole.
		result.setOverrideFlag(true);
		return result;
	}
	void mapLoaded(CMap * map) override
	{
		NewHorizonsHeroGrowthTest::mapLoaded(map);
		map->overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS_CAPABILITIES,
			capabilitiesEnabled ? capabilityWorldRules() : JsonNode());
	}
};

class NewHorizonsHistoricalGrowthSnapshotTest : public NewHorizonsCapabilityStateTest
{
protected:
	void mapLoaded(CMap * loaded) override
	{
		NewHorizonsCapabilityStateTest::mapLoaded(loaded);
		// This save version includes primary ratings and the original
		// non-targeted command rules, but predates targeted commands and perks.
		JsonNode combat(JsonPath::builtin("config/newHorizonsCombatV2"));
		auto rules = combat["combat"]["heroCommands"];
		rules["rulesetVersion"].Integer() = heroCommands::RULESET_VERSION;
		rules["commandResourcePolicyVersion"].Integer() = 1;
		rules["commands"].Struct().erase("focusFire");
		rules.setOverrideFlag(true);
		loaded->overrideGameSetting(EGameSettings::COMBAT_HERO_COMMANDS, rules);
		loaded->overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS_PERKS, JsonNode());
		// Keep the whole pre-capability checkpoint context, not installed later
		// magic clauses, mastery policies or creature-category snapshots.
		loaded->overrideGameSetting(EGameSettings::MAGIC_NEW_HORIZONS, JsonNode());
		loaded->overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS_MASTERIES, JsonNode());
		loaded->overrideGameSetting(EGameSettings::CREATURES_NEW_HORIZONS_CATEGORIES, JsonNode());
		// The growth checkpoint also predates final Luck and reduced Morale damage.
		// Installed modern scalar defaults must not enter this historical writer.
		loaded->overrideGameSetting(EGameSettings::COMBAT_NEW_HORIZONS_FINAL_LUCK, JsonNode(false));
		loaded->overrideGameSetting(EGameSettings::COMBAT_MORALE_EXTRA_DAMAGE_PERCENT, JsonNode(100));
		// The historical world save predates the generated-artifact-pool policy.
		JsonNode emptyArtifactPool;
		emptyArtifactPool.Vector();
		loaded->overrideGameSetting(EGameSettings::ARTIFACTS_RANDOM_POOL_EXCLUSIONS, emptyArtifactPool);
	}
};

class NewHorizonsActual034SnapshotTest : public NewHorizonsHeroGrowthTest
{
protected:
	void mapLoaded(CMap * loaded) override
	{
		NewHorizonsHeroGrowthTest::mapLoaded(loaded);
		// The 0.34 save predates saved New Horizons perk state.
		loaded->overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS_PERKS, JsonNode());
		// The 0.34 world predates generated-artifact-pool exclusions.
		JsonNode emptyArtifactPool;
		emptyArtifactPool.Vector();
		loaded->overrideGameSetting(EGameSettings::ARTIFACTS_RANDOM_POOL_EXCLUSIONS, emptyArtifactPool);
	}
};

class NewHorizonsPerSlotLeadershipTest : public NewHorizonsCapabilityStateTest
{
protected:
	void mapLoaded(CMap * map) override
	{
		NewHorizonsCapabilityStateTest::mapLoaded(map);
		map->overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS_CAPABILITIES,
			JsonNode(JsonPath::builtin("config/newHorizonsCapabilities")));
	}
};

class NewHorizonsWarMachinesTest : public NewHorizonsPerSlotLeadershipTest
{
protected:
	void mapLoaded(CMap * map) override
	{
		NewHorizonsPerSlotLeadershipTest::mapLoaded(map);
		// Capture a genuine v3 capability context, excluding only v4-only policies.
		auto rules = historicalCapabilityRulesV4();
		rules["rulesetVersion"].Integer() = 3;
		for(const auto * key : {"skeletonTransformer", "warMachineShop"})
			rules.Struct().erase(key);
		rules["siege"]["siegeRating"].Vector().clear();
		rules["siege"]["directControlChance"].Vector().clear();
		for(int value : {0, 20, 40, 60})
			rules["siege"]["siegeRating"].Vector().emplace_back(value);
		for(int value : {0, 100, 100, 100})
			rules["siege"]["directControlChance"].Vector().emplace_back(value);
		for(const auto & [output, base, coefficientHalf] : {
			std::tuple{"ballistaDamage", 50, 4}, std::tuple{"catapultStructuralDamage", 100, 6},
			std::tuple{"firstAidHealing", 75, 6}, std::tuple{"defensiveTowerDamage", 60, 3}})
		{
			rules["siege"]["outputs"][output]["base"].Integer() = base;
			rules["siege"]["outputs"][output]["siegeCoefficientHalf"].Integer() = coefficientHalf;
		}
		// Replace instead of merging the omitted v4 fields back from installed defaults.
		rules.setOverrideFlag(true);
		ASSERT_NO_THROW(newHorizonsHeroes::validateCapabilityRules(rules, true));
		map->overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS_CAPABILITIES, rules);
		const auto & captured = map->getSettings().getValue(EGameSettings::HEROES_NEW_HORIZONS_CAPABILITIES);
		ASSERT_EQ(captured["rulesetVersion"].Integer(), 3);
		ASSERT_FALSE(captured.Struct().contains("skeletonTransformer"));
		ASSERT_FALSE(captured.Struct().contains("warMachineShop"));
	}

	void SetUp() override
	{
		NewHorizonsPerSlotLeadershipTest::SetUp();
		if(!vstd::contains(LIBRARY->modh->getActiveMods(), GameConstants::NEW_HORIZONS_MOD_SCOPE))
			GTEST_SKIP() << "Requires the New Horizons module";
	}

	SecondarySkill warMachines() const
	{
		const int decoded = SecondarySkill::decode("new-horizons:warMachines");
		EXPECT_GE(decoded, 0);
		return SecondarySkill(decoded);
	}
};

TEST_F(NewHorizonsWarMachinesTest, CanonicalRanksProvideExactSiegeOutputAndControl)
{
	prepareCommands();
	ASSERT_DOUBLE_EQ(LIBRARY->engineSettings()->getDouble(EGameSettings::COMBAT_ATTACK_POINT_DAMAGE_FACTOR), 0.05);
	// Pikemen are grass-native; Dirt preserves the intended intrinsic Defense 5.
	battle()->terrainType = TerrainId(ETerrainId::DIRT);
	battle()->nodeHasChanged();
	ASSERT_EQ(battle()->getTerrainType(), TerrainId(ETerrainId::DIRT));
	ASSERT_EQ(attackerSideHero->getCapabilityRules()["rulesetVersion"].Integer(), 3);
	ASSERT_EQ(SecondarySkill::encode(warMachines().getNum()), "new-horizons:warMachines");
	auto * ours = addStack(BattleSide::ATTACKER, CreatureID::BALLISTA, BattleHex(70), 1);
	auto * enemy = addStack(BattleSide::DEFENDER, creatureByName("core:pikeman"), BattleHex(77), 10000);
	const auto damage = [&]
	{
		return battle()->calculateDmgRange(BattleAttackInfo(ours, enemy, 0, true));
	};
	const auto * battleHero = battle()->battleGetOwnerHero(ours);
	ASSERT_EQ(battleHero, attackerSideHero);
	ASSERT_EQ(battleHero->getCapabilityRules()["rulesetVersion"].Integer(), 3);
	ASSERT_TRUE(ours->hasBonusOfType(BonusType::SIEGE_WEAPON));
	ASSERT_FALSE(ours->isOnNativeTerrain());
	ASSERT_FALSE(enemy->isOnNativeTerrain());

	attackerSideHero->setSecSkillLevel(SecondarySkill::ARTILLERY, MasteryLevel::EXPERT, ChangeValueMode::ABSOLUTE);
	attackerSideHero->setPrimarySkill(PrimarySkill::ATTACK, 0, ChangeValueMode::ABSOLUTE);
	for(const auto & [rank, siege, ballista, catapult, healing, tower, control] : {
		std::tuple{0, 0, 50, 100, 75, 60, 0}, std::tuple{1, 20, 90, 160, 135, 90, 100},
		std::tuple{2, 40, 130, 220, 195, 120, 100}, std::tuple{3, 60, 170, 280, 255, 150, 100}})
	{
		SCOPED_TRACE(rank);
		attackerSideHero->setSecSkillLevel(warMachines(), rank, ChangeValueMode::ABSOLUTE);
		// The Tent's healing and control follow Quartermaster (Supply) at the same rank.
		attackerSideHero->setSecSkillLevel(SecondarySkill(SecondarySkill::decode("new-horizons:quartermaster")),
			rank, ChangeValueMode::ABSOLUTE);
		ASSERT_EQ(ours->getAttack(true), 10);
		ASSERT_EQ(enemy->getDefense(true), 5);
		const auto capabilities = attackerSideHero->getSiegeCapabilities();
		ASSERT_TRUE(capabilities);
		EXPECT_EQ(capabilities->warMachinesRank, rank);
		EXPECT_EQ(capabilities->siegeRating, siege);
		EXPECT_EQ(capabilities->ballistaDamage, ballista);
		EXPECT_EQ(capabilities->catapultStructuralDamage, catapult);
		EXPECT_EQ(capabilities->firstAidHealing, healing);
		EXPECT_EQ(capabilities->defensiveTowerDamage, tower);
		EXPECT_EQ(capabilities->ballistaControlChance, control);
		EXPECT_EQ(capabilities->catapultControlChance, control);
		EXPECT_EQ(capabilities->firstAidControlChance, control);
		const auto currentDamage = damage();
		// This fixture's Ballista has a fixed +25% ordinary Attack advantage;
		// the canonical formula supplies its exact base before that combat rule.
		const int expectedAfterAttack = ballista * 125 / 100;
		EXPECT_EQ(currentDamage.damageBeforeDefense.min, expectedAfterAttack);
		EXPECT_EQ(currentDamage.damageBeforeDefense.max, expectedAfterAttack);
	}
}

TEST_F(NewHorizonsWarMachinesTest, CanonicalBallistaShotMatchesPreviewRange)
{
	startGame();
	attackerSideHero->setSecSkillLevel(warMachines(), MasteryLevel::ADVANCED, ChangeValueMode::ABSOLUTE);
	giveArtifact(attackerSideHero, ArtifactID::BALLISTA, ArtifactPosition::MACH1);
	startBattle();
	const auto machines = battle()->battleGetStacksIf([](const CStack * stack)
	{
		return stack->unitSide() == BattleSide::ATTACKER && stack->isBallista();
	});
	ASSERT_EQ(machines.size(), 1u);
	const auto * ballista = machines.front();
	const auto * target = addStack(BattleSide::DEFENDER, creatureByName("core:pikeman"), BattleHex(rightHex), 1000);
	ASSERT_NE(target, nullptr);
	ASSERT_TRUE(battle()->battleCanShoot(ballista, target->getPosition()));

	beginCombat();
	const auto firstRound = battle()->getRound();
	const auto maximumTurns = battle()->stacks.size() * 2;
	for(size_t turn = 0; turn < maximumTurns && battle()->battleActiveUnit() != ballista; ++turn)
	{
		ASSERT_EQ(battle()->getRound(), firstRound);
		const auto * active = battle()->battleActiveUnit();
		ASSERT_NE(active, nullptr);
		ASSERT_NE(active->unitId(), ballista->unitId());
		ASSERT_TRUE(gameHandler->battles->makePlayerBattleAction(BattleID(0),
			battle()->sideToPlayer(active->unitSide()), BattleAction::makeDefend(active)));
	}
	ASSERT_EQ(battle()->battleActiveUnit(), ballista);

	const auto preview = battle()->calculateDmgRange(BattleAttackInfo(ballista, target, 0, true)).damage;
	const auto healthBefore = target->getAvailableHealth();
	ASSERT_TRUE(gameHandler->battles->makePlayerBattleAction(BattleID(0),
		battle()->sideToPlayer(ballista->unitSide()), BattleAction::makeShotAttack(ballista, target)));
	const auto actual = healthBefore - target->getAvailableHealth();
	EXPECT_GE(actual, preview.min);
	EXPECT_LE(actual, preview.max);
}

TEST_F(NewHorizonsWarMachinesTest, SavedRankAndCapabilitySnapshotRoundTrip)
{
	startGame();
	ASSERT_EQ(attackerSideHero->getCapabilityRules()["rulesetVersion"].Integer(), 3);
	ASSERT_EQ(SecondarySkill::encode(warMachines().getNum()), "new-horizons:warMachines");
	attackerSideHero->setSecSkillLevel(warMachines(), MasteryLevel::ADVANCED, ChangeValueMode::ABSOLUTE);
	attackerSideHero->setSecSkillLevel(SecondarySkill(SecondarySkill::decode("new-horizons:quartermaster")),
		MasteryLevel::ADVANCED, ChangeValueMode::ABSOLUTE);
	CMemorySerializer memory;
	memory.oser & *gameState();
	CGameState restored;
	memory.iser.cb = &restored;
	memory.iser.loadingGamestate = true;
	memory.iser & restored;
	const auto * hero = restored.getHero(attackerSideHero->id);
	ASSERT_NE(hero, nullptr);
	const auto capabilities = hero->getSiegeCapabilities();
	ASSERT_TRUE(capabilities);
	EXPECT_EQ(capabilities->warMachinesRank, MasteryLevel::ADVANCED);
	EXPECT_EQ(capabilities->siegeRating, 40);
	EXPECT_EQ(capabilities->ballistaDamage, 130);
	EXPECT_EQ(capabilities->catapultStructuralDamage, 220);
	EXPECT_EQ(capabilities->firstAidHealing, 195);
	EXPECT_EQ(capabilities->defensiveTowerDamage, 120);
	EXPECT_EQ(hero->getCapabilityRules(), attackerSideHero->getCapabilityRules());
}

TEST_F(NewHorizonsWarMachinesTest, FirstAidPreviewUsesExactSupplyFormula)
{
	prepareCommands();
	auto * target = addStack(BattleSide::ATTACKER, creatureByName("core:azureDragon"), BattleHex(leftHex), 1);
	StacksInjured injury;
	injury.battleID = BattleID(0);
	auto & attacked = injury.stacks.emplace_back();
	attacked.stackAttacked = target->unitId();
	attacked.damageAmount = 500;
	target->prepareAttacked(attacked, gameHandler->getRandomGenerator());
	ASSERT_LT(attacked.killedAmount, target->getCount());
	gameHandler->sendAndApply(injury);
	ASSERT_TRUE(target->canBeHealed());

	for(const auto & [rank, expected] : {std::pair{0, 75}, std::pair{1, 135}, std::pair{2, 195}, std::pair{3, 255}})
	{
		SCOPED_TRACE(rank);
		attackerSideHero->setSecSkillLevel(SecondarySkill(SecondarySkill::decode("new-horizons:quartermaster")), rank, ChangeValueMode::ABSOLUTE);
		EXPECT_EQ(battle()->getFirstAidHealValue(attackerSideHero, target), expected);
	}
}

TEST_F(NewHorizonsWarMachinesTest, ExpertFirstAidActionHealsExactSupplyAmount)
{
	startGame();
	attackerSideHero->setSecSkillLevel(SecondarySkill(SecondarySkill::decode("new-horizons:quartermaster")), MasteryLevel::EXPERT, ChangeValueMode::ABSOLUTE);
	giveArtifact(attackerSideHero, ArtifactID::FIRST_AID_TENT, ArtifactPosition::MACH3);
	startBattle();
	const auto tents = battle()->battleGetStacksIf([](const CStack * stack)
	{
		return stack->unitSide() == BattleSide::ATTACKER && stack->isFirstAidTent();
	});
	ASSERT_EQ(tents.size(), 1u);
	const auto * tent = tents.front();
	const auto * target = addStack(BattleSide::ATTACKER, creatureByName("core:azureDragon"), BattleHex(leftHex), 1);
	StacksInjured injury;
	injury.battleID = BattleID(0);
	auto & attacked = injury.stacks.emplace_back();
	attacked.stackAttacked = target->unitId();
	attacked.damageAmount = 500;
	target->prepareAttacked(attacked, gameHandler->getRandomGenerator());
	gameHandler->sendAndApply(injury);
	ASSERT_TRUE(target->canBeHealed());
	const auto healthBefore = target->getAvailableHealth();

	beginCombat();
	const auto firstRound = battle()->getRound();
	for(size_t turn = 0; turn < battle()->stacks.size() * 2 && battle()->battleActiveUnit() != tent; ++turn)
	{
		ASSERT_EQ(battle()->getRound(), firstRound);
		const auto * active = battle()->battleActiveUnit();
		ASSERT_NE(active, nullptr);
		ASSERT_TRUE(gameHandler->battles->makePlayerBattleAction(BattleID(0), battle()->sideToPlayer(active->unitSide()), BattleAction::makeDefend(active)));
	}
	ASSERT_EQ(battle()->battleActiveUnit(), tent);
	ASSERT_TRUE(gameHandler->battles->makePlayerBattleAction(BattleID(0), battle()->sideToPlayer(tent->unitSide()), BattleAction::makeHeal(tent, target)));
	EXPECT_EQ(target->getAvailableHealth() - healthBefore, 255);
}

TEST_F(NewHorizonsWarMachinesTest, DefensiveTowerUsesDefendingHeroSiegeFormula)
{
	prepareCommands();
	auto * tower = addStack(BattleSide::DEFENDER, CreatureID::ARROW_TOWERS, BattleHex(rightHex), 1);
	auto * target = addStack(BattleSide::ATTACKER, creatureByName("core:pikeman"), BattleHex(leftHex), 1000);
	ASSERT_TRUE(tower->isTurret());
	ASSERT_EQ(battle()->battleGetOwnerHero(tower), defenderSideHero);
	for(const auto & [rank, expected] : {std::pair{0, 60}, std::pair{1, 90}, std::pair{2, 120}, std::pair{3, 150}})
	{
		SCOPED_TRACE(rank);
		defenderSideHero->setSecSkillLevel(warMachines(), rank, ChangeValueMode::ABSOLUTE);
		const auto result = battle()->calculateDmgRange(BattleAttackInfo(tower, target, 0, true));
		EXPECT_EQ(result.damageBeforeDefense.min, expected);
		EXPECT_EQ(result.damageBeforeDefense.max, expected);
	}
}

TEST_F(NewHorizonsWarMachinesTest, CanonicalCatapultPacketConsumesStructuralHP)
{
	startGame(true);
	const auto towns = gameState()->getPlayerState(PlayerColor(1))->getTowns();
	ASSERT_EQ(towns.size(), 1u);
	ASSERT_GT(towns.front()->fortificationsLevel().wallsHealth, 0);
	giveArtifact(attackerSideHero, ArtifactID::CATAPULT, ArtifactPosition::MACH4);
	startBattle(towns.front());

	ASSERT_TRUE(battle()->getWallStructuralHP(EWallPart::BOTTOM_WALL) == 300);
	ASSERT_TRUE(battle()->getWallStructuralHP(EWallPart::GATE) == 450);
	EXPECT_EQ(SiegeInfo::maximumStructuralHP(EWallPart::BOTTOM_TOWER), 350);
	if(battle()->getWallState(EWallPart::BOTTOM_TOWER) != EWallState::NONE)
		EXPECT_EQ(battle()->getWallStructuralHP(EWallPart::BOTTOM_TOWER), 350);
	EXPECT_EQ(battle()->getWallState(EWallPart::BOTTOM_WALL), EWallState::INTACT);

	CatapultAttack hit;
	hit.battleID = BattleID(0);
	hit.attackedPart = EWallPart::BOTTOM_WALL;
	hit.damageDealt = 1;
	hit.structuralDamage = 160; // Basic canonical output: 100 + 3 * 20.
	gameHandler->sendAndApply(hit);
	EXPECT_EQ(battle()->getWallStructuralHP(EWallPart::BOTTOM_WALL), 140);
	EXPECT_EQ(battle()->getWallState(EWallPart::BOTTOM_WALL), EWallState::DAMAGED);

	hit.structuralDamage = 160;
	gameHandler->sendAndApply(hit);
	EXPECT_EQ(battle()->getWallStructuralHP(EWallPart::BOTTOM_WALL), 0);
	EXPECT_EQ(battle()->getWallState(EWallPart::BOTTOM_WALL), EWallState::DESTROYED);
}

TEST_F(NewHorizonsWarMachinesTest, BasicRankRoutesBallistaTurnToThePlayer)
{
	startGame();
	// The canonical skill is authoritative even if stale legacy Artillery data is present.
	attackerSideHero->setSecSkillLevel(SecondarySkill::ARTILLERY, MasteryLevel::EXPERT, ChangeValueMode::ABSOLUTE);
	attackerSideHero->setSecSkillLevel(warMachines(), MasteryLevel::BASIC, ChangeValueMode::ABSOLUTE);
	giveArtifact(attackerSideHero, ArtifactID::BALLISTA, ArtifactPosition::MACH1);
	startBattle();

	const auto machines = battle()->battleGetStacksIf([](const CStack * stack)
	{
		return stack->unitSide() == BattleSide::ATTACKER && stack->isBallista();
	});
	ASSERT_EQ(machines.size(), 1u);
	const auto * ballista = machines.front();
	const auto * target = addStack(BattleSide::DEFENDER, creatureByName("core:pikeman"), BattleHex(rightHex), 1000);
	ASSERT_NE(target, nullptr);
	ASSERT_TRUE(battle()->battleCanShoot(ballista, target->getPosition()));

	const auto ballistaActivated = [&]
	{
		return std::any_of(server.stackActivations.begin(), server.stackActivations.end(), [&](const auto & activation)
		{
			return activation.battleID == BattleID(0) && activation.stack == ballista->unitId();
		});
	};

	beginCombat();
	const auto firstRound = battle()->getRound();
	const auto maximumTurns = battle()->stacks.size() * 2;
	for(size_t turn = 0; turn < maximumTurns && !ballistaActivated(); ++turn)
	{
		ASSERT_EQ(battle()->getRound(), firstRound);
		const auto * active = battle()->battleActiveUnit();
		ASSERT_NE(active, nullptr);
		ASSERT_NE(active->unitId(), ballista->unitId());
		ASSERT_TRUE(gameHandler->battles->makePlayerBattleAction(BattleID(0), battle()->sideToPlayer(active->unitSide()), BattleAction::makeDefend(active)));
	}
	ASSERT_TRUE(ballistaActivated());

	const auto activation = std::find_if(server.stackActivations.begin(), server.stackActivations.end(), [&](const auto & candidate)
	{
		return candidate.battleID == BattleID(0) && candidate.stack == ballista->unitId();
	});
	ASSERT_NE(activation, server.stackActivations.end());
	EXPECT_EQ(activation->reason, BattleUnitTurnReason::TURN_QUEUE);
	EXPECT_EQ(battle()->battleActiveUnit()->unitId(), ballista->unitId());
	EXPECT_TRUE(std::none_of(server.startedActions.begin(), server.startedActions.end(), [&](const auto & action)
	{
		return action.battleID == BattleID(0) && action.ba.isUnitAction() && action.ba.stackNumber == ballista->unitId();
	}));
}

TEST_F(NewHorizonsWarMachinesTest, RankZeroSuppressesStaleArtilleryManualControl)
{
	startGame();
	attackerSideHero->setSecSkillLevel(SecondarySkill::ARTILLERY, MasteryLevel::EXPERT, ChangeValueMode::ABSOLUTE);
	attackerSideHero->setSecSkillLevel(warMachines(), MasteryLevel::NONE, ChangeValueMode::ABSOLUTE);
	giveArtifact(attackerSideHero, ArtifactID::BALLISTA, ArtifactPosition::MACH1);
	startBattle();

	const auto machines = battle()->battleGetStacksIf([](const CStack * stack)
	{
		return stack->unitSide() == BattleSide::ATTACKER && stack->isBallista();
	});
	ASSERT_EQ(machines.size(), 1u);
	const auto * ballista = machines.front();
	addStack(BattleSide::DEFENDER, creatureByName("core:pikeman"), BattleHex(rightHex), 1000);

	const auto ballistaActivated = [&]
	{
		return std::any_of(server.stackActivations.begin(), server.stackActivations.end(), [&](const auto & activation)
		{
			return activation.battleID == BattleID(0) && activation.stack == ballista->unitId();
		});
	};
	beginCombat();
	const auto firstRound = battle()->getRound();
	for(size_t turn = 0; turn < battle()->stacks.size() * 2 && !ballistaActivated(); ++turn)
	{
		ASSERT_EQ(battle()->getRound(), firstRound);
		const auto * active = battle()->battleActiveUnit();
		ASSERT_NE(active, nullptr);
		ASSERT_NE(active->unitId(), ballista->unitId());
		ASSERT_TRUE(gameHandler->battles->makePlayerBattleAction(BattleID(0), battle()->sideToPlayer(active->unitSide()), BattleAction::makeDefend(active)));
	}
	ASSERT_TRUE(ballistaActivated());
	const auto activation = std::find_if(server.stackActivations.begin(), server.stackActivations.end(), [&](const auto & candidate)
	{
		return candidate.battleID == BattleID(0) && candidate.stack == ballista->unitId();
	});
	ASSERT_NE(activation, server.stackActivations.end());
	EXPECT_EQ(activation->reason, BattleUnitTurnReason::AUTOMATIC_ACTION);
	EXPECT_TRUE(std::any_of(server.startedActions.begin(), server.startedActions.end(), [&](const auto & action)
	{
		return action.battleID == BattleID(0) && action.ba.actionType == EActionType::SHOOT
			&& action.ba.stackNumber == ballista->unitId();
	}));
}

TEST_F(NewHorizonsPerSlotLeadershipTest, CurrentStackMutationsAllowLargeCountsAndRejectInvalidChangesAtomically)
{
	startGame();
	attackerSideHero->clearSlots();
	const auto pikeman = creatureByName("core:pikeman");
	const StackLocation slot(attackerSideHero->id, SlotID(0));
	EXPECT_FALSE(attackerSideHero->getLeadershipSlotCapacity(pikeman));
	ASSERT_TRUE(gameHandler->insertNewStack(slot, pikeman.toCreature(), 50000));
	ASSERT_TRUE(gameHandler->changeStackCount(slot, 1, ChangeValueMode::RELATIVE));
	EXPECT_EQ(attackerSideHero->getStackCount(SlotID(0)), 50001);
	EXPECT_FALSE(gameHandler->insertNewStack(slot, pikeman.toCreature(), 1));
	EXPECT_FALSE(gameHandler->changeStackCount(slot, -50002, ChangeValueMode::RELATIVE));
	EXPECT_EQ(attackerSideHero->getStackCount(SlotID(0)), 50001);
	ASSERT_TRUE(gameHandler->changeStackType(slot, creatureByName("core:angel").toCreature()));
	EXPECT_EQ(attackerSideHero->getCreature(SlotID(0)), creatureByName("core:angel").toCreature());
	EXPECT_EQ(attackerSideHero->getStackCount(SlotID(0)), 50001);
}

TEST_F(NewHorizonsPerSlotLeadershipTest, CurrentWholeArmyTransferConservesLargeCountsAndSourceRemainder)
{
	startGame();
	attackerSideHero->clearSlots();
	defenderSideHero->clearSlots();
	const auto pikeman = creatureByName("core:pikeman");
	const auto archer = creatureByName("core:archer");
	ASSERT_TRUE(defenderSideHero->setCreature(SlotID(0), pikeman, 50000));
	ASSERT_TRUE(defenderSideHero->setCreature(SlotID(1), archer, 1));
	gameHandler->moveArmy(defenderSideHero, attackerSideHero, true);
	EXPECT_EQ(attackerSideHero->getStackCount(SlotID(0)), 50000);
	EXPECT_EQ(defenderSideHero->getStackCount(SlotID(0)), 0);
	EXPECT_EQ(defenderSideHero->getStackCount(SlotID(1)), 1);
}

TEST_F(NewHorizonsPerSlotLeadershipTest, SeparateSlotsNeverShareOneLeadershipBudget)
{
	startGame();
	const CreatureID pikeman = creatureByName("core:pikeman");
	const CreatureID archer = creatureByName("core:archer");
	attackerSideHero->clearSlots();
	defenderSideHero->clearSlots();
	ASSERT_TRUE(attackerSideHero->setCreature(SlotID(0), pikeman, 8));
	ASSERT_TRUE(attackerSideHero->setCreature(SlotID(1), pikeman, 8));
	ASSERT_TRUE(defenderSideHero->setCreature(SlotID(0), pikeman, 2));
	ASSERT_TRUE(defenderSideHero->setCreature(SlotID(1), archer, 1));

	EXPECT_TRUE(gameHandler->moveStack(StackLocation(defenderSideHero->id, SlotID(0)),
		StackLocation(attackerSideHero->id, SlotID(0))));
	EXPECT_EQ(attackerSideHero->getStackCount(SlotID(0)), 10);
	EXPECT_EQ(attackerSideHero->getStackCount(SlotID(1)), 8);
}

TEST_F(NewHorizonsPerSlotLeadershipTest, CurrentDuplicateCreatureRewardMergesEveryGrantedStack)
{
	startGame();
	const CreatureID pikeman = creatureByName("core:pikeman");
	attackerSideHero->clearSlots();
	ASSERT_TRUE(attackerSideHero->setCreature(SlotID(0), pikeman, 2));
	CCreatureSet reward;
	ASSERT_TRUE(reward.setCreature(SlotID(0), pikeman, 8));
	ASSERT_TRUE(reward.setCreature(SlotID(1), pikeman, 8));

	gameHandler->giveCreatures(attackerSideHero, reward);
	EXPECT_EQ(attackerSideHero->getStackCount(SlotID(0)), 18);
	EXPECT_FALSE(attackerSideHero->hasStackAtSlot(SlotID(1)));
}

TEST_F(NewHorizonsCapabilityStateTest, InitializationCapturesIndependentWorldAndResolvedClass)
{
	startGame();
	const auto expectedCapabilityRules = capabilityWorldRules();
	ASSERT_TRUE(expectedCapabilityRules.getOverrideFlag());
	EXPECT_EQ(gameState()->getHeroCapabilityRules(), expectedCapabilityRules);
	const auto & resolved = attackerSideHero->getCapabilityRules();
	EXPECT_EQ(resolved["profile"]["base"].Integer(), 2000);
	EXPECT_EQ(resolved["profile"]["perLevel"].Integer(), 200);
	EXPECT_TRUE(resolved["classProfiles"].isNull());
	EXPECT_EQ(newHorizonsHeroes::capabilityLeadership(resolved, 4, 3, 0).capacity, 3380);
}

TEST_F(NewHorizonsCapabilityStateTest, CapabilityOnlyHeroDoesNotFabricatePrimaryGrowth)
{
	growthEnabled = false;
	startGame();
	attackerSideHero->setSecSkillLevel(SecondarySkill::LEADERSHIP, 0, ChangeValueMode::ABSOLUTE);
	EXPECT_FALSE(attackerSideHero->getPrimaryGrowthView());
	ASSERT_TRUE(attackerSideHero->getLeadershipCapacity());
	EXPECT_EQ(attackerSideHero->getLeadershipCapacity()->capacity, 2000);
	EXPECT_TRUE(attackerSideHero->getPrimaryGrowthRules().isNull());
	EXPECT_FALSE(attackerSideHero->getCapabilityRules().isNull());
}

TEST_F(NewHorizonsCapabilityStateTest, ArmyUsageDoesNotScaleSharedMovementOrDeleteTroops)
{
	startGame();
	attackerSideHero->setSecSkillLevel(SecondarySkill::LEADERSHIP, 0, ChangeValueMode::ABSOLUTE);
	attackerSideHero->clearSlots();
	ASSERT_TRUE(attackerSideHero->setCreature(SlotID(0), creatureByName("core:pikeman"), 2000));
	const auto normal = attackerSideHero->getTurnInfo(0);
	const int remaining = attackerSideHero->movementPointsRemaining();
	attackerSideHero->setStackCount(SlotID(0), 2500);
	const auto leadership = attackerSideHero->getLeadershipCapacity();
	ASSERT_TRUE(leadership);
	EXPECT_EQ(leadership->capacity, 2000);
	EXPECT_EQ(leadership->used, 2500);
	EXPECT_EQ(leadership->movementPercent, 80);
	for(int day : {0, 1})
	{
		const auto overloaded = attackerSideHero->getTurnInfo(day);
		EXPECT_EQ(overloaded->getMovePointsLimitLand(), normal->getMovePointsLimitLand());
		EXPECT_EQ(overloaded->getMovePointsLimitWater(), normal->getMovePointsLimitWater());
		EXPECT_EQ(overloaded->getMovePointsLimitAir(), normal->getMovePointsLimitAir());
	}
	EXPECT_EQ(attackerSideHero->getStackCount(SlotID(0)), 2500);
	EXPECT_EQ(attackerSideHero->movementPointsRemaining(), remaining);
	attackerSideHero->setStackCount(SlotID(0), 2000);
	ASSERT_TRUE(attackerSideHero->setCreature(SlotID(1), creatureByName("core:pikeman"), 500));
	EXPECT_EQ(attackerSideHero->getLeadershipCapacity()->used, 2500);
	EXPECT_EQ(attackerSideHero->getLeadershipCapacity()->movementPercent, 80);
	attackerSideHero->setSecSkillLevel(SecondarySkill::LEADERSHIP, 3, ChangeValueMode::ABSOLUTE);
	EXPECT_EQ(attackerSideHero->getLeadershipCapacity()->capacity, 2600);
	EXPECT_EQ(attackerSideHero->movementPointsLimit(), normal->getMovePointsLimitLand());
	EXPECT_EQ(attackerSideHero->movementPointsRemaining(), remaining);
}

TEST_F(NewHorizonsCapabilityStateTest, AdventureMovementIgnoresCreatureInitiative)
{
	startGame();
	attackerSideHero->clearSlots();
	ASSERT_TRUE(attackerSideHero->setCreature(SlotID(0), creatureByName("core:pikeman"), 1));
	const auto slowStack = attackerSideHero->getTurnInfo(0);
	const int slowInitiative = attackerSideHero->getLowestCreatureSpeed();
	ASSERT_TRUE(attackerSideHero->setCreature(SlotID(0), creatureByName("core:angel"), 1));
	const auto fastStack = attackerSideHero->getTurnInfo(0);
	const int fastInitiative = attackerSideHero->getLowestCreatureSpeed();

	EXPECT_NE(slowInitiative, fastInitiative);
	EXPECT_TRUE(slowStack->usesNewHorizonsMovement());
	EXPECT_EQ(slowStack->getMovePointsLimitLand(), 200);
	EXPECT_EQ(fastStack->getMovePointsLimitLand(), 200);
	EXPECT_EQ(slowStack->getMovePointsLimitWater(), fastStack->getMovePointsLimitWater());
}

TEST_F(NewHorizonsCapabilityStateTest, LegacyMovementRemainsSpeedDrivenWithoutCapabilityRules)
{
	capabilitiesEnabled = false;
	startGame();
	attackerSideHero->clearSlots();
	ASSERT_TRUE(attackerSideHero->setCreature(SlotID(0), creatureByName("core:pikeman"), 1));
	const auto slowStack = attackerSideHero->getTurnInfo(0);
	ASSERT_TRUE(attackerSideHero->setCreature(SlotID(0), creatureByName("core:angel"), 1));
	const auto fastStack = attackerSideHero->getTurnInfo(0);

	EXPECT_FALSE(slowStack->usesNewHorizonsMovement());
	EXPECT_NE(slowStack->getMovePointsLimitLand(), fastStack->getMovePointsLimitLand());
}

TEST_F(NewHorizonsCapabilityStateTest, LogisticsModifiesHeroMovementPercentNotArmySpeed)
{
	startGame();
	attackerSideHero->setSecSkillLevel(SecondarySkill::LOGISTICS, 1, ChangeValueMode::ABSOLUTE);
	const auto basic = attackerSideHero->getTurnInfo(0);
	attackerSideHero->setSecSkillLevel(SecondarySkill::LOGISTICS, 3, ChangeValueMode::ABSOLUTE);
	const auto expert = attackerSideHero->getTurnInfo(0);

	EXPECT_EQ(basic->getMovePointsLimitLand(), 220);
	EXPECT_EQ(expert->getMovePointsLimitLand(), 260);
	EXPECT_EQ(basic->getMovePointsLimitWater(), 220);
	EXPECT_EQ(expert->getMovePointsLimitWater(), 260);
}

TEST_F(NewHorizonsCapabilityStateTest, MovementModifiersKeepBonusListSourceBoundsAndDaySemantics)
{
	startGame();
	attackerSideHero->setSecSkillLevel(SecondarySkill::LOGISTICS, 0, ChangeValueMode::ABSOLUTE);
	const auto landSubtype = BonusSubtypeID(BonusCustomSubtype::heroMovementLand);

	// The source and target-type modifiers are part of BonusList's ordinary
	// value pipeline: 10% * (1 + 50% + 10%) = 16%, then apply base/additive
	// values before the final percentage-to-all stage.
	auto sourcePercent = std::make_shared<Bonus>(BonusDuration::PERMANENT, BonusType::MOVEMENT,
		BonusSource::OTHER, 10, BonusSourceID(), landSubtype, BonusValueType::PERCENT_TO_BASE);
	attackerSideHero->addNewBonus(sourcePercent);
	auto percentToSource = std::make_shared<Bonus>(BonusDuration::PERMANENT, BonusType::MOVEMENT,
		BonusSource::OTHER, 50, BonusSourceID(), landSubtype, BonusValueType::PERCENT_TO_SOURCE);
	attackerSideHero->addNewBonus(percentToSource);
	auto percentToTarget = std::make_shared<Bonus>(BonusDuration::PERMANENT, BonusType::MOVEMENT,
		BonusSource::HERO_COMMAND, 10, BonusSourceID(), landSubtype, BonusValueType::PERCENT_TO_TARGET_TYPE);
	percentToTarget->targetSourceType = BonusSource::OTHER;
	attackerSideHero->addNewBonus(percentToTarget);
	auto flat = std::make_shared<Bonus>(BonusDuration::PERMANENT, BonusType::MOVEMENT,
		BonusSource::HERO_BASE_SKILL, 3, BonusSourceID(), landSubtype, BonusValueType::ADDITIVE_VALUE);
	attackerSideHero->addNewBonus(flat);
	auto base = std::make_shared<Bonus>(BonusDuration::PERMANENT, BonusType::MOVEMENT,
		BonusSource::HERO_BASE_SKILL, 5, BonusSourceID(), landSubtype, BonusValueType::BASE_NUMBER);
	attackerSideHero->addNewBonus(base);
	auto percentToAll = std::make_shared<Bonus>(BonusDuration::PERMANENT, BonusType::MOVEMENT,
		BonusSource::HERO_BASE_SKILL, 10, BonusSourceID(), landSubtype, BonusValueType::PERCENT_TO_ALL);
	attackerSideHero->addNewBonus(percentToAll);

	// Independent bounds surround the additive percentage+flat result.  The
	// values use a source not affected by the modifiers above, so the expected
	// lower/upper bounds remain explicit and easy to audit.
	auto minimum = std::make_shared<Bonus>(BonusDuration::PERMANENT, BonusType::MOVEMENT,
		BonusSource::HERO_BASE_SKILL, 250, BonusSourceID(), landSubtype, BonusValueType::INDEPENDENT_MAX);
	attackerSideHero->addNewBonus(minimum);
	auto maximum = std::make_shared<Bonus>(BonusDuration::PERMANENT, BonusType::MOVEMENT,
		BonusSource::HERO_BASE_SKILL, 270, BonusSourceID(), landSubtype, BonusValueType::INDEPENDENT_MIN);
	attackerSideHero->addNewBonus(maximum);

	EXPECT_EQ(attackerSideHero->getTurnInfo(0)->getMovePointsLimitLand(), 264);

	// ONE_DAY is active for today's refresh but intentionally absent from a
	// projected next-day TurnInfo selected with Selector::days(1).
	auto todayOnly = std::make_shared<Bonus>(BonusDuration::ONE_DAY, BonusType::MOVEMENT,
		BonusSource::HERO_BASE_SKILL, 30, BonusSourceID(), landSubtype, BonusValueType::PERCENT_TO_BASE);
	attackerSideHero->addNewBonus(todayOnly);
	EXPECT_EQ(attackerSideHero->getTurnInfo(0)->getMovePointsLimitLand(), 270);
	EXPECT_EQ(attackerSideHero->getTurnInfo(1)->getMovePointsLimitLand(), 264);

	// Remove the independent bounds to expose the timed bonus directly:
	// today's pool is 332, while the next day retains the permanent 264 result.
	attackerSideHero->removeBonus(minimum);
	attackerSideHero->removeBonus(maximum);
	EXPECT_EQ(attackerSideHero->getTurnInfo(0)->getMovePointsLimitLand(), 332);
	EXPECT_EQ(attackerSideHero->getTurnInfo(1)->getMovePointsLimitLand(), 264);
}

TEST_F(NewHorizonsCapabilityStateTest, IndependentOnlyMovementBoundsUseBonusListFallback)
{
	startGame();
	attackerSideHero->setSecSkillLevel(SecondarySkill::LOGISTICS, 0, ChangeValueMode::ABSOLUTE);
	const auto landSubtype = BonusSubtypeID(BonusCustomSubtype::heroMovementLand);

	auto upperOnly = std::make_shared<Bonus>(BonusDuration::PERMANENT, BonusType::MOVEMENT,
		BonusSource::OTHER, 300, BonusSourceID(), landSubtype, BonusValueType::INDEPENDENT_MIN);
	attackerSideHero->addNewBonus(upperOnly);
	EXPECT_EQ(attackerSideHero->getTurnInfo(0)->getMovePointsLimitLand(), 300);
	attackerSideHero->removeBonus(upperOnly);

	auto lowerOnly = std::make_shared<Bonus>(BonusDuration::PERMANENT, BonusType::MOVEMENT,
		BonusSource::OTHER, 100, BonusSourceID(), landSubtype, BonusValueType::INDEPENDENT_MAX);
	attackerSideHero->addNewBonus(lowerOnly);
	EXPECT_EQ(attackerSideHero->getTurnInfo(0)->getMovePointsLimitLand(), 100);
}

TEST_F(NewHorizonsCapabilityStateTest, PathfinderUsesNativeMixedDesertRoadAndDiagonalCosts)
{
	startGame();
	attackerSideHero->clearSlots();

	const auto source = attackerSideHero->visitablePos();
	const auto orthogonal = source + int3(1, 0, 0);
	const auto diagonal = source + int3(1, 1, 0);
	const auto movementCost = [&](TerrainId sourceTerrain, TerrainId destinationTerrain,
		bool road, bool diagonalStep)
	{
		TerrainTile sourceTile;
		TerrainTile destinationTile;
		sourceTile.terrainType = sourceTerrain;
		destinationTile.terrainType = destinationTerrain;
		if(road)
		{
			sourceTile.roadType = RoadId::DIRT_ROAD;
			destinationTile.roadType = RoadId::DIRT_ROAD;
		}
		CPathfinderHelper helper(*gameState(), attackerSideHero, PathfinderOptions(*gameState()));
		return helper.getMovementCost(source, diagonalStep ? diagonal : orthogonal,
			sourceTerrain == ETerrainId::WATER ? EPathfindingLayer::SAIL : EPathfindingLayer::LAND,
			1000, false, &sourceTile, &destinationTile);
	};

	// Castle is native to grass through the hero faction.
	EXPECT_EQ(movementCost(ETerrainId::GRASS, ETerrainId::GRASS, false, false), 10);
	EXPECT_EQ(movementCost(ETerrainId::GRASS, ETerrainId::GRASS, true, false), 7);
	EXPECT_EQ(movementCost(ETerrainId::SAND, ETerrainId::SAND, false, false), 18);
	EXPECT_EQ(movementCost(ETerrainId::SAND, ETerrainId::SAND, true, false), 13);
	EXPECT_EQ(movementCost(ETerrainId::SAND, ETerrainId::SAND, true, true), 17);
	EXPECT_EQ(movementCost(ETerrainId::WATER, ETerrainId::WATER, false, false), 10);

	// CPathfinderHelper and the legacy executor convention use the source tile
	// for terrain/road cost.  Keep that convention explicit when a route
	// crosses a terrain boundary rather than silently switching to destination.
	EXPECT_EQ(movementCost(ETerrainId::SAND, ETerrainId::GRASS, false, false), 18);
	EXPECT_EQ(movementCost(ETerrainId::GRASS, ETerrainId::SAND, false, false), 10);

	// Fortress gnolls make the whole army native to swamp; adding a Castle
	// pikeman makes it mixed and restores the non-native multiplier.
	ASSERT_TRUE(attackerSideHero->setCreature(SlotID(0), creatureByName("core:gnoll"), 1));
	EXPECT_EQ(movementCost(ETerrainId::SWAMP, ETerrainId::SWAMP, false, false), 10);
	ASSERT_TRUE(attackerSideHero->setCreature(SlotID(1), creatureByName("core:pikeman"), 1));
	EXPECT_EQ(movementCost(ETerrainId::SWAMP, ETerrainId::SWAMP, false, false), 14);
}

TEST_F(NewHorizonsCapabilityStateTest, AuthoritativeNewDayRefreshUsesCapacityAndSkillWithoutLosingTroops)
{
	// Independent post-freeze native control, not a GUI journey or candidate change.
	startGame();
	attackerSideHero->setSecSkillLevel(SecondarySkill::LEADERSHIP, 0, ChangeValueMode::ABSOLUTE);
	attackerSideHero->setStackCount(SlotID(0), 4000);
	attackerSideHero->setMovementPoints(123);
	const auto day = gameState()->day;
	gameHandler->onNewTurn();
	EXPECT_EQ(gameState()->day, day + 1);
	EXPECT_EQ(attackerSideHero->movementPointsLimit(), 200);
	EXPECT_EQ(attackerSideHero->movementPointsRemaining(), 200);
	EXPECT_EQ(attackerSideHero->getStackCount(SlotID(0)), 4000);
	attackerSideHero->setSecSkillLevel(SecondarySkill::LEADERSHIP, 3, ChangeValueMode::ABSOLUTE);
	EXPECT_EQ(attackerSideHero->getLeadershipCapacity()->capacity, 2600);
	EXPECT_EQ(attackerSideHero->movementPointsRemaining(), 200);
	gameHandler->onNewTurn();
	EXPECT_EQ(gameState()->day, day + 2);
	EXPECT_EQ(attackerSideHero->movementPointsLimit(), 200);
	EXPECT_EQ(attackerSideHero->movementPointsRemaining(), 200);
	EXPECT_EQ(attackerSideHero->getStackCount(SlotID(0)), 4000);
}

TEST_F(NewHorizonsCapabilityStateTest, HypotheticalExchangeBudgetUsesProjectedArmyWithoutMutatingCarrier)
{
	startGame();
	attackerSideHero->setSecSkillLevel(SecondarySkill::LEADERSHIP, 0, ChangeValueMode::ABSOLUTE);
	attackerSideHero->clearSlots();
	defenderSideHero->clearSlots();
	ASSERT_TRUE(attackerSideHero->setCreature(SlotID(0), creatureByName("core:pikeman"), 100));
	ASSERT_TRUE(defenderSideHero->setCreature(SlotID(0), creatureByName("core:pikeman"), 4000));
	const int remaining = attackerSideHero->movementPointsRemaining();
	const auto actual = attackerSideHero->getTurnInfo(0);
	const auto projection = attackerSideHero->getTurnInfo(0, defenderSideHero);
	EXPECT_EQ(projection->getMovePointsLimitLand(), actual->getMovePointsLimitLand());
	EXPECT_EQ(attackerSideHero->getLeadershipCapacity(*defenderSideHero)->used, 4000);
	EXPECT_FALSE(actual->hasNoTerrainPenalty(ETerrainId::SWAMP));
	defenderSideHero->clearSlots();
	ASSERT_TRUE(defenderSideHero->setCreature(SlotID(0), creatureByName("core:gnoll"), 1));
	const auto projectedNative = attackerSideHero->getTurnInfo(0, defenderSideHero);
	EXPECT_TRUE(projectedNative->hasNoTerrainPenalty(ETerrainId::SWAMP));
	EXPECT_EQ(projectedNative->getMovePointsLimitLand(), actual->getMovePointsLimitLand());
	ASSERT_TRUE(defenderSideHero->setCreature(SlotID(1), creatureByName("core:pikeman"), 1));
	const auto projectedMixed = attackerSideHero->getTurnInfo(0, defenderSideHero);
	EXPECT_FALSE(projectedMixed->hasNoTerrainPenalty(ETerrainId::SWAMP));
	EXPECT_EQ(projectedMixed->getMovePointsLimitLand(), actual->getMovePointsLimitLand());
	defenderSideHero->clearSlots();
	ASSERT_TRUE(defenderSideHero->setCreature(SlotID(0), creatureByName("core:pikeman"), 4000));
	EXPECT_EQ(attackerSideHero->getLeadershipCapacity()->used, 100);
	EXPECT_EQ(attackerSideHero->getStackCount(SlotID(0)), 100);
	EXPECT_EQ(defenderSideHero->getStackCount(SlotID(0)), 4000);
	EXPECT_EQ(attackerSideHero->movementPointsRemaining(), remaining);
}

TEST_F(NewHorizonsCapabilityStateTest, RealSiegeDamageUsesArtilleryNotExpandedAttackOrHeroLevel)
{
	prepareCommands();
	auto * ours = addStack(BattleSide::ATTACKER, CreatureID::BALLISTA, BattleHex(70), 1);
	auto * enemy = addStack(BattleSide::DEFENDER, CreatureID::BALLISTA, BattleHex(77), 1);
	const auto damage = [&] { return battle()->calculateDmgRange(BattleAttackInfo(ours, enemy, 0, true)).damage; };
	attackerSideHero->setSecSkillLevel(SecondarySkill::ARTILLERY, 0, ChangeValueMode::ABSOLUTE);
	const auto untrained = damage();
	ASSERT_GT(untrained.min, 0);
	attackerSideHero->setPrimarySkill(PrimarySkill::ATTACK, 500, ChangeValueMode::ABSOLUTE);
	attackerSideHero->level = 20;
	EXPECT_EQ(damage().min, untrained.min);
	EXPECT_EQ(damage().max, untrained.max);
	attackerSideHero->setSecSkillLevel(SecondarySkill::ARTILLERY, 3, ChangeValueMode::ABSOLUTE);
	EXPECT_EQ(damage().min, untrained.min * 4);
	EXPECT_EQ(damage().max, untrained.max * 4);
}

TEST_F(NewHorizonsCapabilityStateTest, BattleAIBallistaExecutesValidatedShotWithScaledRange)
{
	startGame();
	attackerSideHero->setSecSkillLevel(SecondarySkill::ARTILLERY, 3, ChangeValueMode::ABSOLUTE);
	giveArtifact(attackerSideHero, ArtifactID::BALLISTA, ArtifactPosition::MACH1);
	defenderSideHero->setStackCount(SlotID(0), 1000);
	startBattle();
	const auto machines = battle()->battleGetStacksIf([](const CStack * stack)
	{
		return stack->unitSide() == BattleSide::ATTACKER && stack->isBallista();
	});
	ASSERT_EQ(machines.size(), 1u);
	const auto * ballista = machines.front();
	const auto targets = battle()->battleGetStacksIf([](const CStack * stack)
	{
		return stack->unitSide() == BattleSide::DEFENDER;
	});
	ASSERT_EQ(targets.size(), 1u);
	const auto * target = targets.front();
	ASSERT_TRUE(battle()->battleCanShoot(ballista, target->getPosition()));
	beginCombat();
	const auto firstRound = battle()->getRound();
	const auto maximumTurns = battle()->stacks.size() * 2;
	for(size_t turn = 0; turn < maximumTurns; ++turn)
	{
		const auto * active = battle()->battleActiveUnit();
		ASSERT_NE(active, nullptr);
		if(active->unitId() == ballista->unitId())
			break;
		ASSERT_EQ(battle()->getRound(), firstRound);
		ASSERT_TRUE(gameHandler->battles->makePlayerBattleAction(BattleID(0),
			battle()->sideToPlayer(active->unitSide()), BattleAction::makeDefend(active)));
	}
	ASSERT_NE(battle()->battleActiveUnit(), nullptr);
	ASSERT_EQ(battle()->battleActiveUnit()->unitId(), ballista->unitId());
	BattleAttackInfo estimate(ballista, target, 0, true);
	estimate.doubleDamage = true; // Expert Artillery's existing 100% doubled-shot chance.
	const auto range = battle()->calculateDmgRange(estimate).damage;
	ASSERT_GT(range.min, 0);
	ASSERT_EQ(ballista->getTotalAttacks(true), 1);
	ASSERT_EQ(attackerSideHero->valOfBonuses(BonusType::HERO_GRANTS_ATTACKS,
		BonusSubtypeID(CreatureID(CreatureID::BALLISTA))), 1);
	class CapabilityEnvironment final : public Environment
	{
		std::shared_ptr<CGameState> state;
	public:
		explicit CapabilityEnvironment(std::shared_ptr<CGameState> state) : state(std::move(state)) {}
		const Services * services() const override { return LIBRARY; }
		const BattleCb * battle(const BattleID & id) const override { return state->getBattle(id); }
		const GameCb * game() const override { return state.get(); }
	};
	auto callback = std::make_shared<CBattleCallback>(PlayerColor(0), nullptr);
	callback->onBattleStarted(battle());
	auto environment = std::make_shared<CapabilityEnvironment>(gameState());
	BattleEvaluator evaluator(environment, callback, ballista, PlayerColor(0), BattleID(0), BattleSide::ATTACKER, 1.0f, 2);
	const auto firstChoice = evaluator.selectStackAction(ballista);
	// The real evaluator chose WAIT in both recorded RED contexts. Exercise that
	// legal decision rather than forcing an immediate shot or changing AI policy.
	ASSERT_EQ(firstChoice.actionType, EActionType::WAIT);
	ASSERT_FALSE(ballista->waited());
	ASSERT_TRUE(gameHandler->battles->makePlayerBattleAction(BattleID(0), PlayerColor(0), firstChoice));
	for(size_t turn = 0; turn < maximumTurns; ++turn)
	{
		const auto * active = battle()->battleActiveUnit();
		ASSERT_NE(active, nullptr);
		ASSERT_EQ(battle()->getRound(), firstRound);
		if(active->unitId() == ballista->unitId())
			break;
		ASSERT_TRUE(gameHandler->battles->makePlayerBattleAction(BattleID(0),
			battle()->sideToPlayer(active->unitSide()), BattleAction::makeDefend(active)));
	}
	ASSERT_NE(battle()->battleActiveUnit(), nullptr);
	ASSERT_EQ(battle()->battleActiveUnit()->unitId(), ballista->unitId());
	ASSERT_TRUE(ballista->waited());
	BattleEvaluator waitedEvaluator(environment, callback, ballista, PlayerColor(0), BattleID(0), BattleSide::ATTACKER, 1.0f, 2);
	const auto chosen = waitedEvaluator.selectStackAction(ballista);
	ASSERT_EQ(chosen.actionType, EActionType::SHOOT);
	const auto before = target->getAvailableHealth();
	ASSERT_TRUE(gameHandler->battles->makePlayerBattleAction(BattleID(0), PlayerColor(0), chosen));
	const auto lost = before - target->getAvailableHealth();
	EXPECT_GE(lost, range.min * 2);
	EXPECT_LE(lost, range.max * 2);
	EXPECT_TRUE(target->alive());
	EXPECT_EQ(attackerSideHero->getLeadershipCapacity()->used, 1); // Artifact machine is not a roster creature.
}

TEST_F(NewHorizonsCapabilityStateTest, SiegeViewReportsActualSkillRanksAndManualControl)
{
	prepareCommands();
	const auto untrained = attackerSideHero->getSiegeCapabilities();
	ASSERT_TRUE(untrained);
	EXPECT_EQ(untrained->artilleryRank, 0);
	EXPECT_EQ(untrained->ballistaDamageMultiplier, 1);
	EXPECT_EQ(untrained->ballistaControlChance, 0);
	attackerSideHero->setSecSkillLevel(SecondarySkill::ARTILLERY, 3, ChangeValueMode::ABSOLUTE);
	const auto trained = attackerSideHero->getSiegeCapabilities();
	ASSERT_TRUE(trained);
	EXPECT_EQ(trained->artilleryRank, 3);
	EXPECT_EQ(trained->ballistaDamageMultiplier, 4);
	EXPECT_EQ(trained->ballistaControlChance, 100);
	EXPECT_EQ(trained->ballisticsRank, 0);
	EXPECT_EQ(trained->firstAidRank, 0);
	EXPECT_EQ(trained->catapultControlChance, 0);
	EXPECT_EQ(trained->firstAidControlChance, 0);
}

TEST_F(NewHorizonsCapabilityStateTest, LegacySiegeRetainsAttackBasedDamage)
{
	capabilitiesEnabled = false;
	growthEnabled = false;
	prepareCommands();
	auto * ours = addStack(BattleSide::ATTACKER, CreatureID::BALLISTA, BattleHex(70), 1);
	auto * enemy = addStack(BattleSide::DEFENDER, CreatureID::BALLISTA, BattleHex(77), 1);
	const auto damage = [&] { return battle()->calculateDmgRange(BattleAttackInfo(ours, enemy, 0, true)).damage.min; };
	const auto before = damage();
	attackerSideHero->setPrimarySkill(PrimarySkill::ATTACK, 9, ChangeValueMode::ABSOLUTE);
	EXPECT_GT(damage(), before);
	EXPECT_FALSE(attackerSideHero->getLeadershipCapacity());
}

TEST_F(NewHorizonsCapabilityStateTest, FullWorldRoundtripKeepsBothIndependentIdentities)
{
	startGame();
	CMemorySerializer memory;
	memory.oser & *gameState();
	CGameState restored;
	memory.iser.cb = &restored;
	memory.iser.loadingGamestate = true;
	memory.iser & restored;
	const auto * hero = restored.getHero(attackerSideHero->id);
	ASSERT_NE(hero, nullptr);
	EXPECT_EQ(hero->getCapabilityRules(), attackerSideHero->getCapabilityRules());
	EXPECT_EQ(hero->getPrimaryGrowthRules(), attackerSideHero->getPrimaryGrowthRules());
	EXPECT_EQ(restored.getHeroCapabilityRules(), gameState()->getHeroCapabilityRules());
}

TEST_F(NewHorizonsHistoricalGrowthSnapshotTest, HistoricalGrowthCaptureRejectsOldWriterAndRoundTripsWithoutCapabilities)
{
	capabilitiesEnabled = false;
	startGame();
	CMemorySerializer memory;
	memory.oser.version = ESerializationVersion::NEW_HORIZONS_HERO_GROWTH;
	EXPECT_THROW(memory.oser & *gameState(), std::runtime_error);
	EXPECT_TRUE(memory.extractBuffer().empty());
	CMemorySerializer supported;
	supported.oser & *gameState();
	CGameState restored;
	supported.iser.cb = &restored;
	supported.iser.loadingGamestate = true;
	supported.iser & restored;
	const auto * hero = restored.getHero(attackerSideHero->id);
	ASSERT_NE(hero, nullptr);
	ASSERT_TRUE(hero->getPrimaryGrowthView());
	EXPECT_EQ(hero->getPrimaryGrowthRules(), attackerSideHero->getPrimaryGrowthRules());
	EXPECT_EQ(hero->getPrimaryGrowthView()->base, attackerSideHero->getPrimaryGrowthView()->base);
	EXPECT_TRUE(hero->getCapabilityRules().isNull());
	EXPECT_TRUE(restored.getHeroCapabilityRules().isNull());
	EXPECT_FALSE(hero->getLeadershipCapacity());
	EXPECT_FALSE(hero->getSiegeCapabilities());
}

TEST_F(NewHorizonsCapabilityStateTest, OldCrossoverRemainsWithoutCapabilitiesEvenWhenReinitialized)
{
	startGame();
	CampaignState campaign;
	auto node = campaign.crossoverSerialize(attackerSideHero);
	const auto current = campaign.crossoverDeserialize(node, map());
	EXPECT_EQ(current->getCapabilityRules(), attackerSideHero->getCapabilityRules());
	node.Struct().erase("capabilityRules");
	const auto legacy = campaign.crossoverDeserialize(node, map());
	legacy->initHero(*gameHandler->randomizer);
	EXPECT_TRUE(legacy->getPrimaryGrowthView());
	EXPECT_TRUE(legacy->getCapabilityRules().isNull());
}

TEST_F(NewHorizonsHeroGrowthTest, RealInitializationCapturesProfileAndKnowledgeMana)
{
	TinyH3M::TinyH3MBuilder builder(EMapFormat::SOD);
	builder.size(36, false).playerActive(PlayerColor(0))
		.hero({5, 5, 0}, HeroTypeID(0), PlayerColor(0)).heroExperience(0)
		.heroGarrison({{CreatureID(0), 10}});
	startWithMap(std::move(builder));
	const auto * hero = findHeroByOwner(PlayerColor(0));
	ASSERT_NE(hero, nullptr);
	const auto view = hero->getPrimaryGrowthView();
	ASSERT_TRUE(view.has_value());
	EXPECT_EQ(view->profile.starting, (std::array<int, 4>{15, 20, 5, 10}));
	EXPECT_EQ(view->base, (std::array<int, 4>{20, 20, 5, 5}));
	EXPECT_EQ(view->modified, view->base);
	EXPECT_EQ(view->profile.growth, (std::array<int, 4>{4, 4, 1, 1}));
	EXPECT_EQ(hero->manaLimit(), 5);
	EXPECT_EQ(hero->getManaAvailable(), 5);
	const auto & savedRules = gameState()->getHeroDevelopmentRules();
	EXPECT_EQ(savedRules["schemaVersion"].Integer(), 1);
	EXPECT_EQ(savedRules["rulesetVersion"].Integer(), 1);
	EXPECT_EQ(savedRules["powerDivisor"].Integer(), 10);
	const auto & savedProfile = savedRules["classProfiles"][hero->getHeroClass()->getJsonKey()];
	EXPECT_EQ(savedProfile["starting"].convertTo<std::vector<int>>(), (std::vector<int>{15, 20, 5, 10}));
	EXPECT_EQ(savedProfile["growth"].convertTo<std::vector<int>>(), (std::vector<int>{4, 4, 1, 1}));
	ASSERT_EQ(savedRules["extraGrowth"].Vector().size(), 2u);
	for(const auto & extra : savedRules["extraGrowth"].Vector())
		EXPECT_EQ(extra["chances"].convertTo<std::vector<int>>(), (std::vector<int>{0, 100, 100, 100}));
}

TEST_F(NewHorizonsVersionTwoHeroGrowthTest, VersionTwoInitializationUsesApprovedKnightProfile)
{
	TinyH3M::TinyH3MBuilder builder(EMapFormat::SOD);
	builder.size(36, false).playerActive(PlayerColor(0))
		.hero({5, 5, 0}, HeroTypeID(HeroTypeID::decode("core:orrin")), PlayerColor(0)).heroExperience(0)
		.heroGarrison({{CreatureID(0), 10}});
	startWithMap(std::move(builder));

	const auto * hero = findHeroByOwner(PlayerColor(0));
	ASSERT_NE(hero, nullptr);
	ASSERT_EQ(hero->getHeroClass()->getJsonKey(), "core:knight");
	const auto view = hero->getPrimaryGrowthView();
	ASSERT_TRUE(view);
	EXPECT_EQ(view->profile.progressionVersion, newHorizonsHeroes::PRIMARY_PROFILE_VERSION_STARTING_AND_GROWTH);
	EXPECT_EQ(view->profile.starting, (std::array<int, 4>{30, 45, 10, 15}));
	EXPECT_EQ(view->base, (std::array<int, 4>{30, 45, 10, 15}));
	EXPECT_EQ(view->modified, view->base);
	EXPECT_EQ(view->profile.growth, (std::array<int, 4>{6, 7, 2, 3}));
	EXPECT_EQ(hero->manaLimit(), 15);
	EXPECT_EQ(hero->getManaAvailable(), 15);

	const auto & savedRules = gameState()->getHeroDevelopmentRules();
	EXPECT_EQ(savedRules["schemaVersion"].Integer(), 1);
	EXPECT_EQ(savedRules["rulesetVersion"].Integer(), 1);
	EXPECT_EQ(savedRules["powerDivisor"].Integer(), 10);
	const auto & savedProfile = savedRules["classProfiles"]["core:knight"];
	EXPECT_EQ(savedProfile["progressionVersion"].Integer(), newHorizonsHeroes::PRIMARY_PROFILE_VERSION_STARTING_AND_GROWTH);
	EXPECT_EQ(savedProfile["starting"].convertTo<std::vector<int>>(), (std::vector<int>{30, 45, 10, 15}));
	EXPECT_EQ(savedProfile["growth"].convertTo<std::vector<int>>(), (std::vector<int>{6, 7, 2, 3}));
	EXPECT_TRUE(savedRules["classProfiles"]["core:cleric"]["progressionVersion"].isNull());
}

TEST_F(NewHorizonsHeroGrowthTest, MapExperienceUsesTheSameFourAttributeGrowthPath)
{
	TinyH3M::TinyH3MBuilder builder(EMapFormat::SOD);
	builder.size(36, false).playerActive(PlayerColor(0))
		.hero({5, 5, 0}, HeroTypeID(0), PlayerColor(0))
		.heroExperience(LIBRARY->heroh->reqExp(3))
		.heroSecondarySkills({{SecondarySkill::PATHFINDING, 1}, {SecondarySkill::ARCHERY, 1},
			{SecondarySkill::LOGISTICS, 1}, {SecondarySkill::SCOUTING, 1},
			{SecondarySkill::DIPLOMACY, 1}, {SecondarySkill::NAVIGATION, 1},
			{SecondarySkill::LEADERSHIP, 1}, {SecondarySkill::WISDOM, 1}})
		.heroGarrison({{CreatureID(0), 10}});
	startWithMap(std::move(builder));
	const auto * hero = findHeroByOwner(PlayerColor(0));
	ASSERT_NE(hero, nullptr);
	EXPECT_EQ(hero->level, 3);
	ASSERT_TRUE(hero->getPrimaryGrowthView());
	// The fixture's fixed 4/4/1/1 vector determines both the starting profile
	// and every level gained from authored map experience.
	const std::array<int, 4> growth{4, 4, 1, 1};
	for(int attribute = 0; attribute < 4; ++attribute)
		EXPECT_EQ(hero->getPrimaryGrowthView()->base[attribute], growth[attribute] * (hero->level + 4));
}

TEST_F(NewHorizonsVersionTwoHeroGrowthTest, VersionTwoMapExperienceUsesStartingPlusGrowthPerLevel)
{
	TinyH3M::TinyH3MBuilder builder(EMapFormat::SOD);
	builder.size(36, false).playerActive(PlayerColor(0))
		.hero({5, 5, 0}, HeroTypeID(HeroTypeID::decode("core:orrin")), PlayerColor(0))
		.heroExperience(LIBRARY->heroh->reqExp(3))
		.heroSecondarySkills({{SecondarySkill::PATHFINDING, 1}, {SecondarySkill::ARCHERY, 1},
			{SecondarySkill::LOGISTICS, 1}, {SecondarySkill::SCOUTING, 1},
			{SecondarySkill::DIPLOMACY, 1}, {SecondarySkill::NAVIGATION, 1},
			{SecondarySkill::LEADERSHIP, 1}, {SecondarySkill::WISDOM, 1}})
		.heroGarrison({{CreatureID(0), 10}});
	startWithMap(std::move(builder));

	const auto * hero = findHeroByOwner(PlayerColor(0));
	ASSERT_NE(hero, nullptr);
	ASSERT_EQ(hero->getHeroClass()->getJsonKey(), "core:knight");
	EXPECT_EQ(hero->level, 3);
	const auto view = hero->getPrimaryGrowthView();
	ASSERT_TRUE(view);
	EXPECT_EQ(view->profile.progressionVersion, newHorizonsHeroes::PRIMARY_PROFILE_VERSION_STARTING_AND_GROWTH);
	EXPECT_EQ(view->base, (std::array<int, 4>{42, 59, 14, 21}));
}

TEST_F(NewHorizonsHeroGrowthTest, LegacyInstanceHasNoGrowthViewAndOriginalScale)
{
	growthEnabled = false;
	legacyMagicRules = true;
	startGame();
	EXPECT_FALSE(attackerSideHero->getPrimaryGrowthView());
	EXPECT_TRUE(attackerSideHero->getMagicRules().isNull());
	attackerSideHero->setPrimarySkill(PrimarySkill::KNOWLEDGE, 20, ChangeValueMode::ABSOLUTE);
	EXPECT_EQ(attackerSideHero->manaLimit(), 200);
	EXPECT_EQ(attackerSideHero->getEffectPowerDivisor(nullptr), 1);
}

TEST_F(NewHorizonsHeroGrowthTest, SkillRanksDoNotAlterDeterministicClassGrowth)
{
	startGame();
	attackerSideHero->setSecSkillLevel(SecondarySkill::OFFENCE, 3, ChangeValueMode::ABSOLUTE);
	attackerSideHero->setSecSkillLevel(SecondarySkill::ARMORER, 3, ChangeValueMode::ABSOLUTE);
	const auto view = attackerSideHero->getPrimaryGrowthView();
	ASSERT_TRUE(view);
	EXPECT_TRUE(view->extraGrowth.empty());
	EXPECT_EQ(gameHandler->randomizer->rollPrimarySkillsForLevelup(attackerSideHero), (std::array<int, 4>{4, 4, 1, 1}));
	attackerSideHero->setSecSkillLevel(SecondarySkill::OFFENCE, 0, ChangeValueMode::ABSOLUTE);
	attackerSideHero->setSecSkillLevel(SecondarySkill::ARMORER, 0, ChangeValueMode::ABSOLUTE);
	EXPECT_EQ(gameHandler->randomizer->rollPrimarySkillsForLevelup(attackerSideHero), (std::array<int, 4>{4, 4, 1, 1}));
}

TEST_F(NewHorizonsHeroGrowthTest, SerializedHeroRandomizerKeepsDeterministicClassVector)
{
	startGame();
	attackerSideHero->setSecSkillLevel(SecondarySkill::OFFENCE, 3, ChangeValueMode::ABSOLUTE);
	attackerSideHero->setSecSkillLevel(SecondarySkill::ARMORER, 3, ChangeValueMode::ABSOLUTE);
	gameHandler->randomizer->rollPrimarySkillsForLevelup(attackerSideHero);
	CMemorySerializer memory;
	memory.oser & *gameHandler->randomizer;
	GameRandomizer restored(*gameState());
	memory.iser & restored;
	for(int i = 0; i < 32; ++i)
	{
		const auto expected = gameHandler->randomizer->rollPrimarySkillsForLevelup(attackerSideHero);
		EXPECT_EQ(restored.rollPrimarySkillsForLevelup(attackerSideHero), expected);
		EXPECT_EQ(expected, (std::array<int, 4>{4, 4, 1, 1}));
	}
}

TEST_F(NewHorizonsHeroGrowthTest, AuthorityAppliesAndReportsAllFourActualLevelGains)
{
	startGame();
	attackerSideHero->setSecSkillLevel(SecondarySkill::OFFENCE, 3, ChangeValueMode::ABSOLUTE);
	attackerSideHero->setSecSkillLevel(SecondarySkill::ARMORER, 3, ChangeValueMode::ABSOLUTE);
	const auto before = attackerSideHero->getPrimaryGrowthView()->base;
	const auto level = attackerSideHero->level;
	attackerSideHero->setExperience(LIBRARY->heroh->reqExp(level + 1), ChangeValueMode::ABSOLUTE);
	gameHandler->levelUpHero(attackerSideHero);
	// Human level-up queries defer their notification until the ordinary
	// adventure-interface readiness event. Primary packets already applied.
	EXPECT_EQ(attackerSideHero->level, level);
	EXPECT_EQ(attackerSideHero->getPrimaryGrowthView()->lastGains, (std::array<int, 4>{0, 0, 0, 0}));
	gameHandler->onAdvInterfaceReady(attackerSideHero->getOwner());
	EXPECT_EQ(attackerSideHero->level, level + 1);
	const auto view = attackerSideHero->getPrimaryGrowthView();
	ASSERT_TRUE(view);
	EXPECT_EQ(view->lastGains, (std::array<int, 4>{4, 4, 1, 1}));
	for(int i = 0; i < 4; ++i)
		EXPECT_EQ(view->base[i] - before[i], view->lastGains[i]);
}

TEST_F(NewHorizonsVersionTwoHeroGrowthTest, VersionTwoRandomizerAndLevelUpUseKnightVector)
{
	startGame();
	ASSERT_EQ(attackerSideHero->getHeroClass()->getJsonKey(), "core:knight");
	attackerSideHero->setSecSkillLevel(SecondarySkill::OFFENCE, 3, ChangeValueMode::ABSOLUTE);
	attackerSideHero->setSecSkillLevel(SecondarySkill::ARMORER, 3, ChangeValueMode::ABSOLUTE);
	const std::array<int, 4> expectedGrowth{6, 7, 2, 3};
	EXPECT_EQ(gameHandler->randomizer->rollPrimarySkillsForLevelup(attackerSideHero), expectedGrowth);

	CMemorySerializer randomizerMemory;
	randomizerMemory.oser & *gameHandler->randomizer;
	GameRandomizer restoredRandomizer(*gameState());
	randomizerMemory.iser & restoredRandomizer;
	for(int i = 0; i < 8; ++i)
	{
		EXPECT_EQ(gameHandler->randomizer->rollPrimarySkillsForLevelup(attackerSideHero), expectedGrowth);
		EXPECT_EQ(restoredRandomizer.rollPrimarySkillsForLevelup(attackerSideHero), expectedGrowth);
	}

	const auto before = attackerSideHero->getPrimaryGrowthView()->base;
	const auto level = attackerSideHero->level;
	attackerSideHero->setExperience(LIBRARY->heroh->reqExp(level + 1), ChangeValueMode::ABSOLUTE);
	gameHandler->levelUpHero(attackerSideHero);
	EXPECT_EQ(attackerSideHero->level, level);
	EXPECT_EQ(attackerSideHero->getPrimaryGrowthView()->lastGains, (std::array<int, 4>{0, 0, 0, 0}));
	gameHandler->onAdvInterfaceReady(attackerSideHero->getOwner());
	EXPECT_EQ(attackerSideHero->level, level + 1);
	const auto view = attackerSideHero->getPrimaryGrowthView();
	ASSERT_TRUE(view);
	EXPECT_EQ(view->lastGains, expectedGrowth);
	for(int i = 0; i < 4; ++i)
		EXPECT_EQ(view->base[i] - before[i], view->lastGains[i]);
}

TEST_F(NewHorizonsHeroGrowthTest, ChainedLevelQueriesReportActualCapClippedGainsIncludingAllZeros)
{
	// Deliberate native cap diagnostic, not the ordinary canonical GUI map.
	startGame();
	for(SecondarySkill skill : {SecondarySkill::PATHFINDING, SecondarySkill::ARCHERY,
		SecondarySkill::LOGISTICS, SecondarySkill::SCOUTING, SecondarySkill::DIPLOMACY,
		SecondarySkill::NAVIGATION, SecondarySkill::LEADERSHIP, SecondarySkill::WISDOM})
		attackerSideHero->setSecSkillLevel(skill, 3, ChangeValueMode::ABSOLUTE);
	const auto maximum = attackerSideHero->getPrimaryGrowthView()->maximumPrimary;
	for(int i = 0; i < GameConstants::PRIMARY_SKILLS; ++i)
		attackerSideHero->setPrimarySkill(PrimarySkill(i), maximum - (i == 0 ? 5 : 0), ChangeValueMode::ABSOLUTE);
	ASSERT_TRUE(attackerSideHero->getPrimaryGrowthView()->extraGrowth.empty());
	const auto owner = attackerSideHero->getOwner();
	gameHandler->onAdvInterfaceReady(owner);
	attackerSideHero->setExperience(LIBRARY->heroh->reqExp(4), ChangeValueMode::ABSOLUTE);
	gameHandler->levelUpHero(attackerSideHero);
	const auto firstSnapshot = *attackerSideHero->getPrimaryGrowthView();
	const std::array<std::array<int, 4>, 3> expected = {{{4, 0, 0, 0}, {1, 0, 0, 0}, {0, 0, 0, 0}}};
	for(int step = 0; step < 3; ++step)
	{
		SCOPED_TRACE(step);
		const auto query = std::dynamic_pointer_cast<CHeroLevelUpDialogQuery>(gameHandler->queries->topQuery(owner));
		ASSERT_NE(query, nullptr);
		ASSERT_TRUE(query->prompted);
		ASSERT_TRUE(query->hlu.skills.empty());
		EXPECT_EQ(attackerSideHero->level, step + 2);
		EXPECT_EQ(query->hlu.primaryGains, expected[step]);
		EXPECT_EQ(attackerSideHero->getPrimaryGrowthView()->lastGains, expected[step]);
		ASSERT_TRUE(gameHandler->queryReply(query->queryID, 0, owner));
	}
	EXPECT_EQ(gameHandler->queries->topQuery(owner), nullptr);
	EXPECT_EQ(firstSnapshot.lastGains, expected[0]);
	EXPECT_EQ(firstSnapshot.base[0], maximum - 1);
	EXPECT_EQ(attackerSideHero->getPrimaryGrowthView()->base, (std::array<int, 4>{maximum, maximum, maximum, maximum}));
}

TEST_F(NewHorizonsHeroGrowthTest, FullGameRoundtripPreservesResolvedHeroAndWorldRules)
{
	startGame();
	attackerSideHero->setPrimarySkill(PrimarySkill::ATTACK, 150, ChangeValueMode::ABSOLUTE);
	CMemorySerializer memory;
	memory.oser & *gameState();
	CGameState restored;
	memory.iser.cb = &restored;
	memory.iser.loadingGamestate = true;
	memory.iser & restored;
	const auto * hero = restored.getHero(attackerSideHero->id);
	ASSERT_NE(hero, nullptr);
	ASSERT_TRUE(hero->getPrimaryGrowthView());
	EXPECT_EQ(hero->getPrimaryGrowthView()->base, attackerSideHero->getPrimaryGrowthView()->base);
	EXPECT_EQ(hero->getPrimaryGrowthRules(), attackerSideHero->getPrimaryGrowthRules());
	EXPECT_EQ(restored.getHeroDevelopmentRules(), gameState()->getHeroDevelopmentRules());
	EXPECT_EQ(hero->getPrimSkillLevel(PrimarySkill::ATTACK), 150);
}

TEST_F(NewHorizonsVersionTwoHeroGrowthTest, VersionedWorldSaveAndCrossoverPreserveMixedProfiles)
{
	startMixedClassGame();
	ASSERT_NE(attackerSideHero, nullptr);
	ASSERT_NE(defenderSideHero, nullptr);
	ASSERT_EQ(attackerSideHero->getHeroClass()->getJsonKey(), "core:knight");
	ASSERT_EQ(defenderSideHero->getHeroClass()->getJsonKey(), "core:cleric");

	const auto knightView = attackerSideHero->getPrimaryGrowthView();
	const auto clericView = defenderSideHero->getPrimaryGrowthView();
	ASSERT_TRUE(knightView);
	ASSERT_TRUE(clericView);
	EXPECT_EQ(knightView->profile.progressionVersion, newHorizonsHeroes::PRIMARY_PROFILE_VERSION_STARTING_AND_GROWTH);
	EXPECT_EQ(knightView->base, (std::array<int, 4>{30, 45, 10, 15}));
	EXPECT_EQ(clericView->profile.progressionVersion, newHorizonsHeroes::PRIMARY_PROFILE_VERSION_LEGACY);
	EXPECT_EQ(clericView->base, (std::array<int, 4>{20, 20, 5, 5}));

	const auto & worldRules = gameState()->getHeroDevelopmentRules();
	EXPECT_EQ(worldRules["schemaVersion"].Integer(), 1);
	EXPECT_EQ(worldRules["rulesetVersion"].Integer(), 1);
	EXPECT_EQ(worldRules["classProfiles"]["core:knight"]["progressionVersion"].Integer(),
		newHorizonsHeroes::PRIMARY_PROFILE_VERSION_STARTING_AND_GROWTH);
	EXPECT_TRUE(worldRules["classProfiles"]["core:cleric"]["progressionVersion"].isNull());

	CampaignState campaign;
	const auto knightNode = campaign.crossoverSerialize(attackerSideHero);
	const auto knightCrossover = campaign.crossoverDeserialize(knightNode, map());
	ASSERT_NE(knightCrossover, nullptr);
	ASSERT_TRUE(knightCrossover->getPrimaryGrowthView());
	EXPECT_EQ(knightCrossover->getPrimaryGrowthView()->profile.progressionVersion,
		newHorizonsHeroes::PRIMARY_PROFILE_VERSION_STARTING_AND_GROWTH);
	EXPECT_EQ(knightCrossover->getPrimaryGrowthView()->base, knightView->base);

	const auto clericNode = campaign.crossoverSerialize(defenderSideHero);
	const auto clericCrossover = campaign.crossoverDeserialize(clericNode, map());
	ASSERT_NE(clericCrossover, nullptr);
	ASSERT_TRUE(clericCrossover->getPrimaryGrowthView());
	EXPECT_EQ(clericCrossover->getPrimaryGrowthView()->profile.progressionVersion,
		newHorizonsHeroes::PRIMARY_PROFILE_VERSION_LEGACY);
	EXPECT_EQ(clericCrossover->getPrimaryGrowthView()->base, clericView->base);

	CMemorySerializer memory;
	memory.oser & *gameState();
	CGameState restored;
	memory.iser.cb = &restored;
	memory.iser.loadingGamestate = true;
	memory.iser & restored;
	const auto * restoredKnight = restored.getHero(attackerSideHero->id);
	const auto * restoredCleric = restored.getHero(defenderSideHero->id);
	ASSERT_NE(restoredKnight, nullptr);
	ASSERT_NE(restoredCleric, nullptr);
	ASSERT_TRUE(restoredKnight->getPrimaryGrowthView());
	ASSERT_TRUE(restoredCleric->getPrimaryGrowthView());
	EXPECT_EQ(restoredKnight->getPrimaryGrowthView()->profile.progressionVersion,
		newHorizonsHeroes::PRIMARY_PROFILE_VERSION_STARTING_AND_GROWTH);
	EXPECT_EQ(restoredKnight->getPrimaryGrowthView()->base, knightView->base);
	EXPECT_EQ(restoredCleric->getPrimaryGrowthView()->profile.progressionVersion,
		newHorizonsHeroes::PRIMARY_PROFILE_VERSION_LEGACY);
	EXPECT_EQ(restoredCleric->getPrimaryGrowthView()->base, clericView->base);
	EXPECT_EQ(restored.getHeroDevelopmentRules(), worldRules);
}

TEST_F(NewHorizonsActual034SnapshotTest, OldWriterRejectsCurrentWorldAndAbsentGrowthCrossoverRemainsLegacy)
{
	growthEnabled = false;
	useCommands = false;
	startGame();
	CMemorySerializer memory;
	memory.oser.version = ESerializationVersion::NEW_HORIZONS_MAGIC;
	EXPECT_THROW(memory.oser & *gameState(), std::runtime_error);
	EXPECT_TRUE(memory.extractBuffer().empty());
	CMemorySerializer supported;
	supported.oser & *gameState();
	CGameState restored;
	supported.iser.cb = &restored;
	supported.iser.loadingGamestate = true;
	supported.iser & restored;
	EXPECT_FALSE(restored.getHero(attackerSideHero->id)->getPrimaryGrowthView());
	EXPECT_FALSE(newHorizonsHeroes::usesRules(restored.getHeroDevelopmentRules()));
	CampaignState campaign;
	auto node = campaign.crossoverSerialize(attackerSideHero);
	node.Struct().erase("primaryGrowthRules");
	const auto copy = campaign.crossoverDeserialize(node, map());
	EXPECT_FALSE(copy->getPrimaryGrowthView());
}

TEST_F(NewHorizonsHeroGrowthTest, CurrentCrossoverPreservesProfileRatherThanRebuildingFromClass)
{
	startGame();
	attackerSideHero->setPrimarySkill(PrimarySkill::ATTACK, 150, ChangeValueMode::ABSOLUTE);
	CampaignState campaign;
	const auto node = campaign.crossoverSerialize(attackerSideHero);
	const auto copy = campaign.crossoverDeserialize(node, map());
	EXPECT_EQ(copy->getPrimaryGrowthRules(), attackerSideHero->getPrimaryGrowthRules());
	ASSERT_TRUE(copy->getPrimaryGrowthView());
	EXPECT_EQ(copy->getBasePrimarySkillValue(PrimarySkill::ATTACK), 150);
}

TEST_F(NewHorizonsHeroGrowthTest, DetachedCampaignPreviewKeepsRatingsWithoutAssumingWorldCommands)
{
	startGame();
	attackerSideHero->setPrimarySkill(PrimarySkill::ATTACK, 150, ChangeValueMode::ABSOLUTE);
	EXPECT_GT(attackerSideHero->getFightingStrength(), 1.0);
	CampaignState campaign;
	const auto node = campaign.crossoverSerialize(attackerSideHero);
	const auto detached = campaign.crossoverDeserialize(node, nullptr);
	ASSERT_NE(detached, nullptr);
	ASSERT_TRUE(detached->getPrimaryGrowthView());
	EXPECT_EQ(detached->getBasePrimarySkillValue(PrimarySkill::ATTACK), 150);
	EXPECT_EQ(detached->getPrimaryGrowthRules(), attackerSideHero->getPrimaryGrowthRules());
	EXPECT_DOUBLE_EQ(detached->getFightingStrength(), 1.0);
}

TEST_F(NewHorizonsHeroGrowthTest, ExpandedRatingsDoNotBecomeCreatureDamageButDoStrengthenOrders)
{
	useRevisedOrders = true;
	prepareCommands();
	auto * ours = addStack(BattleSide::ATTACKER, creatureByName("angel"), BattleHex(70), 100);
	auto * enemy = addStack(BattleSide::DEFENDER, creatureByName("angel"), BattleHex(74), 100);
	// Charge applies to an attack after at least three hexes of movement.
	const auto damage = [&] { return battle()->calculateDmgRange(BattleAttackInfo(ours, enemy, 3, false)).damage.min; };
	const auto before = damage();
	attackerSideHero->setPrimarySkill(PrimarySkill::ATTACK, 150, ChangeValueMode::ABSOLUTE);
	EXPECT_EQ(damage(), before); // Separate controls: equal A/D must not hide leakage.
	defenderSideHero->setPrimarySkill(PrimarySkill::DEFENSE, 150, ChangeValueMode::ABSOLUTE);
	EXPECT_EQ(attackerSideHero->getPrimSkillLevel(PrimarySkill::ATTACK), 150);
	EXPECT_EQ(damage(), before);
	ASSERT_TRUE(issue(HeroCommand::CHARGE));
	EXPECT_GT(damage(), before);
	advanceRound();
	EXPECT_EQ(damage(), before);
	// Creature-specific hero specialties are not hero ratings and must survive.
	auto specialty = std::make_shared<Bonus>(BonusDuration::PERMANENT, BonusType::PRIMARY_SKILL,
		BonusSource::HERO_SPECIAL, 5, BonusSourceID(attackerSideHero->getHeroTypeID()), BonusSubtypeID(PrimarySkill::ATTACK));
	auto limiter = std::make_shared<CCreatureTypeLimiter>();
	limiter->setCreature(creatureByName("angel"));
	specialty->limiter = limiter;
	attackerSideHero->addNewBonus(specialty);
	EXPECT_EQ(attackerSideHero->getPrimSkillLevel(PrimarySkill::ATTACK), 150);
	EXPECT_GT(damage(), before);
}

TEST_F(NewHorizonsHeroGrowthTest, RealCurrentImplosionUsesHealthClauseAndPreservesRawRecipeAndPaidBudget)
{
	prepareCommands(true);
	attackerSideHero->setPrimarySkill(PrimarySkill::KNOWLEDGE, 20, ChangeValueMode::ABSOLUTE);
	const int wisdomId = SecondarySkill::decode("new-horizons:wisdom");
	ASSERT_GE(wisdomId, 0);
	SetSecSkill wisdom;
	wisdom.id = attackerSideHero->id;
	wisdom.which = SecondarySkill(wisdomId);
	wisdom.val = MasteryLevel::BASIC;
	wisdom.mode = ChangeValueMode::ABSOLUTE;
	gameState()->apply(wisdom);
	HeroPerkChosen intelligence;
	intelligence.hero = attackerSideHero->id;
	intelligence.selection = {"new-horizons:wisdom", "new-horizons:wisdom.intelligence"};
	gameState()->apply(intelligence);
	ASSERT_TRUE(attackerSideHero->hasActivePerk("new-horizons:wisdom", "new-horizons:wisdom.intelligence"));
	EXPECT_EQ(attackerSideHero->manaLimit(), 26);
	setTestSpellPointTotal(attackerSideHero, attackerSideHero->manaLimit());
	attackerSideHero->setPrimarySkill(PrimarySkill::SPELL_POWER, 43, ChangeValueMode::ABSOLUTE);
	attackerSideHero->addNewBonus(std::make_shared<Bonus>(BonusDuration::PERMANENT, BonusType::MAGIC_SCHOOL_SKILL,
		BonusSource::OTHER, 3, BonusSourceID(), BonusSubtypeID(SpellSchool::ANY)));
	const auto * spell = SpellID(SpellID::IMPLOSION).toSpell();
	attackerSideHero->addSpellToSpellbook(spell->getId());
	ASSERT_EQ(attackerSideHero->getEffectLevel(spell), 3);
	EXPECT_EQ(spell->calculateDamage(attackerSideHero), 622);
	spells::ProxyCaster proxy(attackerSideHero);
	EXPECT_EQ(proxy.getEffectPowerDivisor(spell), 10);
	EXPECT_EQ(spell->calculateDamage(&proxy), 622);
	auto * enemy = addStack(BattleSide::DEFENDER, creatureByName("angel"), BattleHex(71), 100);
	const auto health = enemy->getAvailableHealth();
	const auto mana = attackerSideHero->getManaAvailable();
	const auto cost = attackerSideHero->getSpellCost(spell);
	BattleAction action;
	action.actionType = EActionType::HERO_SPELL;
	action.side = BattleSide::ATTACKER;
	action.spell = spell->getId();
	action.aimToUnit(enemy);
	ASSERT_TRUE(gameHandler->battles->makePlayerBattleAction(BattleID(0), PlayerColor(0), action));
	EXPECT_EQ(health - enemy->getAvailableHealth(), health * (1200 + 10 * 43) / 10000);
	EXPECT_EQ(attackerSideHero->getManaAvailable(), mana - cost);
	EXPECT_FALSE(issue(HeroCommand::CHARGE));
}

TEST_F(NewHorizonsHeroGrowthTest, RetiredHeroSummonRejectsWithoutManaActionsOrUnitMutation)
{
	const SpellID spellID(SpellID::SUMMON_AIR_ELEMENTAL);
	prepareScaledExpert(spellID);
	const auto * spell = spellID.toSpell();
	spells::BattleCast cast(battle(), attackerSideHero, spells::Mode::HERO, spell);
	const auto mechanics = spell->battleMechanics(&cast);
	EXPECT_EQ(mechanics->scaleSpellPowerComponentWithCoefficientBasisPoints(43 * 4, 10, 10000), 17);
	CMemorySerializer randomBefore;
	randomBefore.oser & *gameHandler->randomizer;
	const auto mana = attackerSideHero->getManaAvailable();
	const auto allowances = battle()->getHeroActionAllowances(BattleSide::ATTACKER);
	std::map<uint32_t, JsonNode> before;
	for(const auto & unit : battle()->stacks) before.emplace(unit->unitId(), unit->save());
	BattleAction action;
	action.actionType = EActionType::HERO_SPELL;
	action.side = BattleSide::ATTACKER;
	action.spell = spellID;
	action.aimToHex(BattleHex::INVALID);
	EXPECT_FALSE(gameHandler->battles->makePlayerBattleAction(BattleID(0), PlayerColor(0), action));
	EXPECT_EQ(attackerSideHero->getManaAvailable(), mana);
	EXPECT_EQ(battle()->getHeroActionAllowances(BattleSide::ATTACKER), allowances);
	std::map<uint32_t, JsonNode> after;
	for(const auto & unit : battle()->stacks) after.emplace(unit->unitId(), unit->save());
	EXPECT_EQ(after, before);
	CMemorySerializer randomAfter;
	randomAfter.oser & *gameHandler->randomizer;
	EXPECT_EQ(randomAfter.extractBuffer(), randomBefore.extractBuffer());
}

TEST_F(NewHorizonsHeroGrowthTest, RetiredHeroSacrificeRejectsWithoutConsumingEitherTargetOrBudget)
{
	const SpellID spellID(SpellID::SACRIFICE);
	prepareScaledExpert(spellID);
	auto * dead = addStack(BattleSide::ATTACKER, creatureByName("angel"), BattleHex(70), 100);
	auto * victim = addStack(BattleSide::ATTACKER, creatureByName("pikeman"), BattleHex(72), 100);
	int64_t damage = dead->getAvailableHealth();
	dead->damage(damage);
	ASSERT_FALSE(dead->alive());
	const auto * spell = spellID.toSpell();
	spells::BattleCast cast(battle(), attackerSideHero, spells::Mode::HERO, spell);
	const auto mechanics = spell->battleMechanics(&cast);
	EXPECT_EQ(mechanics->scaleSpellPowerComponentWithCoefficientBasisPoints(43 * 100, 10, 10000), 430);
	CMemorySerializer randomBefore;
	randomBefore.oser & *gameHandler->randomizer;
	const auto mana = attackerSideHero->getManaAvailable();
	const auto allowances = battle()->getHeroActionAllowances(BattleSide::ATTACKER);
	std::map<uint32_t, JsonNode> before;
	for(const auto & unit : battle()->stacks) before.emplace(unit->unitId(), unit->save());
	BattleAction action;
	action.actionType = EActionType::HERO_SPELL;
	action.side = BattleSide::ATTACKER;
	action.spell = spellID;
	action.setTarget({battle::Destination(dead), battle::Destination(victim)});
	EXPECT_FALSE(gameHandler->battles->makePlayerBattleAction(BattleID(0), PlayerColor(0), action));
	EXPECT_EQ(attackerSideHero->getManaAvailable(), mana);
	EXPECT_EQ(battle()->getHeroActionAllowances(BattleSide::ATTACKER), allowances);
	std::map<uint32_t, JsonNode> after;
	for(const auto & unit : battle()->stacks) after.emplace(unit->unitId(), unit->save());
	EXPECT_EQ(after, before);
	CMemorySerializer randomAfter;
	randomAfter.oser & *gameHandler->randomizer;
	EXPECT_EQ(randomAfter.extractBuffer(), randomBefore.extractBuffer());
}

TEST_F(NewHorizonsHeroGrowthTest, RealFireWallKeepsLatchedScaleAndRejectsLossyBattleDescriptor)
{
	legacyMagicRules = true;
	prepareScaledExpert(SpellID::FIRE_WALL);
	BattleAction action;
	action.actionType = EActionType::HERO_SPELL;
	action.side = BattleSide::ATTACKER;
	action.spell = SpellID::FIRE_WALL;
	action.aimToHex(BattleHex(90));
	ASSERT_TRUE(gameHandler->battles->makePlayerBattleAction(BattleID(0), PlayerColor(0), action));
	const SpellCreatedObstacle * created = nullptr;
	for(const auto & obstacle : battle()->obstacles)
		if(const auto * spellObstacle = dynamic_cast<const SpellCreatedObstacle *>(obstacle.get()))
			if(spellObstacle->getAffectedTiles().contains(BattleHex(90)))
				created = spellObstacle;
	ASSERT_NE(created, nullptr);
	ASSERT_EQ(created->casterSpellPower, 43);
	ASSERT_EQ(created->casterPowerDivisor, 10);
	const auto * trigger = created->getTrigger().toSpell();
	ASSERT_GT(trigger->getBasePower(), 0);
	const int64_t expected = 43LL * trigger->getBasePower() / 10 + trigger->getLevelPower(3);
	// Place a fixture recipient on the created wall, then use the same trigger
	// handler as movement. This proves the effect, not a GUI movement journey.
	auto * recipient = addStack(BattleSide::DEFENDER, creatureByName("pikeman"), BattleHex(90), 100);
	const auto health = recipient->getAvailableHealth();
	ASSERT_GT(expected, 0);
	ASSERT_LT(expected, health);
	const auto mana = attackerSideHero->getManaAvailable();
	battle()->handleObstacleTriggersForUnit(*gameHandler->spellEnv, *recipient, BattleHexArray());
	EXPECT_EQ(health - recipient->getAvailableHealth(), expected);
	EXPECT_EQ(attackerSideHero->getManaAvailable(), mana);
	EXPECT_FALSE(issue(HeroCommand::CHARGE));
	CMemorySerializer memory;
	memory.oser & *gameState();
	CGameState restored;
	memory.iser.cb = &restored;
	memory.iser.loadingGamestate = true;
	memory.iser & restored;
	ASSERT_TRUE(restored.currentBattles.empty());
	CMemorySerializer descriptor;
	EXPECT_THROW(battle()->serialize(descriptor.oser), std::runtime_error);
	EXPECT_TRUE(descriptor.extractBuffer().empty());
	CMemorySerializer obstacleWire;
	auto obstacleCopy = *created;
	obstacleWire.oser & obstacleCopy;
	SpellCreatedObstacle saved;
	obstacleWire.iser & saved;
	EXPECT_EQ(saved.casterSpellPower, 43);
	EXPECT_EQ(saved.casterPowerDivisor, 10);
	const auto savedTiles = saved.getAffectedTiles();
	const auto createdTiles = created->getAffectedTiles();
	EXPECT_TRUE(std::equal(savedTiles.begin(), savedTiles.end(), createdTiles.begin(), createdTiles.end()));
	EXPECT_EQ(saved.getTrigger(), created->getTrigger());
}

TEST_F(NewHorizonsHeroGrowthTest, ObstacleKeepsCreationScaleNotCurrentSideHeroScale)
{
	startGame();
	SpellCreatedObstacle obstacle;
	obstacle.casterSpellPower = 43;
	obstacle.casterPowerDivisor = 10;
	spells::ObstacleCasterProxy stored(PlayerColor(0), nullptr, obstacle);
	EXPECT_EQ(stored.getEffectPowerDivisor(nullptr), 10);
	EXPECT_EQ(stored.getEffectPower(nullptr), 43);
	SpellCreatedObstacle creatureObstacle;
	spells::ObstacleCasterProxy creature(PlayerColor(0), attackerSideHero, creatureObstacle);
	EXPECT_EQ(creature.getEffectPowerDivisor(nullptr), 1);
}

TEST_F(NewHorizonsHeroGrowthTest, EstatesRanksGenerateCanonicalDailyGold)
{
	if(!vstd::contains(LIBRARY->modh->getActiveMods(), GameConstants::NEW_HORIZONS_MOD_SCOPE))
		GTEST_SKIP() << "Requires the New Horizons content module";
	startGame();
	const int decoded = SecondarySkill::decode("new-horizons:estates");
	ASSERT_GE(decoded, 0);
	const SecondarySkill estates(decoded);
	attackerSideHero->setSecSkillLevel(estates, MasteryLevel::NONE, ChangeValueMode::ABSOLUTE);
	const int baseline = attackerSideHero->dailyIncome()[EGameResID::GOLD];
	const std::array expected = {0, 125, 250, 500};
	for(int rank = MasteryLevel::BASIC; rank <= MasteryLevel::EXPERT; ++rank)
	{
		SCOPED_TRACE(rank);
		attackerSideHero->setSecSkillLevel(estates, rank, ChangeValueMode::ABSOLUTE);
		EXPECT_EQ(attackerSideHero->dailyIncome()[EGameResID::GOLD] - baseline, expected[rank]);
	}
}

namespace
{
constexpr std::string_view ESTATES_SKILL_ID = "new-horizons:estates";
constexpr std::string_view TAX_COLLECTOR_ID = "new-horizons:estates.taxCollector";
constexpr int TEST_INCOME_HANDICAP_PERCENT = 50;

HeroTypeID estatesHeroType(const char * identifier)
{
	return HeroTypeID(HeroTypeID::decode(identifier));
}

SecondarySkill estatesSkill()
{
	const auto decoded = SecondarySkill::decode(std::string(ESTATES_SKILL_ID));
	if(decoded < 0)
		throw std::runtime_error("New Horizons Estates is not registered");
	return SecondarySkill(decoded);
}

void addOtherResourceIncome(CGHeroInstance * hero, EGameResID resource, int value)
{
	const auto bonus = std::make_shared<Bonus>(BonusDuration::PERMANENT, BonusType::GENERATE_RESOURCE,
		BonusSource::OTHER, value, BonusSourceID(), BonusSubtypeID(GameResID(resource)));
	hero->addNewBonus(bonus);
}
}

class NewHorizonsEstatesSpecialtyFixture : public NewHorizonsHeroGrowthTest
{
protected:
	bool useOlderSkillSpecialtyRules = false;

	void configurePlayer(PlayerSettings & settings) const override
	{
		HeroCommandFixture::configurePlayer(settings);
		settings.handicap.percentIncome = TEST_INCOME_HANDICAP_PERCENT;
	}

	void mapLoaded(CMap * map) override
	{
		NewHorizonsHeroGrowthTest::mapLoaded(map);
		auto rules = JsonNode(JsonPath::builtin("config/newHorizonsHeroes"));
		// Well Connected retires Haart's Estates specialty in new games; these
		// cases characterize the specialty captured before that revision.
		rules["revisedSpecialties"].Struct().erase("wellConnected");
		if(useOlderSkillSpecialtyRules)
		{
			auto & skills = rules["skillSpecialties"]["skills"].Vector();
			skills.clear();
			for(const auto skill : {"core:logistics", "core:armorer", "core:offence", "core:archery"})
				skills.emplace_back(std::string(skill));
		}
		rules.setOverrideFlag(true);
		map->overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS, std::move(rules));
		map->overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS_PERKS,
			JsonNode(JsonPath::builtin("config/newHorizonsPerks")));
	}

	void startEstatesGame()
	{
		const CreatureID token(0);
		TinyH3M::TinyH3MBuilder builder(EMapFormat::SOD);
		builder.size(36, false).name("NewHorizonsEstatesSpecialty")
			.playerActive(PlayerColor(0)).playerActive(PlayerColor(1))
			.town({8, 10, 0}, FactionID::CASTLE, PlayerColor(0)).townGarrison({})
			.town({30, 30, 0}, FactionID::CASTLE, PlayerColor(1)).townGarrison({})
			.hero({5, 5, 0}, estatesHeroType("core:lordHaart"), PlayerColor(0)).heroExperience(0)
			.heroGarrison({{token, 1}})
			.hero({7, 7, 0}, estatesHeroType("core:solmyr"), PlayerColor(1)).heroExperience(0)
			.heroGarrison({{token, 1}});
		startWithMap(std::move(builder));
		attackerSideHero = findHeroAt({5, 5, 0});
		defenderSideHero = findHeroAt({7, 7, 0});
		ASSERT_NE(attackerSideHero, nullptr);
		ASSERT_NE(defenderSideHero, nullptr);
	}
};

TEST_F(NewHorizonsEstatesSpecialtyFixture, LordHaartScalesOnlyEstatesIncomeAndKeepsSharedIncomeIndependent)
{
	if(!vstd::contains(LIBRARY->modh->getActiveMods(), GameConstants::NEW_HORIZONS_MOD_SCOPE))
		GTEST_SKIP() << "Requires the New Horizons content module";
	startEstatesGame();
	auto * lordHaart = attackerSideHero;
	auto * ordinaryHero = defenderSideHero;
	ASSERT_EQ(lordHaart->getHeroType()->getJsonKey(), "core:lordHaart");
	ASSERT_TRUE(lordHaart->getHeroType()->secondarySkillSpecialtyAlias);
	ASSERT_EQ(lordHaart->getHeroType()->secondarySkillSpecialtyAlias->skill,
		SecondarySkill(SecondarySkill::ESTATES));
	ASSERT_FALSE(ordinaryHero->getHeroType()->secondarySkillSpecialtyAlias
		&& ordinaryHero->getHeroType()->secondarySkillSpecialtyAlias->skill == SecondarySkill(SecondarySkill::ESTATES));
	ASSERT_EQ(lordHaart->getSkillSpecialtyCoreBonusPercent(SecondarySkill(SecondarySkill::ESTATES)), 20);
	EXPECT_EQ(ordinaryHero->getSkillSpecialtyCoreBonusPercent(SecondarySkill(SecondarySkill::ESTATES)), 0);

	const auto estates = estatesSkill();
	lordHaart->setSecSkillLevel(estates, MasteryLevel::BASIC, ChangeValueMode::ABSOLUTE);
	ordinaryHero->setSecSkillLevel(estates, MasteryLevel::BASIC, ChangeValueMode::ABSOLUTE);
	for(auto * hero : {lordHaart, ordinaryHero})
	{
		addOtherResourceIncome(hero, EGameResID::GOLD, 30);
		addOtherResourceIncome(hero, EGameResID::WOOD, 2);
		if(!hero->getPerkState().hasSelection(std::string(ESTATES_SKILL_ID), std::string(TAX_COLLECTOR_ID)))
			hero->applyPerkSelection({std::string(ESTATES_SKILL_ID), std::string(TAX_COLLECTOR_ID)});
		ASSERT_TRUE(hero->hasActivePerk(std::string(ESTATES_SKILL_ID), std::string(TAX_COLLECTOR_ID)));
	}

	static constexpr std::array<int, 3> ranks = {
		MasteryLevel::BASIC, MasteryLevel::ADVANCED, MasteryLevel::EXPERT};
	static constexpr std::array<int, 3> ordinaryCoreIncome = {125, 250, 500};
	static constexpr std::array<int, 3> specialistCoreIncome = {150, 300, 600};	// 120% of the core Estates producer.
	int64_t savedSpecialistIncome = 0;
	for(size_t index = 0; index < ranks.size(); ++index)
	{
		lordHaart->setSecSkillLevel(estates, ranks[index], ChangeValueMode::ABSOLUTE);
		ordinaryHero->setSecSkillLevel(estates, ranks[index], ChangeValueMode::ABSOLUTE);

		const int sharedGold = 30 /* OTHER; current Tax Collector changes visits, not daily income */;
		const int64_t expectedSpecialistGold = vstd::divideAndCeil(
			static_cast<int64_t>(specialistCoreIncome[index] + sharedGold) * TEST_INCOME_HANDICAP_PERCENT, 100);
		const int64_t expectedOrdinaryGold = vstd::divideAndCeil(
			static_cast<int64_t>(ordinaryCoreIncome[index] + sharedGold) * TEST_INCOME_HANDICAP_PERCENT, 100);
		EXPECT_EQ(lordHaart->dailyIncome()[EGameResID::GOLD], expectedSpecialistGold);
		EXPECT_EQ(ordinaryHero->dailyIncome()[EGameResID::GOLD], expectedOrdinaryGold);
		EXPECT_EQ(lordHaart->dailyIncome()[EGameResID::WOOD], 1);
		EXPECT_EQ(ordinaryHero->dailyIncome()[EGameResID::WOOD], 1);
		const auto overbroadSpecialistGold = vstd::divideAndCeil(
			static_cast<int64_t>(ordinaryCoreIncome[index] + sharedGold) * 120 * TEST_INCOME_HANDICAP_PERCENT, 10000);
		EXPECT_NE(expectedSpecialistGold, overbroadSpecialistGold)
			<< "The specialty must not scale OTHER income or Tax Collector";
		EXPECT_EQ(lordHaart->getSkillSpecialtyCoreBonusPercent(SecondarySkill(SecondarySkill::ESTATES)), 20);
		EXPECT_EQ(ordinaryHero->getSkillSpecialtyCoreBonusPercent(SecondarySkill(SecondarySkill::ESTATES)), 0);
		if(index + 1 == ranks.size())
			savedSpecialistIncome = lordHaart->dailyIncome()[EGameResID::GOLD];
	}

	const auto heroId = lordHaart->id;
	const auto saved = gameState()->saveToMemory();
	CGameState restored;
	restored.preInit(LIBRARY);
	restored.loadFromMemory(saved);
	auto * loaded = restored.getHero(heroId);
	ASSERT_NE(loaded, nullptr);
	EXPECT_EQ(loaded->getSkillSpecialtyCoreBonusPercent(SecondarySkill(SecondarySkill::ESTATES)), 20);
	EXPECT_EQ(loaded->dailyIncome()[EGameResID::GOLD], savedSpecialistIncome);

	lordHaart->setSecSkillLevel(estates, MasteryLevel::NONE, ChangeValueMode::ABSOLUTE);
	ordinaryHero->setSecSkillLevel(estates, MasteryLevel::NONE, ChangeValueMode::ABSOLUTE);
	EXPECT_EQ(lordHaart->getSkillSpecialtyCoreBonusPercent(SecondarySkill(SecondarySkill::ESTATES)), 20);
	EXPECT_EQ(lordHaart->dailyIncome()[EGameResID::GOLD], ordinaryHero->dailyIncome()[EGameResID::GOLD]);
}

TEST_F(NewHorizonsEstatesSpecialtyFixture, OlderSupportedSkillSpecialtyListRetainsLordHaartsLegacyAlias)
{
	useOlderSkillSpecialtyRules = true;
	startEstatesGame();
	auto * lordHaart = attackerSideHero;
	ASSERT_TRUE(lordHaart->getHeroType()->secondarySkillSpecialtyAlias);
	ASSERT_EQ(lordHaart->getHeroType()->secondarySkillSpecialtyAlias->skill,
		SecondarySkill(SecondarySkill::ESTATES));
	const auto rules = newHorizonsHeroes::skillSpecialtyRules(lordHaart->getPrimaryGrowthRules());
	ASSERT_TRUE(rules);
	EXPECT_EQ(rules->skills.size(), 4u);
	EXPECT_EQ(std::find(rules->skills.begin(), rules->skills.end(), SecondarySkill(SecondarySkill::ESTATES)),
		rules->skills.end());
	EXPECT_EQ(lordHaart->getSkillSpecialtyCoreBonusPercent(SecondarySkill(SecondarySkill::ESTATES)), 0);

	const auto & alias = lordHaart->getHeroType()->secondarySkillSpecialtyAlias->bonuses;
	ASSERT_FALSE(alias.empty());
	const auto local = lordHaart->getExportedBonusList();
	for(const auto & prototype : alias)
		EXPECT_TRUE(std::ranges::any_of(local, [&prototype](const auto & bonus)
		{
			return bonus->type == prototype->type && bonus->source == prototype->source
				&& bonus->subtype == prototype->subtype && bonus->valType == prototype->valType
				&& bonus->val == prototype->val && bonus->sid == prototype->sid;
		})) << "Older resolved rules leave the exact legacy Estates alias installed";
}

TEST_F(NewHorizonsHeroGrowthTest, LearningRanksApplyCanonicalExperienceGain)
{
	if(!vstd::contains(LIBRARY->modh->getActiveMods(), GameConstants::NEW_HORIZONS_MOD_SCOPE))
		GTEST_SKIP() << "Requires the New Horizons content module";
	startGame();
	const int decoded = SecondarySkill::decode("new-horizons:learning");
	ASSERT_GE(decoded, 0);
	const SecondarySkill learning(decoded);
	attackerSideHero->setSecSkillLevel(learning, MasteryLevel::NONE, ChangeValueMode::ABSOLUTE);
	const auto baseline = attackerSideHero->calculateXp(1000);
	const std::array expected = {0, 100, 200, 300};
	for(int rank = MasteryLevel::BASIC; rank <= MasteryLevel::EXPERT; ++rank)
	{
		SCOPED_TRACE(rank);
		attackerSideHero->setSecSkillLevel(learning, rank, ChangeValueMode::ABSOLUTE);
		EXPECT_EQ(attackerSideHero->calculateXp(1000) - baseline, expected[rank]);
	}
}

TEST_F(NewHorizonsHeroGrowthTest, LuckRanksProvideOrdinaryLuckWithoutSylvanStrikeDamage)
{
	if(!vstd::contains(LIBRARY->modh->getActiveMods(), GameConstants::NEW_HORIZONS_MOD_SCOPE))
		GTEST_SKIP() << "Requires the New Horizons content module";
	startGame();
	const int decoded = SecondarySkill::decode("new-horizons:luck");
	ASSERT_GE(decoded, 0);
	const SecondarySkill luck(decoded);
	attackerSideHero->setSecSkillLevel(luck, MasteryLevel::NONE, ChangeValueMode::ABSOLUTE);
	const int baselineLuck = attackerSideHero->valOfBonuses(BonusType::LUCK);
	const int baselineStrikeDamage = attackerSideHero->valOfBonuses(BonusType::LUCKY_STRIKE_DAMAGE_PERCENTAGE);
	const std::array expected = {0, 1, 2, 3};
	for(int rank = MasteryLevel::BASIC; rank <= MasteryLevel::EXPERT; ++rank)
	{
		SCOPED_TRACE(rank);
		attackerSideHero->setSecSkillLevel(luck, rank, ChangeValueMode::ABSOLUTE);
		EXPECT_EQ(attackerSideHero->valOfBonuses(BonusType::LUCK) - baselineLuck, expected[rank]);
		EXPECT_EQ(attackerSideHero->valOfBonuses(BonusType::LUCKY_STRIKE_DAMAGE_PERCENTAGE), baselineStrikeDamage);
	}
}

TEST_F(NewHorizonsHeroGrowthTest, WisdomDiscountsOrdinaryListedCostAfterMassMultiplierOnly)
{
	if(!vstd::contains(LIBRARY->modh->getActiveMods(), GameConstants::NEW_HORIZONS_MOD_SCOPE))
		GTEST_SKIP() << "Requires the New Horizons content module";
	prepareCommands();
	const int decoded = SecondarySkill::decode("new-horizons:wisdom");
	ASSERT_GE(decoded, 0);
	const SecondarySkill wisdom(decoded);
	const auto * ordinary = SpellID(SpellID::MAGIC_ARROW).toSpell();
	const auto * adventure = SpellID(SpellID::DIMENSION_DOOR).toSpell();
	ASSERT_NE(ordinary, nullptr);
	ASSERT_NE(adventure, nullptr);
	ASSERT_FALSE(newHorizonsMagic::isAdventureSpell(attackerSideHero->getMagicRules(), ordinary->getId()));
	ASSERT_TRUE(newHorizonsMagic::isAdventureSpell(attackerSideHero->getMagicRules(), adventure->getId()));
	const int listed = attackerSideHero->getListedSpellCost(ordinary);
	const int adventureListed = attackerSideHero->getListedSpellCost(adventure);
	for(int rank = MasteryLevel::NONE; rank <= MasteryLevel::EXPERT; ++rank)
	{
		SCOPED_TRACE(rank);
		attackerSideHero->setSecSkillLevel(wisdom, rank, ChangeValueMode::ABSOLUTE);
		const int expected = rank == MasteryLevel::NONE ? listed
			: newHorizonsMagic::wisdomAdjustedCost(listed, 1, rank);
		EXPECT_EQ(attackerSideHero->getSpellCost(ordinary), expected);
		EXPECT_EQ(attackerSideHero->getSpellCost(adventure), adventureListed);
		const int expectedMass = rank == MasteryLevel::NONE ? listed * 3
			: newHorizonsMagic::wisdomAdjustedCost(listed, 3, rank);
		EXPECT_EQ(battle()->battleGetSpellCost(ordinary, attackerSideHero, 3), expectedMass);
	}
}

TEST_F(NewHorizonsHeroGrowthTest, WisdomAndAlliedMageReductionApplyInBattleOrder)
{
	if(!vstd::contains(LIBRARY->modh->getActiveMods(), GameConstants::NEW_HORIZONS_MOD_SCOPE))
		GTEST_SKIP() << "Requires the New Horizons content module";
	prepareCommands();
	const int wisdomID = SecondarySkill::decode("new-horizons:wisdom");
	ASSERT_GE(wisdomID, 0);
	attackerSideHero->setSecSkillLevel(SecondarySkill(wisdomID), MasteryLevel::EXPERT, ChangeValueMode::ABSOLUTE);
	const auto * ordinary = SpellID(SpellID::MAGIC_ARROW).toSpell();
	auto * mage = addStack(BattleSide::ATTACKER, CreatureID(CreatureID::decode("core:mage")), BattleHex(70), 1);
	ASSERT_NE(ordinary, nullptr);
	ASSERT_NE(mage, nullptr);
	const int listed = attackerSideHero->getListedSpellCost(ordinary);
	const int reduction = mage->valOfBonuses(BonusType::CHANGES_SPELL_COST_FOR_ALLY);
	ASSERT_GT(reduction, 0);
	const int wisdomCost = newHorizonsMagic::wisdomAdjustedCost(listed, 3, MasteryLevel::EXPERT);
	EXPECT_EQ(battle()->battleGetSpellCost(ordinary, attackerSideHero, 3), wisdomCost - reduction);
}

TEST_F(NewHorizonsHeroGrowthTest, AlliedMageReductionsUseTheStrongestUnitOnly)
{
	if(!vstd::contains(LIBRARY->modh->getActiveMods(), GameConstants::NEW_HORIZONS_MOD_SCOPE))
		GTEST_SKIP() << "Requires the New Horizons content module";
	prepareCommands();
	const auto * ordinary = SpellID(SpellID::CHAIN_LIGHTNING).toSpell();
	auto * mage = addStack(BattleSide::ATTACKER, CreatureID(CreatureID::decode("core:mage")), BattleHex(70), 1);
	auto * archMage = addStack(BattleSide::ATTACKER, CreatureID(CreatureID::decode("core:archMage")), BattleHex(80), 1);
	ASSERT_NE(ordinary, nullptr);
	ASSERT_NE(mage, nullptr);
	ASSERT_NE(archMage, nullptr);
	archMage->addNewBonus(std::make_shared<Bonus>(BonusDuration::PERMANENT,
		BonusType::CHANGES_SPELL_COST_FOR_ALLY, BonusSource::OTHER, 3, BonusSourceID()));
	const int mageReduction = mage->valOfBonuses(BonusType::CHANGES_SPELL_COST_FOR_ALLY);
	const int archMageReduction = archMage->valOfBonuses(BonusType::CHANGES_SPELL_COST_FOR_ALLY);
	ASSERT_GT(mageReduction, 0);
	ASSERT_GT(archMageReduction, mageReduction);
	const int listed = attackerSideHero->getListedSpellCost(ordinary);
	EXPECT_EQ(battle()->battleGetSpellCost(ordinary, attackerSideHero), listed - archMageReduction);
}

TEST_F(NewHorizonsHeroGrowthTest, OrdinarySpellCostNeverFallsBelowOneMana)
{
	if(!vstd::contains(LIBRARY->modh->getActiveMods(), GameConstants::NEW_HORIZONS_MOD_SCOPE))
		GTEST_SKIP() << "Requires the New Horizons content module";
	prepareCommands();
	const auto * ordinary = SpellID(SpellID::MAGIC_ARROW).toSpell();
	auto * mage = addStack(BattleSide::ATTACKER, CreatureID(CreatureID::decode("core:mage")), BattleHex(70), 1);
	ASSERT_NE(ordinary, nullptr);
	ASSERT_NE(mage, nullptr);
	mage->addNewBonus(std::make_shared<Bonus>(BonusDuration::PERMANENT,
		BonusType::CHANGES_SPELL_COST_FOR_ALLY, BonusSource::OTHER, 100, BonusSourceID()));
	EXPECT_EQ(battle()->battleGetSpellCost(ordinary, attackerSideHero), 1);
}

TEST_F(NewHorizonsHeroGrowthTest, FreeCreatureAbilityRetainsZeroManaCost)
{
	if(!vstd::contains(LIBRARY->modh->getActiveMods(), GameConstants::NEW_HORIZONS_MOD_SCOPE))
		GTEST_SKIP() << "Requires the New Horizons content module";
	prepareCommands();
	const auto * ability = SpellID(SpellID::STONE_GAZE).toSpell();
	auto * mage = addStack(BattleSide::ATTACKER, CreatureID(CreatureID::decode("core:mage")), BattleHex(70), 1);
	ASSERT_NE(ability, nullptr);
	ASSERT_NE(mage, nullptr);
	ASSERT_FALSE(ability->isCommonHeroSpell());
	mage->addNewBonus(std::make_shared<Bonus>(BonusDuration::PERMANENT,
		BonusType::CHANGES_SPELL_COST_FOR_ALLY, BonusSource::OTHER, 100, BonusSourceID()));
	EXPECT_EQ(battle()->battleGetSpellCost(ability, attackerSideHero), 0);
}

TEST_F(LegacySpellCostTest, OrdinarySpellCostCanStillReachZero)
{
	prepareCommands();
	const auto * ordinary = SpellID(SpellID::MAGIC_ARROW).toSpell();
	auto * mage = addStack(BattleSide::ATTACKER, CreatureID(CreatureID::decode("core:mage")), BattleHex(70), 1);
	ASSERT_NE(ordinary, nullptr);
	ASSERT_NE(mage, nullptr);
	mage->addNewBonus(std::make_shared<Bonus>(BonusDuration::PERMANENT,
		BonusType::CHANGES_SPELL_COST_FOR_ALLY, BonusSource::OTHER, 100, BonusSourceID()));
	EXPECT_FALSE(newHorizonsMagic::rulesActive(attackerSideHero->getMagicRules()));
	EXPECT_EQ(battle()->battleGetSpellCost(ordinary, attackerSideHero), 0);
}
