/*
 * NewHorizonsSecondChanceTest.cpp, part of VCMI engine
 * License: GNU General Public License v2.0 or later; see license.txt
 */
#include "StdInc.h"
#include "BattleTestFixture.h"

#include "../../../lib/GameConstants.h"
#include "../../../lib/GameSettings.h"
#include "../../../lib/battle/BattleAttackInfo.h"
#include "../../../lib/battle/CPlayerBattleCallback.h"
#include "../../../lib/battle/NewHorizonsCombatSkills.h"
#include "../../../lib/bonuses/Bonus.h"
#include "../../../lib/gameState/CGameState.h"
#include "../../../lib/mapObjects/CGHeroInstance.h"
#include "../../../lib/modding/CModHandler.h"
#include "../../../lib/networkPacks/PacksForClientBattle.h"
#include "../../../lib/serializer/CMemorySerializer.h"
#include "../../../server/CGameHandler.h"
#include "../../../server/battles/BattleProcessor.h"

#include <algorithm>

namespace newHorizonsSecondChanceTest
{

namespace
{
constexpr auto luckSkillId = "new-horizons:luck";
constexpr auto secondChanceId = "new-horizons:luck.secondChance";

JsonNode certainLuckChance()
{
	JsonNode result;
	for(int i = 0; i < 10; ++i)
		result.Vector().emplace_back(100);
	return result;
}

class SecondChanceEnvironment final : public Environment
{
	std::shared_ptr<CGameState> state;

public:
	explicit SecondChanceEnvironment(std::shared_ptr<CGameState> value)
		: state(std::move(value))
	{}

	const Services * services() const override { return LIBRARY; }
	const BattleCb * battle(const BattleID & id) const override { return state->getBattle(id); }
	const GameCb * game() const override { return state.get(); }
};

class NewHorizonsSecondChanceTest : public BattleTestFixture
{
	JsonNode oldBadLuck;

protected:
	void SetUp() override
	{
		BattleTestFixture::SetUp();
		oldBadLuck = LIBRARY->settingsHandler->getValue(EGameSettings::COMBAT_BAD_LUCK_CHANCE);
		if(!vstd::contains(LIBRARY->modh->getActiveMods(), GameConstants::NEW_HORIZONS_MOD_SCOPE))
			GTEST_SKIP() << "Requires the New Horizons content module";
		LIBRARY->settingsHandler->addOverride(EGameSettings::COMBAT_BAD_LUCK_CHANCE, certainLuckChance());
		startGame();
	}

	void TearDown() override
	{
		LIBRARY->settingsHandler->addOverride(EGameSettings::COMBAT_BAD_LUCK_CHANCE, oldBadLuck);
		BattleTestFixture::TearDown();
	}

	void mapLoaded(CMap * loaded) override
	{
		TinyMapGameTest::mapLoaded(loaded);
		loaded->overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS_PERKS,
			JsonNode(JsonPath::builtin("config/newHorizonsPerks")));
		loaded->overrideGameSetting(EGameSettings::COMBAT_GOOD_LUCK_CHANCE, certainLuckChance());
		loaded->overrideGameSetting(EGameSettings::COMBAT_BAD_LUCK_CHANCE, certainLuckChance());
		loaded->overrideGameSetting(EGameSettings::COMBAT_LUCK_DICE_SIZE, JsonNode(100));
	}

	void selectSecondChance(CGHeroInstance * hero)
	{
		const int decoded = SecondarySkill::decode(luckSkillId);
		ASSERT_GE(decoded, 0);
		hero->setSecSkillLevel(SecondarySkill(decoded), MasteryLevel::BASIC, ChangeValueMode::ABSOLUTE);
		hero->applyPerkSelection({luckSkillId, secondChanceId});
		ASSERT_TRUE(hero->hasActivePerk(luckSkillId, secondChanceId));
	}

	static void luck(CStack * unit, int value)
	{
		unit->addNewBonus(std::make_shared<Bonus>(BonusDuration::PERMANENT, BonusType::LUCK,
			BonusSource::OTHER, value, BonusSourceID()));
	}

	BattleAttack * attackBy(uint32_t unitId)
	{
		const auto found = std::find_if(server.attacks.begin(), server.attacks.end(), [unitId](const auto & hit)
		{
			return hit.stackAttacking == unitId;
		});
		return found == server.attacks.end() ? nullptr : &*found;
	}

	size_t secondChanceLogCount() const
	{
		return static_cast<size_t>(std::count_if(server.battleLogLines.begin(), server.battleLogLines.end(), [](const auto & line)
		{
			return line.find("Second Chance suppresses a negative Luck trigger") != std::string::npos;
		}));
	}
};
}

