/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
// Caudal Autotomy, a Basic ability of Handling of Hazardous Beasts (Lizardmen and Lizard
// Warriors): once per battle, the first move that would provoke attacks of opportunity
// provokes none, and the rest of that activation's movement is free too.
#include "StdInc.h"
#include "HeroCommandFixture.h"
#include "../../../lib/battle/BeastAbility.h"
#include "../../../lib/battle/NewHorizonsOpportunityAttack.h"
#include "../../../lib/json/JsonNode.h"
#include "../../../lib/modding/CModHandler.h"
#include "../../../lib/serializer/CMemorySerializer.h"
#include "../../../client/windows/BeastStatusPresentation.h"

namespace newHorizonsCaudalAutotomyTest
{

namespace
{
constexpr auto BEASTS = "new-horizons:bulwarkOfTheMire";

class NewHorizonsCaudalAutotomyTest : public HeroCommandFixture
{
protected:
	void SetUp() override
	{
		HeroCommandFixture::SetUp();
		if(!vstd::contains(LIBRARY->modh->getActiveMods(), GameConstants::NEW_HORIZONS_MOD_SCOPE))
			GTEST_SKIP() << "Requires curated New Horizons content";
	}

	void prepare()
	{
		startGame();
		attackerSideHero->setSecSkillLevel(SecondarySkill(SecondarySkill::decode(BEASTS)), 1, ChangeValueMode::ABSOLUTE);
		startBattle();
		BattleUnitsChanged pack;
		pack.battleID = BattleID(0);
		for(const auto * unit : battle()->battleGetAllUnits(false))
			pack.changedStacks.emplace_back(unit->unitId(), UnitChanges::EOperation::REMOVE);
		if(!pack.changedStacks.empty())
			gameHandler->sendAndApply(pack);
		beginCombat();
	}

	CStack * place(BattleSide side, const char * key, BattleHex hex, int count)
	{
		auto * stack = addStack(side, creatureByName(key), hex, count);
		if(stack)
		{
			stack->addNewBonus(std::make_shared<Bonus>(BonusDuration::PERMANENT, BonusType::NO_MORALE, BonusSource::OTHER, 0, BonusSourceID()));
			stack->addNewBonus(std::make_shared<Bonus>(BonusDuration::PERMANENT, BonusType::NO_LUCK, BonusSource::OTHER, 0, BonusSourceID()));
		}
		return stack;
	}

