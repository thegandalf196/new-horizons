/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "CastleSpecialtyFixture.h"
#include "../../../lib/CPlayerState.h"
#include "../../../lib/battle/MetamagicDoubleCast.h"
#include "../../../lib/battle/NewHorizonsHeroLuck.h"
#include "../../../lib/entities/hero/NewHorizonsDungeonSpecialties.h"
#include "../../../lib/serializer/CMemorySerializer.h"
#include "../../../server/battles/BattleDungeonRewards.h"
#include "../../../server/queries/BattleQueries.h"
#include "../../../server/queries/QueriesProcessor.h"
#include <limits>

namespace
{
class SephinrothRewardTest : public CastleSpecialtyTest, public testing::WithParamInterface<BattleSide>
{
protected:
	void mapLoaded(CMap * map) override
	{
		CastleSpecialtyTest::mapLoaded(map);
		JsonNode chance;
		chance.Vector().assign(4, JsonNode(100));
		map->overrideGameSetting(EGameSettings::COMBAT_GOOD_LUCK_CHANCE, chance);
		map->overrideGameSetting(EGameSettings::COMBAT_LUCK_DICE_SIZE, JsonNode(100));
		map->overrideGameSetting(EGameSettings::COMBAT_LUCK_BIAS, JsonNode(0));
	}

	void prepare()
	{
		ASSERT_NO_FATAL_FAILURE(specialist("core:sephinroth", 21, false));
		ASSERT_NO_FATAL_FAILURE(selectPerk(attackerSideHero, "new-horizons:luck",
			"new-horizons:luck.fortuneSFavor", MasteryLevel::BASIC));
		ASSERT_NO_FATAL_FAILURE(selectPerk(attackerSideHero, "new-horizons:luck",
			"new-horizons:luck.gambler", MasteryLevel::ADVANCED));
		ASSERT_TRUE(newHorizonsHeroLuck::hasErraticMana(attackerSideHero));
		attackerSideHero->addNewBonus(std::make_shared<Bonus>(BonusDuration::ONE_BATTLE,
			BonusType::LUCK, BonusSource::OTHER, 1 - attackerSideHero->luckVal(), BonusSourceID()));
		ASSERT_GT(attackerSideHero->luckVal(), 0);
		ASSERT_NO_FATAL_FAILURE(book(attackerSideHero, SpellID::METEOR_SHOWER, "new-horizons:havocMagic"));
		attackerSideHero->addSpellToSpellbook(SpellID::SLOW);
		attackerSideHero->setSecSkillLevel(SecondarySkill(SecondarySkill::decode("new-horizons:sorcery")),
			MasteryLevel::BASIC, ChangeValueMode::ABSOLUTE);
		attackerSideHero->setSecSkillLevel(SecondarySkill(SecondarySkill::decode("new-horizons:metamagic")),
			MasteryLevel::BASIC, ChangeValueMode::ABSOLUTE);
		attackerSideHero->setPrimarySkill(PrimarySkill::KNOWLEDGE, 100, ChangeValueMode::ABSOLUTE);
		attackerSideHero->initializeSpellPoints(attackerSideHero->manaLimit(), 20);
		ASSERT_NO_FATAL_FAILURE(emptyField());
		ally = place(BattleSide::ATTACKER, "core:pikeman", BattleHex(1, 5), 100, 1000);
		victim = place(BattleSide::DEFENDER, "core:halberdier", BattleHex(10, 5), 1000, 100);
		ASSERT_TRUE(ally && victim);
		ASSERT_NO_FATAL_FAILURE(beginCombat());
		ASSERT_NO_FATAL_FAILURE(activate(ally));
		server.casts.clear();
	}

	void finish(BattleSide winner)
	{
		auto query = std::make_shared<CBattleQuery>(gameHandler.get(), battle());
		gameHandler->queries->addQuery(query);
		gameHandler->battles->cheatBattleVictory(battle()->sideToPlayer(winner));
		ASSERT_TRUE(query->result);
		for(const auto player : {PlayerColor(0), PlayerColor(1)})
		{
			auto dialog = gameHandler->queries->topQuery(player);
			if(dialog && dialog->getType() == QueryType::BattleDialog)
				ASSERT_TRUE(gameHandler->queryReply(dialog->queryID, 0, player));
		}
	}

	CStack * ally = nullptr;
	CStack * victim = nullptr;
};
}

