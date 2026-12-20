/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
// Quartermaster Skill, Supply, Tent perks and the Beta 12 load migration
// (claude-docs proposals/quartermaster-skill-20261130.md, sections 1, 2 and 4).
#include "StdInc.h"
#include "HeroCommandFixture.h"
#include "../../../lib/battle/CUnitState.h"
#include "../../../lib/battle/FirstAidTreatment.h"
#include "../../../lib/battle/NewHorizonsBallistaPerks.h"
#include "../../../lib/entities/hero/NewHorizonsPerkRules.h"
#include "../../../lib/entities/hero/NewHorizonsQuartermaster.h"
#include "../../../lib/gameState/CGameState.h"
#include "../../../lib/mapObjects/CGHeroInstance.h"
#include "../../../lib/modding/CModHandler.h"

namespace
{
constexpr auto QM_PERKS_WAR_MACHINES = "new-horizons:warMachines";
constexpr auto QM_PERKS_QUARTERMASTER = "new-horizons:quartermaster";

SecondarySkill quartermasterPerksSkill(const char * id)
{
	return SecondarySkill(SecondarySkill::decode(id));
}

class QuartermasterPerksTest : public HeroCommandFixture
{
protected:
	bool beta12Capture = false;
	void SetUp() override
	{
		useRevisedOrders = true;
		HeroCommandFixture::SetUp();
		if(!vstd::contains(LIBRARY->modh->getActiveMods(), GameConstants::NEW_HORIZONS_MOD_SCOPE))
			GTEST_SKIP() << "Requires curated New Horizons content";
	}
	void mapLoaded(CMap * loaded) override
	{
		HeroCommandFixture::mapLoaded(loaded);
		if(!beta12Capture)
			return;
		// A Beta 12 equipment-era world: Warcasting roster, War Machines with
		// Surgeon ... Triage, no Quartermaster marker, Skill or offer weights.
		JsonNode perks(JsonPath::builtin("config/newHorizonsPerks"));
		const JsonNode beta12(JsonPath::builtin("test/newHorizonsBeta12WarMachines"));
		perks.Struct().erase("quartermasterPolicy");
		perks["skills"].Struct().erase(QM_PERKS_QUARTERMASTER);
		perks["skills"][QM_PERKS_WAR_MACHINES] = beta12[QM_PERKS_WAR_MACHINES];
		perks.setOverrideFlag(true);
		loaded->overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS_PERKS, std::move(perks));
		JsonNode heroes(JsonPath::builtin("config/newHorizonsHeroes"));
		heroes.Struct().erase("quartermasterPolicy");
		for(auto & [heroClass, row] : heroes["skillOfferWeights"].Struct())
			row.Struct().erase(QM_PERKS_QUARTERMASTER);
		auto & starts = heroes["startingSkills"];
		for(const auto * hero : {"core:rion", "core:gem", "core:verdish", "new-horizons:vulnavia"})
		{
			auto & perk = starts["startingPerkProfiles"][hero].Vector().front();
			perk["skill"].String() = QM_PERKS_WAR_MACHINES;
			perk["perk"].String() = "new-horizons:warMachines.surgeon";
			for(auto & entry : starts["startingDevelopmentProfiles"][hero]["skills"].Vector())
				if(entry["skill"].String() == QM_PERKS_QUARTERMASTER)
					entry["skill"].String() = QM_PERKS_WAR_MACHINES;
		}
		heroes.setOverrideFlag(true);
		loaded->overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS, std::move(heroes));
	}
	CStack * tentOf(BattleSide side) const
	{
		for(const auto & stack : battle()->stacks)
			if(stack->unitSide() == side && stack->isFirstAidTent())
				return stack.get();
		return nullptr;
	}
};
}