	/// Moves `stack` in a fresh activation of its own.
	bool move(const CStack * stack, BattleHex to)
	{
		BattleSetActiveStack activation;
		activation.battleID = BattleID(0);
		activation.stack = stack->unitId();
		activation.reason = BattleUnitTurnReason::TURN_QUEUE;
		gameHandler->sendAndApply(activation);
		return gameHandler->battles->makePlayerBattleAction(BattleID(0), battle()->sideToPlayer(stack->unitSide()),
			BattleAction::makeMove(stack, to));
	}
};
}

TEST_F(NewHorizonsCaudalAutotomyTest, TheFirstProvokingMoveIsFreeAndSpendsTheTail)
{
	prepare();
	auto * lizards = place(BattleSide::ATTACKER, "core:lizardWarrior", BattleHex(6, 5), 20);
	auto * pikemen = place(BattleSide::DEFENDER, "core:pikeman", BattleHex(7, 5), 20);
	ASSERT_TRUE(lizards && pikemen);
	ASSERT_TRUE(beastAbility::has(*lizards, beastAbility::Ability::CAUDAL_AUTOTOMY));
	EXPECT_EQ(newHorizonsOpportunityAttack::exemption(*battle(), *lizards, false), newHorizonsOpportunityAttack::Exemption::TAIL);
	// The forecast, the AI cost and the red outlines read the same rule: nothing strikes.
	EXPECT_TRUE(newHorizonsOpportunityAttack::provokersOnLeave(*battle(), *lizards, BattleHex(6, 5), BattleHex(5, 5), {}, false).empty());
	EXPECT_TRUE(newHorizonsOpportunityAttack::shedsTail(*battle(), *lizards, BattleHex(6, 5), BattleHex(5, 5), {}, false));

	const auto ability = lizards->getBonus(Selector::typeSubtype(BonusType::BEAST_ABILITY,
		beastAbility::subtypeFor(beastAbility::Ability::CAUDAL_AUTOTOMY)));
	ASSERT_TRUE(ability);
	EXPECT_EQ(beastStatusPresentation::abilityState(*lizards, *ability), "Ready.");

	const auto before = lizards->getAvailableHealth();
	ASSERT_TRUE(move(lizards, BattleHex(3, 5)));
	EXPECT_EQ(lizards->getAvailableHealth(), before);
	EXPECT_EQ(beastStatusPresentation::abilityState(*lizards, *ability), "Used this battle.") << "the card says so";
	EXPECT_EQ(pikemen->opportunityAttacksUsed, 0);
	EXPECT_GE(lizards->caudalAutotomyActivationSerial, 0);

	// The tail is gone: from the next activation on, leaving the Pikemen provokes again.
	advanceRound();
	auto * stepper = lizards;
	ASSERT_TRUE(move(stepper, BattleHex(6, 5)));
	EXPECT_EQ(newHorizonsOpportunityAttack::exemption(*battle(), *stepper, false), newHorizonsOpportunityAttack::Exemption::NONE);
	advanceRound();
	const auto beforeSecond = stepper->getAvailableHealth();
	ASSERT_TRUE(move(stepper, BattleHex(3, 5)));
	EXPECT_LT(stepper->getAvailableHealth(), beforeSecond);
	EXPECT_EQ(pikemen->opportunityAttacksUsed, 1);
}

TEST_F(NewHorizonsCaudalAutotomyTest, AnUnthreatenedMoveKeepsTheTailAndOtherCreaturesHaveNone)
{
	prepare();
	auto * lizards = place(BattleSide::ATTACKER, "core:lizardman", BattleHex(3, 5), 20);
	auto * gnolls = place(BattleSide::ATTACKER, "core:gnoll", BattleHex(6, 7), 20);
	auto * pikemen = place(BattleSide::DEFENDER, "core:pikeman", BattleHex(7, 7), 20);
	ASSERT_TRUE(lizards && gnolls && pikemen);
	ASSERT_TRUE(move(lizards, BattleHex(2, 3)));
	EXPECT_EQ(lizards->caudalAutotomyActivationSerial, -1);
	EXPECT_EQ(newHorizonsOpportunityAttack::exemption(*battle(), *gnolls, false), newHorizonsOpportunityAttack::Exemption::NONE);
	const auto before = gnolls->getAvailableHealth();
	ASSERT_TRUE(move(gnolls, BattleHex(4, 7)));
	EXPECT_LT(gnolls->getAvailableHealth(), before);
}

TEST_F(NewHorizonsCaudalAutotomyTest, ASavedBattleKeepsTheShedTailAndOlderWritersRefuseIt)
{
	prepare();
	auto * lizards = place(BattleSide::ATTACKER, "core:lizardman", BattleHex(6, 5), 20);
	ASSERT_NE(lizards, nullptr);
	lizards->caudalAutotomyActivationSerial = 4;
	CMemorySerializer wire;
	wire.oser & *lizards;
	CStack loaded;
	wire.iser & loaded;
	EXPECT_EQ(loaded.caudalAutotomyActivationSerial, 4);
	EXPECT_EQ(lizards->save()["state"]["caudalAutotomyActivationSerial"].Integer(), 4);

	CMemorySerializer older;
	older.oser.version = ESerializationVersion::NEW_HORIZONS_OPPORTUNITY_ATTACK;
	EXPECT_THROW(older.oser & *lizards, std::runtime_error);
	lizards->caudalAutotomyActivationSerial = -1;
	CMemorySerializer legacy;
	legacy.oser.version = ESerializationVersion::NEW_HORIZONS_OPPORTUNITY_ATTACK;
	legacy.iser.version = ESerializationVersion::NEW_HORIZONS_OPPORTUNITY_ATTACK;
	legacy.oser & *lizards;
	CStack fromOlder;
	legacy.iser & fromOlder;
	EXPECT_EQ(fromOlder.caudalAutotomyActivationSerial, -1);
}
}