TEST_P(SephinrothRewardTest, AcceptedDoubleCastLuckRefundsDetermineActualPostCombatCrystal)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	const auto manaBefore = attackerSideHero->getManaAvailable();
	const auto bufferBefore = attackerSideHero->getBufferSpellPoints();
	const auto crystalBefore = gameState()->getPlayerState(PlayerColor(0))->resources[EGameResID::CRYSTAL];
	ASSERT_TRUE(submit(spellAt(BattleSide::ATTACKER, SpellID::METEOR_SHOWER, victim)));
	ASSERT_TRUE(metamagicDoubleCast::offerGranted(battle()->getHeroActionAllowances(BattleSide::ATTACKER)));
	const auto bufferAfterFirst = attackerSideHero->getBufferSpellPoints();
	ASSERT_TRUE(submit(spellAt(BattleSide::ATTACKER, SpellID::SLOW, victim)));
	EXPECT_EQ(battle()->getMetamagicDoubleCastState(BattleSide::ATTACKER).completedDoubleCasts, 1);
	int64_t paid = 0;
	int64_t refunded = 0;
	const int refundPercent = newHorizonsHeroLuck::manaRefundPercent(battle()->getMagicRules());
	for(const auto spell : {SpellID::METEOR_SHOWER, SpellID::SLOW})
	{
		const auto casts = server.castsOf(SpellID(spell));
		ASSERT_EQ(casts.size(), 1);
		const auto & receipt = casts.front().announcement;
		ASSERT_TRUE(receipt.activeCast && receipt.castByHero && receipt.heroLuck);
		ASSERT_TRUE(receipt.heroLuck->has(newHorizonsHeroLuck::Proc::ErraticMana));
		paid += receipt.paidHeroManaCost;
		refunded += static_cast<int64_t>(receipt.paidHeroManaCost) * refundPercent / 100;
	}
	const auto & side = battle()->getSide(BattleSide::ATTACKER);
	EXPECT_EQ(side.acceptedHeroManaSpent, paid);
	EXPECT_EQ(side.acceptedHeroManaRefunded, refunded);
	EXPECT_EQ(manaBefore - attackerSideHero->getManaAvailable(), paid - refunded);
	EXPECT_LT(bufferAfterFirst, bufferBefore);
	EXPECT_GT(bufferAfterFirst, bufferBefore - server.castsOf(SpellID::METEOR_SHOWER).front().announcement.paidHeroManaCost);
	CMemorySerializer memory;
	memory.oser & side;
	SideInBattle restored(gameState().get());
	memory.iser & restored;
	EXPECT_EQ(restored.acceptedHeroManaSpent, paid);
	EXPECT_EQ(restored.acceptedHeroManaRefunded, refunded);
	const int expectedCrystal = newHorizonsHeroes::crystallizedManaCrystal(attackerSideHero, paid - refunded);
	ASSERT_GT(expectedCrystal, 0);
	ASSERT_LT(expectedCrystal, newHorizonsHeroes::crystallizedManaCrystal(attackerSideHero, paid));
	ASSERT_NO_FATAL_FAILURE(finish(GetParam()));
	EXPECT_EQ(gameState()->getPlayerState(PlayerColor(0))->resources[EGameResID::CRYSTAL], crystalBefore + expectedCrystal);
}

INSTANTIATE_TEST_SUITE_P(VictoryAndDefeat, SephinrothRewardTest,
	testing::Values(BattleSide::ATTACKER, BattleSide::DEFENDER));

TEST_F(SephinrothRewardTest, RejectedBufferOverflowRefundPreservesAcceptedCostAndCrystalReward)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	ASSERT_TRUE(submit(spellAt(BattleSide::ATTACKER, SpellID::METEOR_SHOWER, victim)));
	const auto & side = battle()->getSide(BattleSide::ATTACKER);
	const auto paid = side.acceptedHeroManaSpent;
	const auto refunded = side.acceptedHeroManaRefunded;
	ASSERT_GT(paid, refunded);
	const int bufferHeadroom = std::numeric_limits<int32_t>::max() - attackerSideHero->getBufferSpellPoints();
	ASSERT_GT(bufferHeadroom, 0);
	SetMana fill(attackerSideHero->id, SetMana::Operation::GRANT_BUFFER, bufferHeadroom);
	gameHandler->sendAndApply(fill);
	ASSERT_EQ(attackerSideHero->getBufferSpellPoints(), std::numeric_limits<int32_t>::max());
	const auto normal = attackerSideHero->getNormalSpellPoints();
	SetMana overflow;
	overflow.hid = attackerSideHero->id;
	overflow.setOperation(SetMana::Operation::REFUND_HERO_LUCK, 0, 1);
	EXPECT_THROW(gameHandler->sendAndApply(overflow), std::runtime_error);
	EXPECT_EQ(side.acceptedHeroManaSpent, paid);
	EXPECT_EQ(side.acceptedHeroManaRefunded, refunded);
	EXPECT_EQ(attackerSideHero->getNormalSpellPoints(), normal);
	EXPECT_EQ(attackerSideHero->getBufferSpellPoints(), std::numeric_limits<int32_t>::max());
	const auto rewards = battleDungeonSpecialties::captureCrystallizedMana(*battle());
	const int expectedCrystal = newHorizonsHeroes::crystallizedManaCrystal(attackerSideHero, paid - refunded);
	const auto found = std::ranges::find_if(rewards, [](const auto & reward)
		{ return reward.first == PlayerColor(0); });
	EXPECT_EQ(found == rewards.end() ? 0 : found->second, expectedCrystal);
	const auto crystalBefore = gameState()->getPlayerState(PlayerColor(0))->resources[EGameResID::CRYSTAL];
	ASSERT_NO_FATAL_FAILURE(finish(BattleSide::ATTACKER));
	EXPECT_EQ(gameState()->getPlayerState(PlayerColor(0))->resources[EGameResID::CRYSTAL], crystalBefore + expectedCrystal);
}