// Section 1: +20/+40/+60 Supply; Basic grants direct Tent control; Siege stays with War Machines.
TEST_F(QuartermasterPerksTest, SupplyAndTentControlFollowQuartermasterRank)
{
	startGame();
	ASSERT_TRUE(newHorizonsQuartermaster::usesSupply(attackerSideHero));
	attackerSideHero->setSecSkillLevel(quartermasterPerksSkill(QM_PERKS_QUARTERMASTER), MasteryLevel::ADVANCED, ChangeValueMode::ABSOLUTE);
	const auto capabilities = attackerSideHero->getSiegeCapabilities();
	ASSERT_TRUE(capabilities.has_value());
	EXPECT_EQ(capabilities->quartermasterRank, 2);
	EXPECT_EQ(capabilities->supplyRating, 40);
	EXPECT_EQ(capabilities->firstAidControlChance, 100);
	EXPECT_EQ(capabilities->ballistaControlChance, 0);
	EXPECT_EQ(capabilities->siegeRating, 0);
	EXPECT_EQ(newHorizonsEquipment::tentScaling(attackerSideHero), 40);
	attackerSideHero->setSecSkillLevel(quartermasterPerksSkill(QM_PERKS_WAR_MACHINES), MasteryLevel::EXPERT, ChangeValueMode::ABSOLUTE);
	EXPECT_EQ(attackerSideHero->getSiegeCapabilities()->siegeRating, 60);
	EXPECT_EQ(newHorizonsEquipment::tentScaling(attackerSideHero), 40);
	// Mana Bolts reads Siege: 2 + floor(S / 20).
	EXPECT_EQ(newHorizonsBallistaPerks::manaBoltsRecovery(attackerSideHero), 5);
}

// Section 2: Swift Orderlies (Initiative 5 -> 8) and Reinforced Pavilion (two more hit markers).
TEST_F(QuartermasterPerksTest, TentPerksRaiseInitiativeAndHealth)
{
	startGame();
	for(auto * hero : {attackerSideHero, defenderSideHero})
	{
		hero->setSecSkillLevel(quartermasterPerksSkill(QM_PERKS_QUARTERMASTER), MasteryLevel::BASIC, ChangeValueMode::ABSOLUTE);
		hero->applyPerkSelection({QM_PERKS_QUARTERMASTER, hero == attackerSideHero
			? "new-horizons:quartermaster.swiftOrderlies" : "new-horizons:quartermaster.reinforcedPavilion"});
		giveArtifact(hero, ArtifactID::FIRST_AID_TENT, ArtifactPosition::MACH3);
	}
	startBattle();
	const auto * swift = tentOf(BattleSide::ATTACKER);
	const auto * reinforced = tentOf(BattleSide::DEFENDER);
	ASSERT_NE(swift, nullptr);
	ASSERT_NE(reinforced, nullptr);
	EXPECT_EQ(swift->getInitiative(), reinforced->getInitiative() + 3);
	EXPECT_EQ(swift->getMaxHealth(), 6); // 4 + 2 per full 20 Supply
	EXPECT_EQ(reinforced->getMaxHealth(), swift->getMaxHealth() + 2);
	EXPECT_EQ(reinforced->getAvailableHealth(), reinforced->getMaxHealth());
}

