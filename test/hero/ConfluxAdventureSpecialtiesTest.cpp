/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "../mock/TinyMapGameTest.h"
#include "../mock/GameHandlerTestServer.h"
#include "../../lib/CPlayerState.h"
#include "../../lib/bonuses/BonusSelector.h"
#include "../../lib/entities/hero/NewHorizonsConfluxAdventureSpecialties.h"
#include "../../lib/entities/hero/NewHorizonsHeroRules.h"
#include "../../lib/entities/hero/HeroStartingProjection.h"
#include "../../lib/spells/NewHorizonsSorceryRevision.h"
#include "../../lib/filesystem/ResourcePath.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/mapObjects/CGResource.h"
#include "../../lib/networkPacks/PacksForClient.h"
#include "../../lib/spells/CSpell.h"
#include "../../server/CGameHandler.h"
#include "../../server/battles/ConfluxVictoryRewards.h"

class ConfluxAdventureSpecialties : public TinyMapGameTest
{
protected:
	bool historical = false;
	/// Gelare's retired Wise Benefactor, as a capture made before 2026-12-08 holds it.
	bool retiredWiseBenefactor = false;
	void mapLoaded(CMap * loaded) override
	{
		TinyMapGameTest::mapLoaded(loaded);
		JsonNode rules(JsonPath::builtin("config/newHorizonsHeroes"));
		if(historical)
			for(const auto key : {"battleTested", "wiseBenefactor", "ancientTomes", "goldNose"})
				rules["revisedSpecialties"].Struct().erase(key);
		if(retiredWiseBenefactor)
		{
			rules["revisedSpecialties"].Struct().erase("ancientTomes");
			rules["revisedSpecialties"]["wiseBenefactor"]["goldPerSpellLevel"].Integer() = 250;
			rules["revisedSpecialties"]["wiseBenefactor"]["goldBonusPercentPerLevel"].Integer() = 5;
		}
		rules.setOverrideFlag(true);
		loaded->overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS, rules);
		loaded->overrideGameSetting(EGameSettings::MAGIC_NEW_HORIZONS, JsonNode(JsonPath::builtin("config/newHorizonsMagic")));
	}
	void prepare()
	{
		TinyH3M::TinyH3MBuilder builder(EMapFormat::SOD);
		builder.size(36).playerActive(PlayerColor(0)).playerActive(PlayerColor(1))
			.hero({5, 5, 0}, HeroTypeID(HeroTypeID::decode("core:brissa")), PlayerColor(0))
			.hero({10, 5, 0}, HeroTypeID(HeroTypeID::decode("core:gelare")), PlayerColor(0))
			.hero({15, 5, 0}, HeroTypeID(HeroTypeID::decode("core:grindan")), PlayerColor(0))
			.hero({29, 29, 0}, HeroTypeID(0), PlayerColor(1))
			.resource({10, 10, 0}, GameResID::GOLD, 10)
			.resource({12, 10, 0}, GameResID::GEMS, 3);
		startWithMap(std::move(builder));
	}
};

