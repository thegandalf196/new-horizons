/*
 * NewHorizonsNecromancyAmplifierTest.cpp, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#include "StdInc.h"
#include "../../OriginalDataRequirement.h"
#include "../../HeroLevelUpTestReplies.h"

#include "../battles/BattleTestFixture.h"
#include "../../mock/GameHandlerTestServer.h"
#include "../../mock/TinyH3MBuilder.h"
#include "../../mock/TinyMapGameTest.h"

#include "../../../lib/GameConstants.h"
#include "../../../lib/IGameSettings.h"
#include "../../../lib/bonuses/Bonus.h"
#include "../../../lib/bonuses/BonusEnum.h"
#include "../../../lib/bonuses/BonusList.h"
#include "../../../lib/CSkillHandler.h"
#include "../../../lib/entities/hero/CHero.h"
#include "../../../lib/entities/hero/NewHorizonsNecromancy.h"
#include "../../../lib/filesystem/ResourcePath.h"
#include "../../../lib/mapObjects/CGHeroInstance.h"
#include "../../../lib/mapObjects/CGTownInstance.h"
#include "../../../lib/mapping/CMap.h"
#include "../../../lib/modding/CModHandler.h"
#include "../../../lib/serializer/CMemorySerializer.h"
#include "../../../server/CGameHandler.h"
#include "../../../server/battles/BattleProcessor.h"
#include "../../../server/queries/BattleQueries.h"
#include "../../../server/queries/QueriesProcessor.h"

#include <algorithm>
#include <utility>
#include <vector>

namespace newHorizonsNecromancyAmplifierTest
{

namespace
{
CreatureID creature(const char * id)
{
	return CreatureID(CreatureID::decode(id));
}

void configureNewHorizons(CMap * loaded)
{
	loaded->overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS,
		JsonNode(JsonPath::builtin("config/newHorizonsHeroes")));
	loaded->overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS_PERKS,
		JsonNode(JsonPath::builtin("config/newHorizonsPerks")));
	loaded->overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS_CAPABILITIES,
		JsonNode(JsonPath::builtin("config/newHorizonsCapabilities")));
}

class NewHorizonsNecromancyAmplifierVisitTest : public TinyMapGameTest
{
protected:
	void mapLoaded(CMap * loaded) override
	{
		TinyMapGameTest::mapLoaded(loaded);
		configureNewHorizons(loaded);
	}

	void SetUp() override
	{
		TinyMapGameTest::SetUp();
		if(!vstd::contains(LIBRARY->modh->getActiveMods(), GameConstants::NEW_HORIZONS_MOD_SCOPE))
			GTEST_SKIP() << "Requires the New Horizons module";
	}
};

/// The battle fixture keeps the Necromancer class in the saved hero profile and
/// makes player 0 a computer player, then uses the ordinary server building
/// and battle-result paths.
class NewHorizonsNecromancyAmplifierBattleTest : public BattleTestFixture
{
protected:
	void mapLoaded(CMap * loaded) override
	{
		TinyMapGameTest::mapLoaded(loaded);
		configureNewHorizons(loaded);
	}

	void configurePlayer(PlayerSettings & settings) const override
	{
		BattleTestFixture::configurePlayer(settings);
		if(settings.color == PlayerColor(0))
			settings.connectedPlayerIDs.clear();
	}

	void SetUp() override
	{
		BattleTestFixture::SetUp();
		if(!vstd::contains(LIBRARY->modh->getActiveMods(), GameConstants::NEW_HORIZONS_MOD_SCOPE))
			GTEST_SKIP() << "Requires the New Horizons module";

		const CreatureID token(0);
		TinyH3M::TinyH3MBuilder builder(EMapFormat::SOD);
		builder.size(36, false).name("NecromancyAmplifierBattle")
			.playerActive(PlayerColor(0))
			.playerActive(PlayerColor(1))
			.hero({5, 5, 0}, HeroTypeID(72), PlayerColor(0)).heroGarrison({{token, 1}})
			.hero({7, 7, 0}, HeroTypeID(1), PlayerColor(1)).heroGarrison({{token, 1}})
			.town({10, 10, 0}, FactionID::NECROPOLIS, PlayerColor(0)).townGarrison({});
		startWithMap(std::move(builder));

		server.gameState = gameState();
		gameHandler = std::make_shared<CGameHandler>(server, gameState());
		gameHandler->randomizer->setSeed(seed);
		attackerSideHero = findHeroByOwner(PlayerColor(0));
		defenderSideHero = findHeroByOwner(PlayerColor(1));
		ASSERT_NE(attackerSideHero, nullptr);
		ASSERT_NE(defenderSideHero, nullptr);
		makeNeutral(attackerSideHero);
		makeNeutral(defenderSideHero);
		gameHandler->onAdvInterfaceReady(PlayerColor(0));
		gameHandler->onAdvInterfaceReady(PlayerColor(1));
	}

	void makeNeutral(CGHeroInstance * hero)
	{
		for(const auto & bonus : hero->getHeroType()->specialty)
			hero->removeBonus(bonus);
		for(int i = 0; i < LIBRARY->skillh->size(); ++i)
			hero->setSecSkillLevel(SecondarySkill(i), 0, ChangeValueMode::ABSOLUTE);
		for(auto skill : {PrimarySkill::ATTACK, PrimarySkill::DEFENSE,
			PrimarySkill::SPELL_POWER, PrimarySkill::KNOWLEDGE})
			hero->setPrimarySkill(skill, 0, ChangeValueMode::ABSOLUTE);
	}

	int32_t armyCreatureCount(const CGHeroInstance & hero, CreatureID creatureId) const
	{
		int32_t total = 0;
		for(const auto & [slot, stack] : hero.Slots())
		{
			(void)slot;
			if(stack->getCreatureID() == creatureId)
				total += stack->getCount();
		}
		return total;
	}

	void resolveBattleDialogsAndProgression()
	{
		for(const auto player : {PlayerColor(0), PlayerColor(1)})
		{
			auto dialog = gameHandler->queries->topQuery(player);
			if(dialog && dialog->getType() == QueryType::BattleDialog)
			{
				ASSERT_TRUE(gameHandler->queryReply(dialog->queryID, 0, player));
			}
		}
		for(int remainingLevelUps = 10; remainingLevelUps > 0 && openChoice(*gameHandler, PlayerColor(0)); --remainingLevelUps)
			ASSERT_TRUE(answerOrdinaryLevelUp(*gameHandler, PlayerColor(0)));
		EXPECT_FALSE(hasOpenQuestion(*gameHandler, PlayerColor(0)));
	}

	/// One Necromancer Skeleton defeats 50 Pikemen; returns the Skeletons the
	/// computer winner holds once the battle and its level-ups are resolved.
	int32_t skeletonsAfterComputerVictory(bool ownAmplifier)
	{
		const int necromancyIndex = SecondarySkill::decode(newHorizonsNecromancy::SKILL_ID);
		EXPECT_GE(necromancyIndex, 0);
		gameHandler->levelUpHero(attackerSideHero, SecondarySkill(necromancyIndex));
		EXPECT_EQ(attackerSideHero->getSecSkillLevel(SecondarySkill(necromancyIndex)), MasteryLevel::BASIC);
		EXPECT_TRUE(attackerSideHero->usesNewHorizonsNecromancy());

		const auto towns = findAll<CGTownInstance>();
		EXPECT_EQ(towns.size(), 1u);
		if(towns.size() != 1u)
			return -1;
		auto * amplifier = towns.front();
		EXPECT_EQ(amplifier->getOwner(), attackerSideHero->getOwner());
		if(ownAmplifier)
		{
			EXPECT_TRUE(gameHandler->buildStructure(amplifier->id, BuildingID::SPECIAL_2, true));
		}
		EXPECT_EQ(attackerSideHero->getNewHorizonsNecromancyAmplifierBonusPercent(), ownAmplifier ? 10 : 0);
		EXPECT_FALSE(attackerSideHero->hasActivePerk(newHorizonsNecromancy::SKILL_ID,
			newHorizonsNecromancy::DARK_CONVERSION_ID));

		const auto skeleton = creature("core:skeleton");
		attackerSideHero->clearSlots();
		defenderSideHero->clearSlots();
		EXPECT_TRUE(attackerSideHero->setCreature(SlotID(0), skeleton, 1));
		EXPECT_TRUE(defenderSideHero->setCreature(SlotID(0), creature("core:pikeman"), 50));

		gameHandler->battles->startBattle(attackerSideHero, defenderSideHero);
		EXPECT_NE(gameState()->getBattle(PlayerColor(0)), nullptr);
		gameHandler->battles->cheatBattleVictory(PlayerColor(0));
		resolveBattleDialogsAndProgression();
		EXPECT_EQ(gameState()->getBattle(PlayerColor(0)), nullptr);
		EXPECT_EQ(attackerSideHero->getNewHorizonsNecromancyAmplifierBonusPercent(), ownAmplifier ? 10 : 0);
		return armyCreatureCount(*attackerSideHero, skeleton);
	}
};
}

using NewHorizonsNecromancyAmplifier = vcmiTestData::OriginalDataTest;

TEST_F(NewHorizonsNecromancyAmplifier, ResolverAddsPercentagePointsBeforeExactCasualtyFloor)
{
	const auto ordinary = newHorizonsNecromancy::resolve(1, 100, 0, false, false, false,
		true, true, 0, 0, 0, false, true, CreatureID::NONE, {}, {}, false, false, true, 0);
	const auto amplified = newHorizonsNecromancy::resolve(1, 100, 0, false, false, false,
		true, true, 0, 0, 0, false, true, CreatureID::NONE, {}, {}, false, false, true, 10);

	EXPECT_TRUE(ordinary.active);
	EXPECT_EQ(ordinary.eligibleCasualties, 100);
	EXPECT_EQ(ordinary.percentage, 10);
	EXPECT_EQ(ordinary.skeletonsOffered, 10);
	EXPECT_EQ(ordinary.skeletonsRaised, 10);
	EXPECT_TRUE(amplified.active);
	EXPECT_EQ(amplified.eligibleCasualties, 100);
	EXPECT_EQ(amplified.percentage, 20);
	EXPECT_EQ(amplified.skeletonsOffered, 20);
	EXPECT_EQ(amplified.skeletonsRaised, 20);
}

// Owner decision 2026-12-07: as in Shadow of Death / HotA, an owned Amplifier
// gives every hero of its owner +10 points, permanently, without stacking.
TEST_F(NewHorizonsNecromancyAmplifierVisitTest, OwnedAmplifierIsPermanentKingdomWideAndDoesNotStack)
{
	const CreatureID token(0);
	TinyH3M::TinyH3MBuilder builder(EMapFormat::SOD);
	builder.size(36, false).name("NecromancyAmplifierKingdom")
		.playerActive(PlayerColor(0))
		.playerActive(PlayerColor(1))
		.hero({5, 5, 0}, HeroTypeID(72), PlayerColor(0)).heroGarrison({{token, 1}})
		.hero({7, 5, 0}, HeroTypeID(73), PlayerColor(0)).heroGarrison({{token, 1}})
		.hero({9, 5, 0}, HeroTypeID(0), PlayerColor(0)).heroGarrison({{token, 1}})
		.town({15, 15, 0}, FactionID::NECROPOLIS, PlayerColor(0)).townGarrison({})
		.town({25, 15, 0}, FactionID::NECROPOLIS, PlayerColor(0)).townGarrison({});
	startWithMap(std::move(builder));

	auto * first = findHeroAt({5, 5, 0});
	auto * second = findHeroAt({7, 5, 0});
	auto * ordinaryHero = findHeroAt({9, 5, 0});
	ASSERT_TRUE(first && second && ordinaryHero);
	const auto towns = findAll<CGTownInstance>();
	ASSERT_EQ(towns.size(), 2u);
	auto * firstAmplifier = towns[0];
	auto * secondAmplifier = towns[1];
	EXPECT_FALSE(firstAmplifier->rewardableBuildings.contains(BuildingID::SPECIAL_2)); // no visit reward

	GameHandlerTestServer server(gameState(), PlayerColor(0));
	CGameHandler gameHandler(server, gameState());
	gameHandler.randomizer->setSeed(104);
	const int necromancyIndex = SecondarySkill::decode(newHorizonsNecromancy::SKILL_ID);
	ASSERT_GE(necromancyIndex, 0);
	const SecondarySkill necromancy(necromancyIndex);
	for(auto * hero : {first, second})
	{
		hero->setSecSkillLevel(necromancy, MasteryLevel::NONE, ChangeValueMode::ABSOLUTE);
		gameHandler.levelUpHero(hero, necromancy);
		ASSERT_TRUE(hero->usesNewHorizonsNecromancy());
		EXPECT_EQ(hero->getNewHorizonsNecromancyAmplifierBonusPercent(), 0);
	}
	const int32_t raiseBaseline = first->valOfBonuses(BonusType::UNDEAD_RAISE_PERCENTAGE);

	// Building one Amplifier reaches every owned hero without a visit.
	ASSERT_TRUE(gameHandler.buildStructure(firstAmplifier->id, BuildingID::SPECIAL_2, true));
	for(const auto * hero : {first, second})
		EXPECT_EQ(hero->getNewHorizonsNecromancyAmplifierBonusPercent(), 10);
	EXPECT_EQ(first->valOfBonuses(BonusType::UNDEAD_RAISE_PERCENTAGE), raiseBaseline + 10);
	EXPECT_EQ(ordinaryHero->getNewHorizonsNecromancyAmplifierBonusPercent(), 0);

	// A second Amplifier does not stack.
	ASSERT_TRUE(gameHandler.buildStructure(secondAmplifier->id, BuildingID::SPECIAL_2, true));
	EXPECT_EQ(first->getNewHorizonsNecromancyAmplifierBonusPercent(), 10);
	EXPECT_EQ(first->valOfBonuses(BonusType::UNDEAD_RAISE_PERCENTAGE), raiseBaseline + 10);

	// It is permanent and survives a save.
	for(int day = 0; day < 9; ++day)
		gameHandler.onNewTurn();
	EXPECT_EQ(second->getNewHorizonsNecromancyAmplifierBonusPercent(), 10);
	const auto saved = gameState()->saveToMemory();
	CGameState restored;
	restored.preInit(LIBRARY);
	restored.loadFromMemory(saved);
	ASSERT_NE(restored.getHero(second->id), nullptr);
	EXPECT_EQ(restored.getHero(second->id)->getNewHorizonsNecromancyAmplifierBonusPercent(), 10);

	// Losing one Amplifier keeps the other; losing both ends the effect.
	gameHandler.setOwner(firstAmplifier, PlayerColor(1));
	EXPECT_EQ(first->getNewHorizonsNecromancyAmplifierBonusPercent(), 10);
	gameHandler.setOwner(secondAmplifier, PlayerColor(1));
	EXPECT_EQ(first->getNewHorizonsNecromancyAmplifierBonusPercent(), 0);
	EXPECT_EQ(first->valOfBonuses(BonusType::UNDEAD_RAISE_PERCENTAGE), raiseBaseline);
}

// Basic Necromancy raises 10% of the 50 Pikemen (5); the owned Amplifier adds
// 10 points (20%, 10 Skeletons). The control battle pins the 5 extra Skeletons.
TEST_F(NewHorizonsNecromancyAmplifierBattleTest, ComputerWinnerUsesOwnedAmplifierInPostBattleRaising)
{
	EXPECT_EQ(skeletonsAfterComputerVictory(true), 1 + 10);
}

TEST_F(NewHorizonsNecromancyAmplifierBattleTest, ComputerWinnerWithoutAmplifierRaisesTheBaseShare)
{
	EXPECT_EQ(skeletonsAfterComputerVictory(false), 1 + 5);
}

namespace
{
/// Artifacts that raise more Skeletons, through an ordinary victory over 100 Pikemen.
class NewHorizonsNecromancyArtifactTest : public NewHorizonsNecromancyAmplifierBattleTest
{
protected:
	struct Worn
	{
		const char * artifact;
		ArtifactPosition slot;
	};
	const Worn amulet{"core:amuletOfTheUndertaker", ArtifactPosition::NECK};
	const Worn cowl{"core:vampiresCowl", ArtifactPosition::SHOULDERS};
	const Worn boots{"core:deadMansBoots", ArtifactPosition::FEET};
	const Worn cloak{"core:cloakOfTheUndeadKing", ArtifactPosition::SHOULDERS};

	/// 25 points from two single items; no item of the current set gives such points alone.
	void lendSinglePoints() const
	{
		for(const auto & [item, points] : {std::pair{amulet, 10}, std::pair{boots, 15}})
			attackerSideHero->addNewBonus(std::make_shared<Bonus>(BonusDuration::PERMANENT, BonusType::UNDEAD_RAISE_PERCENTAGE,
				BonusSource::ARTIFACT, points, BonusSourceID(ArtifactID(ArtifactID::decode(item.artifact)))));
	}

	/// Skeletons a hero with this rank of Necromancy (0: without the Skill) raises.
	int32_t raised(int rank, const std::vector<Worn> & equipment, bool amplifier = false)
	{
		const SecondarySkill necromancy(SecondarySkill::decode(newHorizonsNecromancy::SKILL_ID));
		attackerSideHero->setSecSkillLevel(necromancy, rank, ChangeValueMode::ABSOLUTE);
		for(const auto & worn : equipment)
			giveArtifact(attackerSideHero, ArtifactID(ArtifactID::decode(worn.artifact)), worn.slot);
		if(amplifier)
			EXPECT_TRUE(gameHandler->buildStructure(findAll<CGTownInstance>().front()->id, BuildingID::SPECIAL_2, true));
		const auto skeleton = creature("core:skeleton");
		attackerSideHero->clearSlots();
		defenderSideHero->clearSlots();
		EXPECT_TRUE(attackerSideHero->setCreature(SlotID(0), creature("core:angel"), 1));
		EXPECT_TRUE(defenderSideHero->setCreature(SlotID(0), creature("core:pikeman"), 100));
		gameHandler->battles->startBattle(attackerSideHero, defenderSideHero);
		gameHandler->battles->cheatBattleVictory(PlayerColor(0));
		resolveBattleDialogsAndProgression();
		EXPECT_EQ(gameState()->getBattle(PlayerColor(0)), nullptr);
		int32_t others = 0;
		for(const auto & [slot, stack] : attackerSideHero->Slots())
			if(stack->getCreatureID() != skeleton && stack->getCreatureID() != creature("core:angel"))
				others += stack->getCount();
		EXPECT_EQ(others, 0) << "Only Skeletons rise";
		return armyCreatureCount(*attackerSideHero, skeleton);
	}
};
}

TEST_F(NewHorizonsNecromancyArtifactTest, ThePartsOfTheCloakRaiseNoMoreSkeletons)
{
	EXPECT_EQ(raised(MasteryLevel::BASIC, {amulet, cowl, boots}), 10);
}

TEST_F(NewHorizonsNecromancyArtifactTest, ThePartsDoNothingForAHeroWithoutNecromancy)
{
	EXPECT_EQ(raised(MasteryLevel::NONE, {amulet, cowl, boots}), 0);
}

TEST_F(NewHorizonsNecromancyArtifactTest, SingleItemsTogetherAddAtMostFifteenPoints)
{
	lendSinglePoints();
	EXPECT_EQ(raised(MasteryLevel::BASIC, {}), 10 + 15);
}

TEST_F(NewHorizonsNecromancyArtifactTest, TheAmplifierCountsBesideTheArtifactLimit)
{
	lendSinglePoints();
	EXPECT_EQ(raised(MasteryLevel::BASIC, {}, true), 10 + 15 + 10);
}

TEST_F(NewHorizonsNecromancyArtifactTest, CloakOfTheUndeadKingAddsTenPoints)
{
	EXPECT_EQ(raised(MasteryLevel::EXPERT, {cloak}), 30 + 10);
}

TEST_F(NewHorizonsNecromancyArtifactTest, ALooseArtifactBesideTheCloakAddsNothing)
{
	EXPECT_EQ(raised(MasteryLevel::EXPERT, {cloak, amulet}), 30 + 10);
}

TEST_F(NewHorizonsNecromancyArtifactTest, CloakOfTheUndeadKingRaisesForAnyHeroAsBasicNecromancy)
{
	EXPECT_EQ(raised(MasteryLevel::NONE, {cloak}), 10 + 10);
}
}