TEST_F(NewHorizonsSecondChanceTest, SuppressesOnlyFirstBadStrikePerSideAndNeverResetsAtRoundBoundary)
{
	selectSecondChance(attackerSideHero);
	selectSecondChance(defenderSideHero);
	startBattle();
	auto * attacker = addStack(BattleSide::ATTACKER, creatureByName("core:hydra"), BattleHex(leftHex), 10);
	auto * defender = addStack(BattleSide::DEFENDER, creatureByName("core:angel"), BattleHex(rightHex), 100);
	blockRetaliation(defender);
	luck(attacker, -20);
	forceMaximumDamage(attacker);
	ASSERT_TRUE(battle()->getSylvanLuckState(BattleSide::ATTACKER).secondChance);
	ASSERT_TRUE(battle()->getSylvanLuckState(BattleSide::DEFENDER).secondChance);
	ASSERT_EQ(battle()->battleGetAttackLuck(attacker, defender, false), -10);

	const auto normalRange = battle()->calculateDmgRange(BattleAttackInfo(attacker, defender, 0, false)).damage;
	ASSERT_TRUE(attack(attacker, defender->getPosition()));
	auto * first = attackBy(attacker->unitId());
	ASSERT_NE(first, nullptr);
	ASSERT_FALSE(first->bsa.empty());
	EXPECT_FALSE(first->unlucky());
	EXPECT_EQ(first->bsa.front().damageAmount, normalRange.max);
	ASSERT_TRUE(first->fortuneState);
	EXPECT_TRUE(first->fortuneState->secondChanceUsed);
	EXPECT_EQ(secondChanceLogCount(), 1u);
	EXPECT_TRUE(battle()->getSylvanLuckState(BattleSide::ATTACKER).secondChanceUsed);
	EXPECT_FALSE(battle()->getSylvanLuckState(BattleSide::DEFENDER).secondChanceUsed)
		<< "The other army's independent first negative-Luck allowance must remain available";

	server.attacks.clear();
	auto badLuck = BattleAttackInfo(attacker, defender, 0, false);
	badLuck.unluckyStrike = true;
	const auto unluckyRange = battle()->calculateDmgRange(badLuck).damage;
	ASSERT_TRUE(attack(attacker, defender->getPosition()));
	auto * second = attackBy(attacker->unitId());
	ASSERT_NE(second, nullptr);
	ASSERT_FALSE(second->bsa.empty());
	EXPECT_TRUE(second->unlucky());
	EXPECT_EQ(second->bsa.front().damageAmount, unluckyRange.max);
	EXPECT_EQ(secondChanceLogCount(), 1u) << "The message is emitted only for the suppressed first trigger";

	battle()->nextRound();
	EXPECT_TRUE(battle()->getSylvanLuckState(BattleSide::ATTACKER).secondChanceUsed);
	server.attacks.clear();
	ASSERT_TRUE(attack(attacker, defender->getPosition()));
	auto * nextRound = attackBy(attacker->unitId());
	ASSERT_NE(nextRound, nullptr);
	EXPECT_TRUE(nextRound->unlucky());
	EXPECT_TRUE(nextRound->fortuneState->secondChanceUsed);

	// The defender's first negative physical strike is still independently suppressed.
	luck(defender, -20);
	server.attacks.clear();
	ASSERT_TRUE(attack(defender, attacker->getPosition()));
	auto * otherSideFirst = attackBy(defender->unitId());
	ASSERT_NE(otherSideFirst, nullptr);
	EXPECT_FALSE(otherSideFirst->unlucky());
	EXPECT_TRUE(battle()->getSylvanLuckState(BattleSide::DEFENDER).secondChanceUsed);
}

TEST(SylvanLuckRulesTest, SecondChanceAndStrikePacketRoundTripWithLegacyDefaultsAndValidation)
{
	SylvanLuckState spent;
	spent.secondChance = true;
	spent.secondChanceUsed = true;
	CMemorySerializer stateWire;
	stateWire.oser & spent;
	SylvanLuckState restored;
	stateWire.iser & restored;
	EXPECT_EQ(restored, spent);

	BattleAttack packet;
	packet.battleID = BattleID(0);
	packet.attackerChanges.battleID = packet.battleID;
	packet.fortuneSide = BattleSide::ATTACKER;
	packet.fortuneState = spent;
	CMemorySerializer packetWire;
	packetWire.oser & packet;
	BattleAttack restoredPacket;
	packetWire.iser & restoredPacket;
	EXPECT_EQ(restoredPacket.fortuneSide, BattleSide::ATTACKER);
	ASSERT_TRUE(restoredPacket.fortuneState);
	EXPECT_EQ(*restoredPacket.fortuneState, spent);

	SylvanLuckState legacyValue;
	legacyValue.serendipity = true;
	CMemorySerializer legacyWire;
	legacyWire.oser.version = legacyWire.iser.version = ESerializationVersion::NEW_HORIZONS_PERFECT_MOMENT;
	legacyWire.oser & legacyValue;
	SylvanLuckState restoredLegacy;
	restoredLegacy.secondChance = true;
	restoredLegacy.secondChanceUsed = true;
	legacyWire.iser & restoredLegacy;
	EXPECT_TRUE(restoredLegacy.serendipity);
	EXPECT_FALSE(restoredLegacy.secondChance);
	EXPECT_FALSE(restoredLegacy.secondChanceUsed);

	SylvanLuckState invalid;
	invalid.secondChanceUsed = true;
	CMemorySerializer invalidWire;
	invalidWire.oser & invalid;
	SylvanLuckState decodedInvalid;
	EXPECT_THROW(invalidWire.iser & decodedInvalid, std::runtime_error);
}
}