TEST_F(ConfluxAdventureSpecialties, CurrentBrissaPresentationAndStartingBookRetirePrototypeFocusAcrossSave)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	const auto * brissa = findHeroAt({5, 5, 0});
	ASSERT_NE(brissa, nullptr);
	const SpellID focus(SpellID::decode("new-horizons:focusMagic"));
	const SpellID lightning(SpellID::LIGHTNING_BOLT);
	const auto * type = brissa->getHeroType();
	EXPECT_TRUE(brissa->spellbookContainsSpell(lightning));
	EXPECT_FALSE(brissa->spellbookContainsSpell(focus));
	EXPECT_EQ(newHorizonsSorceryRevision::focusAdditionalRangedPercent(brissa, focus), 0);
	const auto projected = newHorizonsHeroes::projectStartingHero(*type,
		newHorizonsHeroes::startingHeroContext(gameState()->getSettings()));
	EXPECT_TRUE(projected.spells.contains(lightning));
	EXPECT_FALSE(projected.spells.contains(focus));
	const auto explicitPreview = newHorizonsHeroes::resolveSpecialtyPresentation(*type,
		brissa->getPrimaryGrowthRules(), brissa->getMagicRules(), std::nullopt);
	EXPECT_EQ(explicitPreview.name, "Battle-Tested");
	EXPECT_EQ(brissa->getSpecialtyPresentation().name, explicitPreview.name);
	EXPECT_NE(brissa->getSpecialtyPresentation().description.find("permanent Spell Power"), std::string::npos);
	EXPECT_EQ(brissa->getSpecialtyPresentation().spell, std::nullopt);
	CGameState restored;
	restored.preInit(LIBRARY);
	restored.loadFromMemory(gameState()->saveToMemory());
	const auto * decoded = restored.getHero(brissa->id);
	ASSERT_NE(decoded, nullptr);
	EXPECT_EQ(decoded->getSpecialtyPresentation().name, explicitPreview.name);
	EXPECT_TRUE(decoded->spellbookContainsSpell(lightning));
	EXPECT_FALSE(decoded->spellbookContainsSpell(focus));
	EXPECT_EQ(newHorizonsSorceryRevision::focusAdditionalRangedPercent(decoded, focus), 0);
}

TEST_F(ConfluxAdventureSpecialties, BattleTestedCapsEarnedPowerByCurrentLevelAndPreservesItAcrossSave)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	auto * brissa = findHeroAt({5, 5, 0});
	ASSERT_NE(brissa, nullptr);
	brissa->level = 1;
	const auto before = brissa->getPrimSkillLevel(PrimarySkill::SPELL_POWER);
	GameHandlerTestServer server(gameState(), PlayerColor(0));
	CGameHandler handler(server, gameState());
	for(int victory = 0; victory < 3; ++victory)
		newHorizonsConflux::grantBattleTested(handler, brissa);
	EXPECT_EQ(brissa->getBattleTestedSpellPower(), 2);
	EXPECT_EQ(brissa->getPrimSkillLevel(PrimarySkill::SPELL_POWER), before + 2);
	brissa->level = 2;
	newHorizonsConflux::grantBattleTested(handler, brissa);
	EXPECT_EQ(brissa->getBattleTestedSpellPower(), 3);
	EXPECT_EQ(brissa->getPrimSkillLevel(PrimarySkill::SPELL_POWER), before + 3);
	EXPECT_NO_THROW(brissa->applyBattleTestedSpellPower(3));
	EXPECT_THROW(brissa->applyBattleTestedSpellPower(2), std::runtime_error);
	CGameState restored;
	restored.preInit(LIBRARY);
	restored.loadFromMemory(gameState()->saveToMemory());
	const auto * decoded = restored.getHero(brissa->id);
	ASSERT_NE(decoded, nullptr);
	EXPECT_EQ(decoded->getBattleTestedSpellPower(), 3);
	EXPECT_EQ(decoded->getPrimSkillLevel(PrimarySkill::SPELL_POWER), before + 3);
}

TEST_F(ConfluxAdventureSpecialties, WiseBenefactorPaysNewDurableKnowledgeOnDayOneAndNeverDuplicates)
{
	retiredWiseBenefactor = true;
	ASSERT_NO_FATAL_FAILURE(prepare());
	auto * gelare = findHeroAt({10, 5, 0});
	ASSERT_NE(gelare, nullptr);
	gelare->level = 1;
	const SpellID spell(SpellID::MAGIC_ARROW);
	gelare->removeSpellFromSpellbook(spell);
	GameHandlerTestServer server(gameState(), PlayerColor(0));
	CGameHandler handler(server, gameState());
	handler.onNewTurn();
	ASSERT_EQ(gameState()->day, 1u);
	const auto before = gameState()->getPlayerState(PlayerColor(0))->resources[EGameResID::GOLD];
	handler.changeSpells(gelare, true, {spell});
	ASSERT_TRUE(gelare->spellbookContainsSpell(spell));
	const auto expected = 250 * gelare->getSpellLevel(spell.toSpell());
	EXPECT_EQ(gameState()->getPlayerState(PlayerColor(0))->resources[EGameResID::GOLD], before + expected);
	handler.changeSpells(gelare, true, {spell});
	EXPECT_EQ(gameState()->getPlayerState(PlayerColor(0))->resources[EGameResID::GOLD], before + expected);
	gelare->level = 2;
	EXPECT_EQ(newHorizonsHeroes::wiseBenefactorGold(gelare, *spell.toSpell()),
		250 * gelare->getSpellLevel(spell.toSpell()) * 105 / 100);
}

