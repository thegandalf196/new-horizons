/*
 * NewHorizonsManaRegenerationArtifactTest.cpp, part of VCMI engine
 * Authors: listed in file AUTHORS in main folder
 * License: GNU General Public License v2.0 or later; see license.txt
 */
#include "StdInc.h"
#include "../../mock/GameHandlerTestServer.h"
#include "../../mock/TinyH3MBuilder.h"
#include "../../mock/TinyMapGameTest.h"
#include "../../../lib/GameLibrary.h"
#include "../../../lib/GameConstants.h"
#include "../../../lib/entities/artifact/CArtifact.h"
#include "../../../lib/entities/artifact/CArtifactInstance.h"
#include "../../../lib/mapObjects/CGHeroInstance.h"
#include "../../../lib/modding/CModHandler.h"
#include "../../../lib/networkPacks/ArtifactLocation.h"
#include "../../../lib/networkPacks/PacksForClient.h"
#include "../../../server/CGameHandler.h"
#ifdef ENABLE_NULLKILLER2_AI
#include "../../../AI/Nullkiller2/AIUtility.h"
#endif

namespace
{
constexpr std::array<const char *, 3> ITEMS = {
	"core:charmOfMana", "core:talismanOfMana", "core:mysticOrbOfMana"};
constexpr std::array<int, 3> RECOVERY = {3, 6, 9};

ArtifactID item(size_t index)
{
	return ArtifactID(ArtifactID::decode(ITEMS.at(index)));
}

class NewHorizonsManaRegenerationArtifactTest : public TinyMapGameTest
{
protected:
	void SetUp() override
	{
		TinyMapGameTest::SetUp();
		if(!vstd::contains(LIBRARY->modh->getActiveMods(), GameConstants::NEW_HORIZONS_MOD_SCOPE))
			GTEST_SKIP() << "Requires the New Horizons module";
	}
	CGHeroInstance * prepare(int knowledge, std::vector<std::pair<ArtifactPosition, ArtifactID>> equipped)
	{
		TinyH3M::TinyH3MBuilder builder(EMapFormat::SOD);
		builder.size(36, false).name("ManaRecovery").playerActive(PlayerColor(0)).playerActive(PlayerColor(1))
			.hero({5, 5, 0}, HeroTypeID(0), PlayerColor(0))
			.heroPrimary(0, 0, 0, knowledge).heroEquipped(std::move(equipped));
		startWithMap(std::move(builder));
		return findHeroAt({5, 5, 0});
	}
};
}

TEST_F(NewHorizonsManaRegenerationArtifactTest, EachItemAddsItsRecoveryToThatOfKnowledge)
{
	auto * hero = prepare(4, {{ArtifactPosition::MISC1, item(0)}, {ArtifactPosition::MISC2, item(1)}, {ArtifactPosition::MISC3, item(2)}});
	ASSERT_NE(hero, nullptr);
	ASSERT_EQ(hero->getPrimSkillLevel(PrimarySkill::KNOWLEDGE), 4);
	EXPECT_EQ(hero->manaRegain(), 4 + RECOVERY[0] + RECOVERY[1] + RECOVERY[2]);
	GameHandlerTestServer server(gameState(), PlayerColor(0));
	CGameHandler handler(server, gameState());
	handler.removeArtifact(ArtifactLocation(hero->id, ArtifactPosition::MISC3));
	EXPECT_EQ(hero->manaRegain(), 4 + RECOVERY[0] + RECOVERY[1]);
}

TEST_F(NewHorizonsManaRegenerationArtifactTest, NewTurnRestoresNormalManaAndLeavesTheBuffer)
{
	auto * hero = prepare(4, {{ArtifactPosition::MISC1, item(1)}});
	ASSERT_NE(hero, nullptr);
	SetMana empty(hero->id, SetMana::Operation::SET_NORMAL, 0);
	gameState()->apply(empty);
	ASSERT_TRUE(hero->grantBufferSpellPoints(7));
	GameHandlerTestServer server(gameState(), PlayerColor(0));
	CGameHandler handler(server, gameState());
	handler.onNewTurn();
	EXPECT_EQ(hero->getNormalSpellPoints(), 4 + RECOVERY[1]);
	EXPECT_EQ(hero->getBufferSpellPoints(), 7);
	SetMana almostFull(hero->id, SetMana::Operation::SET_NORMAL, hero->manaLimit() - 1);
	gameState()->apply(almostFull);
	EXPECT_EQ(hero->getManaNewTurn(), hero->manaLimit());
}

TEST_F(NewHorizonsManaRegenerationArtifactTest, AHeroWithoutKnowledgeGainsNoManaFromItems)
{
	auto * hero = prepare(0, {{ArtifactPosition::MISC1, item(2)}});
	ASSERT_NE(hero, nullptr);
	EXPECT_EQ(hero->manaLimit(), 0);
	EXPECT_EQ(hero->getManaNewTurn(), 0);
}

TEST_F(NewHorizonsManaRegenerationArtifactTest, WizardsWellRecoversHalfOfTheManaLimit)
{
	const auto * hero = prepare(8, {{ArtifactPosition::MISC1, ArtifactID(ArtifactID::decode("core:wizardsWell"))}});
	ASSERT_NE(hero, nullptr);
	EXPECT_EQ(hero->valOfBonuses(BonusType::MANA_PERCENTAGE_REGENERATION), 50);
	EXPECT_EQ(hero->manaLimit(), 80);
	EXPECT_EQ(hero->manaRegain(), 40);
}

#ifdef ENABLE_NULLKILLER2_AI
TEST_F(NewHorizonsManaRegenerationArtifactTest, AdventureAIValuesTheRecoveryOfTheItem)
{
	const auto * hero = prepare(8, {{ArtifactPosition::SPELLBOOK, ArtifactID::SPELLBOOK}, {ArtifactPosition::MISC1, item(0)}});
	ASSERT_NE(hero, nullptr);
	const auto * artifact = hero->getArt(ArtifactPosition::MISC1);
	ASSERT_NE(artifact, nullptr);
	EXPECT_EQ(NK2AI::getArtifactScoreForHero(hero, artifact), 1000 * RECOVERY[0]);
}
#endif