// Section 4: a Beta 12 capture adopts the roster on load. The moved perks follow the
// hero at their Quartermaster tier; of two at one tier the earliest stays; a perk
// above an empty lower tier is refunded (strict progression saves only legal
// prefixes) and its tier reopens; War Machines keeps its rank.
TEST_F(QuartermasterPerksTest, Beta12CaptureMigratesPerksAndKeepsWarMachinesRank)
{
	beta12Capture = true;
	startGame();
	ASSERT_FALSE(newHorizonsHeroes::usesQuartermasterPolicy(gameState()->getHeroPerkRules()));
	ASSERT_FALSE(newHorizonsQuartermaster::usesSupply(attackerSideHero));
	for(auto * hero : {attackerSideHero, defenderSideHero})
		hero->setSecSkillLevel(quartermasterPerksSkill(QM_PERKS_WAR_MACHINES), MasteryLevel::ADVANCED, ChangeValueMode::ABSOLUTE);
	// Beta 12 War Machines: Surgeon and Quartermaster are Basic, Battlefield Medic Advanced.
	attackerSideHero->applyPerkSelection({QM_PERKS_WAR_MACHINES, "new-horizons:warMachines.surgeon"});
	attackerSideHero->applyPerkSelection({QM_PERKS_WAR_MACHINES, "new-horizons:warMachines.battlefieldMedic"});
	defenderSideHero->applyPerkSelection({QM_PERKS_WAR_MACHINES, "new-horizons:warMachines.quartermaster"});
	defenderSideHero->applyPerkSelection({QM_PERKS_WAR_MACHINES, "new-horizons:warMachines.battlefieldMedic"});
	ASSERT_TRUE(newHorizonsQuartermaster::hasPerk(defenderSideHero, newHorizonsQuartermaster::Perk::SpareParts));
	ASSERT_TRUE(newHorizonsQuartermaster::hasPerk(attackerSideHero, newHorizonsQuartermaster::Perk::QuartermastersContacts));
	// Older captures project Supply from Siege.
	EXPECT_EQ(attackerSideHero->getSiegeCapabilities()->supplyRating, 40);

	gameState()->migrateQuartermasterRoster(JsonNode(JsonPath::builtin("config/newHorizonsPerks")),
		JsonNode(JsonPath::builtin("config/newHorizonsHeroes")));

	EXPECT_TRUE(newHorizonsHeroes::usesQuartermasterPolicy(gameState()->getHeroPerkRules()));
	for(auto * hero : {attackerSideHero, defenderSideHero})
	{
		EXPECT_TRUE(newHorizonsHeroes::usesQuartermasterPolicy(hero->getPerkState().getRules()));
		EXPECT_TRUE(newHorizonsQuartermaster::usesSupply(hero));
		EXPECT_EQ(hero->getPerkSkillRank(QM_PERKS_WAR_MACHINES), MasteryLevel::ADVANCED);
		EXPECT_EQ(hero->getPerkSkillRank(QM_PERKS_QUARTERMASTER), MasteryLevel::ADVANCED);
		EXPECT_FALSE(hero->getPerkState().hasPerkForTier(QM_PERKS_WAR_MACHINES, 1));
		EXPECT_FALSE(hero->getPerkState().hasPerkForTier(QM_PERKS_WAR_MACHINES, 2));
		EXPECT_EQ(hero->getSiegeCapabilities()->supplyRating, 40);
		EXPECT_EQ(hero->getSiegeCapabilities()->siegeRating, 40);
		EXPECT_NO_THROW(hero->getPerkState().validate());
	}
	// Surgeon (Basic) and Battlefield Medic (Advanced) form a legal Quartermaster prefix.
	EXPECT_TRUE(attackerSideHero->hasActivePerk(QM_PERKS_QUARTERMASTER, "new-horizons:quartermaster.surgeon"));
	EXPECT_TRUE(attackerSideHero->hasActivePerk(QM_PERKS_QUARTERMASTER, "new-horizons:quartermaster.battlefieldMedic"));
	// Ready Reserves is now Advanced: with no Basic Quartermaster perk it and the second
	// Advanced perk are refunded, and the hero keeps Advanced Quartermaster to choose again.
	EXPECT_FALSE(defenderSideHero->hasActivePerk(QM_PERKS_QUARTERMASTER, "new-horizons:quartermaster.readyReserves"));
	EXPECT_FALSE(defenderSideHero->hasActivePerk(QM_PERKS_QUARTERMASTER, "new-horizons:quartermaster.battlefieldMedic"));
	EXPECT_FALSE(defenderSideHero->getPerkState().hasPerkForTier(QM_PERKS_QUARTERMASTER, 1));
}