TEST_F(ConfluxAdventureSpecialties, GoldNoseSharesPileQuoteWithoutAffectingOtherResourcesOrOtherHeroes)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	auto * grindan = findHeroAt({15, 5, 0});
	auto * gelare = findHeroAt({10, 5, 0});
	auto * gold = expectAt<CGResource>({10, 10, 0});
	auto * gems = expectAt<CGResource>({12, 10, 0});
	ASSERT_TRUE(grindan && gelare && gold && gems);
	grindan->level = 1;
	EXPECT_EQ(newHorizonsHeroes::goldNoseBonusPermille(grindan), 500);
	EXPECT_EQ(gold->getVisitResources(grindan)[EGameResID::GOLD], gold->getVisitResources(nullptr)[EGameResID::GOLD] * 3 / 2);
	EXPECT_EQ(gems->getVisitResources(grindan), gems->getVisitResources(nullptr));
	EXPECT_EQ(newHorizonsHeroes::goldNoseBonusPermille(gelare), 0);
	grindan->level = 21;
	EXPECT_EQ(newHorizonsHeroes::goldNoseBonusPermille(grindan), 1000);
	ResourceSet base;
	base[EGameResID::GOLD] = 101;
	EXPECT_EQ(newHorizonsHeroes::goldNosePickup(base, base, grindan)[EGameResID::GOLD], 202);
}

TEST_F(ConfluxAdventureSpecialties, HistoricalCapturesKeepTheirOldIncomeAndNoPermanentProgression)
{
	historical = true;
	ASSERT_NO_FATAL_FAILURE(prepare());
	const auto * brissa = findHeroAt({5, 5, 0});
	const auto * gelare = findHeroAt({10, 5, 0});
	const auto * grindan = findHeroAt({15, 5, 0});
	ASSERT_TRUE(brissa && gelare && grindan);
	EXPECT_EQ(newHorizonsHeroes::battleTestedAward(*brissa), 0);
	EXPECT_EQ(newHorizonsHeroes::goldNoseBonusPermille(grindan), 0);
	EXPECT_EQ(newHorizonsHeroes::wiseBenefactorGold(gelare, *SpellID(SpellID::MAGIC_ARROW).toSpell()), 0);
	EXPECT_EQ(gelare->dailyIncome()[EGameResID::GOLD], 350);
	const auto specialtyGold = Selector::typeSubtype(BonusType::GENERATE_RESOURCE, BonusSubtypeID(GameResID(GameResID::GOLD)))
		.And(Selector::sourceTypeSel(BonusSource::HERO_SPECIAL));
	EXPECT_EQ(grindan->valOfBonuses(specialtyGold), 350);
	// This capture keeps Grindan's Basic Estates alongside the historical specialty.
	EXPECT_EQ(grindan->dailyIncome()[EGameResID::GOLD], 350 + 125);
}

TEST_F(ConfluxAdventureSpecialties, ForgedLearningRewardRejectsBeforeKnowledgeOrGoldChanges)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	auto * gelare = findHeroAt({10, 5, 0});
	ASSERT_NE(gelare, nullptr);
	const SpellID spell(SpellID::MAGIC_ARROW);
	gelare->removeSpellFromSpellbook(spell);
	const auto before = gameState()->getPlayerState(PlayerColor(0))->resources;
	ChangeSpells forged;
	forged.hid = gelare->id;
	forged.spells.insert(spell);
	forged.learningGoldReward = 1;
	EXPECT_THROW(gameState()->apply(forged), std::runtime_error);
	EXPECT_FALSE(gelare->spellbookContainsSpell(spell));
	EXPECT_EQ(gameState()->getPlayerState(PlayerColor(0))->resources, before);
}
