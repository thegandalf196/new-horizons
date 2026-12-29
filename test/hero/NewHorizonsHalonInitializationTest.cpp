/*
 * NewHorizonsHalonInitializationTest.cpp, part of VCMI
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#include "StdInc.h"

#include "../mock/TinyH3MBuilder.h"
#include "../mock/TinyMapGameTest.h"

#include "../../lib/GameConstants.h"
#include "../../lib/StartInfo.h"
#include "../../lib/bonuses/BonusEnum.h"
#include "../../lib/callback/GameRandomizer.h"
#include "../../lib/entities/hero/CHero.h"
#include "../../lib/entities/hero/CHeroClass.h"
#include "../../lib/entities/hero/NewHorizonsHeroRules.h"
#include "../../lib/entities/hero/NewHorizonsLeadership.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/modding/CModHandler.h"
#include "../../lib/spells/CSpell.h"
#include "../../lib/spells/NewHorizonsMagic.h"
#include "../../lib/spells/NewHorizonsMetamagicDoubleCast.h"
#include "../../lib/nativeRules/CompiledMetamagicRules.h"
#include "../../lib/spells/NewHorizonsSpellAvailability.h"

namespace
{
SecondarySkill scopedSkill(const char * identifier)
{
	return SecondarySkill(SecondarySkill::decode(identifier));
}
}

class NewHorizonsHalonInitializationTest : public TinyMapGameTest
{
protected:
	void SetUp() override
	{
		TinyMapGameTest::SetUp();
		if(!vstd::contains(LIBRARY->modh->getActiveMods(), GameConstants::NEW_HORIZONS_MOD_SCOPE))
			GTEST_SKIP() << "Requires the New Horizons module";
	}

	void configurePlayer(PlayerSettings & settings) const override
	{
		// Random starting artifacts can change the hero statistics under test.
		settings.bonus = PlayerStartingBonus::GOLD;
	}

	void mapLoaded(CMap * loaded) override
	{
		TinyMapGameTest::mapLoaded(loaded);
		loaded->overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS,
			JsonNode(JsonPath::builtin("config/newHorizonsHeroes")));
		loaded->overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS_CAPABILITIES,
			JsonNode(JsonPath::builtin("config/newHorizonsCapabilities")));
		loaded->overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS_PERKS,
			JsonNode(JsonPath::builtin("config/newHorizonsPerks")));
		loaded->overrideGameSetting(EGameSettings::MAGIC_NEW_HORIZONS,
			JsonNode(JsonPath::builtin("config/newHorizonsMagic")));
	}
};

TEST_F(NewHorizonsHalonInitializationTest, FreshHalonUsesSpellweaverWithFormulaReserveFromHisAuthoredProfile)
{
	TinyH3M::TinyH3MBuilder builder(EMapFormat::SOD);
	builder.size(36, false).playerActive(PlayerColor(0))
		.hero({5, 5, 0}, HeroTypeID(HeroTypeID::decode("core:halon")), PlayerColor(0));
	startWithMap(std::move(builder));

	const auto * halon = findHeroAt({5, 5, 0});
	ASSERT_NE(halon, nullptr);

	// The authored starting-development profile replaces the hero type's
	// Metamagic + Spellcraft default with Metamagic + Warcasting and one perk.
	const auto metamagic = scopedSkill("new-horizons:metamagic");
	ASSERT_EQ(halon->secSkills.size(), 2u);
	EXPECT_EQ(halon->getSecSkillLevel(metamagic), MasteryLevel::BASIC);
	EXPECT_EQ(halon->getSecSkillLevel(scopedSkill("new-horizons:warcasting")), MasteryLevel::BASIC);
	EXPECT_EQ(halon->getSecSkillLevel(scopedSkill("new-horizons:spellcraft")), MasteryLevel::NONE);
	ASSERT_EQ(halon->getPerkState().getSelected().size(), 1u);
	EXPECT_TRUE(halon->hasActivePerk("new-horizons:metamagic", "new-horizons:metamagic.formulaRecovery"));
	EXPECT_FALSE(halon->hasActivePerk("new-horizons:metamagic", "new-horizons:metamagic.unravelingMagic"));
	EXPECT_EQ(halon->getSecSkillLevel(SecondarySkill::WISDOM), MasteryLevel::NONE);
	EXPECT_EQ(halon->getSecSkillLevel(SecondarySkill::MYSTICISM), MasteryLevel::NONE);

	// Spellweaver is selected by original Hero identity, not a resource or action bonus.
	EXPECT_TRUE(halon->getHeroType()->specialty.empty());
	for(const auto & bonus : halon->getExportedBonusList())
		EXPECT_NE(bonus->source, BonusSource::HERO_SPECIAL);
	const auto policy = newHorizonsMetamagic::doubleCastPolicy(halon->getPerkState().getRules());
	ASSERT_TRUE(policy);
	EXPECT_EQ(policy->halonAdditionalUses, 1);
	const auto * rules = nativeRules::metamagicRules(halon);
	ASSERT_NE(rules, nullptr);
	ASSERT_TRUE(rules->isHalon(halon->getHeroTypeID()));
	const auto perks = nativeRules::doubleCastPerks(halon);
	EXPECT_EQ(perks, nativeRules::doubleCastPerkBit(nativeRules::DoubleCastPerk::FormulaReserve));
	EXPECT_EQ(rules->maxUses(nativeRules::metamagicSkillRank(halon), perks, true), 2);
	EXPECT_EQ(rules->maxUses(MasteryLevel::BASIC, perks, false), 1);
	EXPECT_EQ(rules->formulaReserveMana(perks), 2);
	EXPECT_EQ(halon->getHeroType()->getSpecialtyNameTranslated(), "Spellweaver");
	EXPECT_EQ(halon->getHeroType()->getSpecialtyDescriptionTranslated(),
		"Halon has one additional Metamagic use per combat: 2 at Basic, 3 at Advanced and 4 at Expert.");
}

TEST_F(NewHorizonsHalonInitializationTest, FreshBrissaUsesLightningBoltAndSoftLeadershipWithoutSlotLocks)
{
	TinyH3M::TinyH3MBuilder builder(EMapFormat::SOD);
	builder.size(36, false).playerActive(PlayerColor(0))
		.hero({5, 5, 0}, HeroTypeID(HeroTypeID::decode("core:brissa")), PlayerColor(0));
	startWithMap(std::move(builder));

	const auto * brissa = findHeroAt({5, 5, 0});
	ASSERT_NE(brissa, nullptr);
	const SpellID focusMagic(SpellID::decode("new-horizons:focusMagic"));
	ASSERT_TRUE(focusMagic.hasValue());
	EXPECT_FALSE(brissa->spellbookContainsSpell(focusMagic));
	EXPECT_TRUE(brissa->spellbookContainsSpell(SpellID(SpellID::LIGHTNING_BOLT)));
	EXPECT_FALSE(brissa->spellbookContainsSpell(SpellID(SpellID::HASTE)));
	EXPECT_FALSE(newHorizonsMagic::spellAllowedByHeroRoster(brissa->getMagicRules(), SpellID(SpellID::HASTE)));
	EXPECT_EQ(brissa->getNonDamageSpellSpecialtyBonusPercent(focusMagic), 0);
	const auto specialty = brissa->getSpecialtyPresentation();
	EXPECT_FALSE(specialty.spell);
	EXPECT_EQ(specialty.name, "Rising Power");
	EXPECT_NE(specialty.description.find("+1 Spell Power every 4 levels"), std::string::npos);
	EXPECT_EQ(brissa->getSecSkillLevel(scopedSkill("new-horizons:elementalRebirth")), MasteryLevel::BASIC);
	EXPECT_EQ(brissa->getSecSkillLevel(scopedSkill("new-horizons:natureMagic")), MasteryLevel::NONE);
	EXPECT_EQ(brissa->getSecSkillLevel(scopedSkill("new-horizons:havocMagic")), MasteryLevel::BASIC);
	EXPECT_EQ(brissa->getSecSkillLevel(scopedSkill("new-horizons:sorceryMagic")), MasteryLevel::NONE);
	ASSERT_EQ(brissa->secSkills.size(), 2u);
	EXPECT_FALSE(brissa->hasActivePerk("new-horizons:natureMagic", "new-horizons:natureMagic.rootcaller"));
	EXPECT_EQ(brissa->getPerkState().getSelected().size(), 1u);
	EXPECT_TRUE(brissa->hasActivePerk("new-horizons:havocMagic", "new-horizons:havocMagic.stormcaller"));
	EXPECT_FALSE(brissa->getPerkState().hasPerkForTier("new-horizons:elementalRebirth", 1));
	EXPECT_EQ(brissa->getSecSkillLevel(SecondarySkill::WISDOM), MasteryLevel::NONE);
	EXPECT_EQ(brissa->getSecSkillLevel(SecondarySkill::AIR_MAGIC), MasteryLevel::NONE);
	ASSERT_EQ(brissa->getCapabilityRules()["rulesetVersion"].Integer(), 7);

	for(const auto & [slot, stack] : brissa->Slots())
	{
		(void)slot;
		EXPECT_FALSE(brissa->getLeadershipSlotCapacity(stack->getCreatureID()));
		EXPECT_GT(newHorizonsHeroes::stackFullEfficiencyCapacity(brissa, stack->getCreatureID()), 0);
		EXPECT_EQ(newHorizonsHeroes::commandArmySlotEligibility(brissa, SlotID(6), stack->getCreatureID()),
			newHorizonsHeroes::CommandPlacementError::NONE);
	}
}

TEST_F(NewHorizonsHalonInitializationTest, FreshSolmyrUsesLightningBoltAndStormcaller)
{
	TinyH3M::TinyH3MBuilder builder(EMapFormat::SOD);
	builder.size(36, false).playerActive(PlayerColor(0))
		.hero({5, 5, 0}, HeroTypeID(HeroTypeID::decode("core:solmyr")), PlayerColor(0));
	startWithMap(std::move(builder));

	const auto * solmyr = findHeroAt({5, 5, 0});
	ASSERT_NE(solmyr, nullptr);
	EXPECT_EQ(solmyr->getHeroClass()->getJsonKey(), "core:wizard");
	EXPECT_EQ(solmyr->getHeroClass()->getNameTranslated(), "Wizard");

	const auto metamagic = scopedSkill("new-horizons:metamagic");
	const auto havoc = scopedSkill("new-horizons:havocMagic");
	ASSERT_EQ(solmyr->secSkills.size(), 2u);
	EXPECT_EQ(solmyr->getSecSkillLevel(metamagic), MasteryLevel::BASIC);
	EXPECT_EQ(solmyr->getSecSkillLevel(havoc), MasteryLevel::BASIC);
	EXPECT_EQ(solmyr->getSecSkillLevel(SecondarySkill::WISDOM), MasteryLevel::NONE);
	EXPECT_EQ(solmyr->getSecSkillLevel(SecondarySkill::SORCERY), MasteryLevel::NONE);

	const SpellID masterChainLightning = SpellID::decode("new-horizons:masterChainLightning");
	const SpellID regularChainLightning(SpellID::CHAIN_LIGHTNING);
	const SpellID lightning(SpellID::LIGHTNING_BOLT);
	ASSERT_TRUE(masterChainLightning.hasValue());
	EXPECT_TRUE(solmyr->spellbookContainsSpell(lightning));
	EXPECT_FALSE(solmyr->spellbookContainsSpell(masterChainLightning));
	EXPECT_FALSE(solmyr->spellbookContainsSpell(regularChainLightning));
	EXPECT_TRUE(solmyr->canCastThisSpell(lightning.toSpell()));
	EXPECT_FALSE(solmyr->canCastThisSpell(masterChainLightning.toSpell()));
	EXPECT_FALSE(solmyr->canCastThisSpell(regularChainLightning.toSpell()));
	EXPECT_FALSE(solmyr->getSourcesForSpell(lightning).empty());
	EXPECT_TRUE(solmyr->getSourcesForSpell(masterChainLightning).empty());
	EXPECT_TRUE(solmyr->getSourcesForSpell(regularChainLightning).empty());
	EXPECT_FALSE(solmyr->canLearnSpell(regularChainLightning.toSpell(), true));

	EXPECT_TRUE(solmyr->hasActivePerk("new-horizons:havocMagic",
		"new-horizons:havocMagic.stormcaller"));
	EXPECT_EQ(solmyr->valOfBonuses(BonusType::SPECIAL_SPELL_SCALING,
		BonusSubtypeID(masterChainLightning)), 0);
	EXPECT_EQ(solmyr->getPerkState().getSelected().size(), 1u);
	EXPECT_FALSE(solmyr->getPerkState().hasPerkForTier("new-horizons:metamagic", 1));
	EXPECT_EQ(solmyr->getHeroType()->getSpecialtyNameTranslated(), "Master Chain Lightning");
	EXPECT_EQ(solmyr->getHeroType()->getSpecialtyTooltipTranslated(), "Master Chain Lightning");

	const auto & rules = solmyr->getMagicRules();
	EXPECT_EQ(newHorizonsMagic::spellCost(rules, masterChainLightning, 0),
		newHorizonsMagic::spellCost(rules, regularChainLightning, 0));
	const auto masterFormula = newHorizonsMagic::spellDirectDamage(
		rules, masterChainLightning.toSpell()->getJsonKey());
	const auto regularFormula = newHorizonsMagic::spellDirectDamage(
		rules, regularChainLightning.toSpell()->getJsonKey());
	ASSERT_TRUE(masterFormula);
	ASSERT_TRUE(regularFormula);
	EXPECT_EQ(*masterFormula, *regularFormula);
}

TEST_F(NewHorizonsHalonInitializationTest, FormerAlchemistClassIsPresentedAsBattleMage)
{
	TinyH3M::TinyH3MBuilder builder(EMapFormat::SOD);
	builder.size(36, false).playerActive(PlayerColor(0))
		.hero({5, 5, 0}, HeroTypeID(HeroTypeID::decode("core:fafner")), PlayerColor(0));
	startWithMap(std::move(builder));

	const auto * fafner = findHeroAt({5, 5, 0});
	ASSERT_NE(fafner, nullptr);
	EXPECT_EQ(fafner->getHeroClass()->getJsonKey(), "core:alchemist");
	EXPECT_EQ(fafner->getHeroClass()->getNameTranslated(), "Battle Mage");
}

TEST_F(NewHorizonsHalonInitializationTest, FormerPlaneswalkerClassIsPresentedAsAvatar)
{
	TinyH3M::TinyH3MBuilder builder(EMapFormat::SOD);
	builder.size(36, false).playerActive(PlayerColor(0))
		.hero({5, 5, 0}, HeroTypeID(HeroTypeID::decode("core:pasis")), PlayerColor(0));
	startWithMap(std::move(builder));

	const auto * veyra = findHeroAt({5, 5, 0});
	ASSERT_NE(veyra, nullptr);
	EXPECT_EQ(veyra->getHeroClass()->getJsonKey(), "core:planeswalker");
	EXPECT_EQ(veyra->getHeroClass()->getNameTranslated(), "Avatar");
}

TEST_F(NewHorizonsHalonInitializationTest, MasterChainLightningDescriptionTracksCurrentHeroLevel)
{
	TinyH3M::TinyH3MBuilder builder(EMapFormat::SOD);
	builder.size(36, false).playerActive(PlayerColor(0))
		.hero({5, 5, 0}, HeroTypeID(HeroTypeID::decode("core:solmyr")), PlayerColor(0));
	startWithMap(std::move(builder));

	auto * solmyr = findHeroAt({5, 5, 0});
	ASSERT_NE(solmyr, nullptr);
	const SpellID masterChainLightning = SpellID::decode("new-horizons:masterChainLightning");
	ASSERT_TRUE(masterChainLightning.hasValue());

	solmyr->level = 1;
	EXPECT_EQ(newHorizonsMagic::masterChainLightningRetentionPercent(solmyr->level), 76);
	const auto levelOne = newHorizonsMagic::spellDescriptionForHero(
		solmyr, masterChainLightning.toSpell(), 0);
	EXPECT_NE(levelOne.find("Current retention: 76%"), std::string::npos);

	solmyr->level = 12;
	EXPECT_EQ(newHorizonsMagic::masterChainLightningRetentionPercent(solmyr->level), 87);
	const auto levelTwelve = newHorizonsMagic::spellDescriptionForHero(
		solmyr, masterChainLightning.toSpell(), 0);
	EXPECT_NE(levelTwelve.find("Current retention: 87%"), std::string::npos);
	EXPECT_EQ(levelTwelve.find("Current retention: 76%"), std::string::npos);

	solmyr->level = 99;
	EXPECT_EQ(newHorizonsMagic::masterChainLightningRetentionPercent(solmyr->level), 90);
	const auto capped = newHorizonsMagic::spellDescriptionForHero(
		solmyr, masterChainLightning.toSpell(), 0);
	EXPECT_NE(capped.find("Current retention: 90%"), std::string::npos);
	EXPECT_EQ(capped.find("Current retention: 176%"), std::string::npos);
}
