/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "../../OverkillRandomPrayerRules.h"
#include "HeroCommandFixture.h"
#include "../../../lib/GameLibrary.h"
#include "../../../lib/battle/ConsecratedArmsChoice.h"
#include "../../../client/battle/ConsecratedArmsPrayerChoice.h"
#include "../../../lib/battle/CUnitState.h"
#include "../../../lib/modding/CModHandler.h"
#include "../../../lib/networkPacks/PacksForClientBattle.h"
#include "../../../lib/serializer/CMemorySerializer.h"

namespace
{
using namespace consecratedArms;
constexpr auto ATTACKER = BattleSide::ATTACKER;

class ConsecratedArmsChoiceTest : public HeroCommandFixture
{
protected:
	bool pinRandomPrayers = false;
	std::vector<const CStack *> friendly;

	void SetUp() override
	{
		useRevisedOrders = true;
		HeroCommandFixture::SetUp();
		if(!vstd::contains(LIBRARY->modh->getActiveMods(), GameConstants::NEW_HORIZONS_MOD_SCOPE))
			GTEST_SKIP() << "Requires New Horizons";
	}

	void mapLoaded(CMap * map) override
	{
		HeroCommandFixture::mapLoaded(map);
		if(pinRandomPrayers)
		{
			map->overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS_PERKS, overkillRandomPrayerRules());
			map->overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS, overkillRandomPrayerHeroes());
		}
	}

	void prepare(MasteryLevel::Type rank = MasteryLevel::BASIC)
	{
		startGame();
		ASSERT_TRUE(enabled(attackerSideHero->getPerkState().getRules()));
		attackerSideHero->setSecSkillLevel(SecondarySkill(SecondarySkill::decode(SKILL)), rank, ChangeValueMode::ABSOLUTE);
		for(int slot = 0; slot < 3; ++slot)
			ASSERT_TRUE(attackerSideHero->setCreature(SlotID(slot), creatureByName("core:pikeman"), 10 + slot));
		startBattle();
		beginCombat();
		friendly.clear();
		for(const auto * unit : battle()->battleGetAllStacks(false))
			if(unit->unitSide() == ATTACKER && unit->alive() && unit->creatureId() == creatureByName("core:pikeman"))
				friendly.push_back(unit);
		ASSERT_GE(friendly.size(), 3u);
	}

	BattleAction order(std::vector<uint8_t> prayers, uint32_t recipient)
	{
		auto action = focusFire();
		action.prayerChoices = std::move(prayers);
		action.prayerRecipient = recipient;
		return action;
	}

	bool submit(const BattleAction & action)
	{
		return gameHandler->battles->makePlayerBattleAction(BattleID(0), PlayerColor(0), action);
	}

	int prayerTotal() const
	{
		int total = 0;
		for(const auto * unit : friendly)
			total += activePrayerCount(*unit);
		return total;
	}

	void expectRejected(const BattleAction & action)
	{
		const auto allowances = battle()->getHeroActionAllowances(ATTACKER);
		EXPECT_FALSE(submit(action));
		EXPECT_EQ(battle()->getHeroActionAllowances(ATTACKER), allowances);
		EXPECT_EQ(prayerTotal(), 0);
	}
};
}

TEST_F(ConsecratedArmsChoiceTest, ValidChoiceAppliesExactlyThatPrayerToExactlyThatRecipient)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	ASSERT_TRUE(capturePolicy(attackerSideHero).chosen);
	const auto * recipient = friendly.at(1);
	ASSERT_TRUE(submit(order({static_cast<uint8_t>(Prayer::UNBROKEN_VOW)}, recipient->unitId())));
	EXPECT_TRUE(activePrayer(*recipient, Prayer::UNBROKEN_VOW));
	EXPECT_EQ(activePrayerCount(*recipient), 1);
	EXPECT_EQ(prayerTotal(), 1);
}

TEST_F(ConsecratedArmsChoiceTest, InvalidRecipientIsRejected)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	const battle::Unit * enemy = nullptr;
	for(const auto * unit : battle()->battleGetAllStacks(false))
		if(unit->unitSide() == BattleSide::DEFENDER)
			enemy = unit;
	ASSERT_NE(enemy, nullptr);
	expectRejected(order({0}, enemy->unitId()));
	expectRejected(order({0}, 999999));
	expectRejected(order({0}, BattleAction::NO_PRAYER_RECIPIENT));
}

TEST_F(ConsecratedArmsChoiceTest, WrongCountUnknownOrPartialChoicesAreRejected)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	const auto id = friendly.front()->unitId();
	expectRejected(order({}, id));
	expectRejected(order({0, 1}, id));
	expectRejected(order({6}, id));
}

TEST_F(ConsecratedArmsChoiceTest, SkippedPrayerStillIssuesTheOrder)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	ASSERT_EQ(choiceRequest(*battle(), order({}, BattleAction::NO_PRAYER_RECIPIENT)).prayers, 1u);
	const auto allowances = battle()->getHeroActionAllowances(ATTACKER);
	ASSERT_TRUE(submit(order({}, BattleAction::NO_PRAYER_RECIPIENT)));
	EXPECT_NE(battle()->getHeroActionAllowances(ATTACKER), allowances) << "The Order spent the Hero Action";
	EXPECT_EQ(prayerTotal(), 0);
	expectRejected(order({0}, friendly.front()->unitId())); // One Hero Action per round.
}

TEST_F(ConsecratedArmsChoiceTest, PlayerFlowSpendsNothingBeforeTheRecipientClick)
{
	using consecratedArmsPrayerChoice::RecipientClick;
	ASSERT_NO_FATAL_FAILURE(prepare());
	const auto allowances = battle()->getHeroActionAllowances(ATTACKER);
	const int mana = attackerSideHero->getManaAvailable();
	const auto plain = focusFire();
	const auto request = choiceRequest(*battle(), plain);
	consecratedArmsPrayerChoice::Selection chosen(request.prayers, request.recipients);
	ASSERT_TRUE(chosen.togglePrayer(Prayer::DAUNTLESS_ASSAULT)); // Picked in the spellbook.
	const battle::Unit * enemy = nullptr;
	for(const auto * unit : battle()->battleGetAllStacks(false))
		if(unit->unitSide() == BattleSide::DEFENDER)
			enemy = unit;
	ASSERT_NE(enemy, nullptr);
	auto action = plain;
	EXPECT_EQ(consecratedArmsPrayerChoice::resolveRecipientClick(chosen, enemy->unitId(),
		choiceRequest(*battle(), plain), action), RecipientClick::REFUSE);
	EXPECT_EQ(battle()->getHeroActionAllowances(ATTACKER), allowances);
	EXPECT_EQ(attackerSideHero->getManaAvailable(), mana);
	EXPECT_EQ(prayerTotal(), 0);
	ASSERT_EQ(consecratedArmsPrayerChoice::resolveRecipientClick(chosen, friendly.at(2)->unitId(),
		choiceRequest(*battle(), plain), action), RecipientClick::SEND_WITH_PRAYER);
	EXPECT_EQ(battle()->getHeroActionAllowances(ATTACKER), allowances) << "Resolving a click sends nothing";
	ASSERT_TRUE(submit(action));
	EXPECT_TRUE(activePrayer(*friendly.at(2), Prayer::DAUNTLESS_ASSAULT));
	EXPECT_EQ(prayerTotal(), 1);
}

TEST_F(ConsecratedArmsChoiceTest, RecipientKilledBeforeTheClickFallsBackWithoutLosingTheOrder)
{
	using consecratedArmsPrayerChoice::RecipientClick;
	ASSERT_NO_FATAL_FAILURE(prepare());
	const auto plain = focusFire();
	const auto request = choiceRequest(*battle(), plain);
	consecratedArmsPrayerChoice::Selection chosen(request.prayers, request.recipients);
	ASSERT_TRUE(chosen.togglePrayer(Prayer::VICARIOUS_REDEMPTION));
	const auto * victim = friendly.at(1);
	const auto victimId = victim->unitId();
	auto dead = victim->acquireState();
	int64_t damage = dead->getAvailableHealth();
	dead->damage(damage);
	BattleUnitsChanged kill;
	kill.battleID = BattleID(0);
	kill.changedStacks.emplace_back(victimId, UnitChanges::EOperation::UPDATE);
	kill.changedStacks.back().data = dead->save();
	kill.changedStacks.back().healthDelta = -damage;
	gameHandler->sendAndApply(kill);
	ASSERT_FALSE(victim->alive());

	auto action = plain;
	EXPECT_EQ(consecratedArmsPrayerChoice::resolveRecipientClick(chosen, victimId, choiceRequest(*battle(), plain),
		action), RecipientClick::REFUSE) << "The dead stack can no longer be chosen";
	EXPECT_TRUE(action.prayerChoices.empty());
	// Another live recipient still receives it.
	ASSERT_EQ(consecratedArmsPrayerChoice::resolveRecipientClick(chosen, friendly.at(0)->unitId(),
		choiceRequest(*battle(), plain), action), RecipientClick::SEND_WITH_PRAYER);
	ASSERT_TRUE(submit(action));
	EXPECT_TRUE(activePrayer(*friendly.at(0), Prayer::VICARIOUS_REDEMPTION));
}

TEST_F(ConsecratedArmsChoiceTest, AntiphonalAppliesTwoDifferentChosenPrayers)
{
	ASSERT_NO_FATAL_FAILURE(prepare(MasteryLevel::EXPERT));
	for(const auto * perk : {".enduringPrayer", ".sacredAccord", ".antiphonalPrayer"})
		attackerSideHero->applyPerkSelection({SKILL, std::string(SKILL) + perk});
	ASSERT_TRUE(capturePolicy(attackerSideHero).has(Perk::ANTIPHONAL_PRAYER));
	const auto id = friendly.at(2)->unitId();
	expectRejected(order({1}, id));
	expectRejected(order({1, 1}, id));
	ASSERT_TRUE(submit(order({1, 4}, id)));
	EXPECT_TRUE(activePrayer(*friendly.at(2), Prayer::DAUNTLESS_ASSAULT));
	EXPECT_TRUE(activePrayer(*friendly.at(2), Prayer::UNBROKEN_VOW));
	EXPECT_EQ(prayerTotal(), 2);
}

TEST_F(ConsecratedArmsChoiceTest, ChoiceRequestMatchesAuthorityAndPlayerPickerChoiceIsAccepted)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	auto action = focusFire();
	const auto request = choiceRequest(*battle(), action);
	ASSERT_EQ(request.prayers, 1u);
	EXPECT_TRUE(request.policy.chosen);
	for(const auto * unit : friendly)
		EXPECT_TRUE(std::binary_search(request.recipients.begin(), request.recipients.end(), unit->unitId()));
	consecratedArmsPrayerChoice::Selection selection(request.prayers, request.recipients);
	const auto recipient = friendly.at(1)->unitId();
	EXPECT_FALSE(selection.chooseRecipient(recipient)); // The prayer is chosen first.
	ASSERT_TRUE(selection.togglePrayer(Prayer::STEADFAST_SOUL));
	ASSERT_TRUE(selection.chooseRecipient(recipient));
	ASSERT_TRUE(selection.apply(action, choiceRequest(*battle(), action)));
	ASSERT_TRUE(submit(action));
	EXPECT_TRUE(activePrayer(*friendly.at(1), Prayer::STEADFAST_SOUL));
	EXPECT_EQ(prayerTotal(), 1);
}

TEST_F(ConsecratedArmsChoiceTest, ChoiceRequestAsksForTwoPrayersWithAntiphonal)
{
	ASSERT_NO_FATAL_FAILURE(prepare(MasteryLevel::EXPERT));
	for(const auto * perk : {".enduringPrayer", ".sacredAccord", ".antiphonalPrayer"})
		attackerSideHero->applyPerkSelection({SKILL, std::string(SKILL) + perk});
	auto action = focusFire();
	const auto request = choiceRequest(*battle(), action);
	ASSERT_EQ(request.prayers, 2u);
	consecratedArmsPrayerChoice::Selection selection(request.prayers, request.recipients);
	ASSERT_TRUE(selection.togglePrayer(Prayer::DIVINE_PURPOSE));
	ASSERT_TRUE(selection.togglePrayer(Prayer::HEAVENS_JUDGMENT));
	ASSERT_TRUE(selection.chooseRecipient(friendly.front()->unitId()));
	ASSERT_TRUE(selection.apply(action, choiceRequest(*battle(), action)));
	ASSERT_TRUE(submit(action));
	EXPECT_TRUE(activePrayer(*friendly.front(), Prayer::DIVINE_PURPOSE));
	EXPECT_TRUE(activePrayer(*friendly.front(), Prayer::HEAVENS_JUDGMENT));
	EXPECT_EQ(prayerTotal(), 2);
}

TEST_F(ConsecratedArmsChoiceTest, HeroWithoutTheSkillCarriesNoChoice)
{
	ASSERT_NO_FATAL_FAILURE(prepare(MasteryLevel::NONE));
	EXPECT_FALSE(submit(order({0}, friendly.front()->unitId())));
	auto action = focusFire();
	EXPECT_EQ(choiceRequest(*battle(), action).prayers, 0u);
	EXPECT_TRUE(choiceRequest(*battle(), action).recipients.empty());
	EXPECT_TRUE(action.prayerChoices.empty());
	EXPECT_TRUE(submit(action));
	EXPECT_EQ(prayerTotal(), 0);
}

TEST_F(ConsecratedArmsChoiceTest, VersionThreeRejectsChoiceFieldsAndStaysRandom)
{
	pinRandomPrayers = true;
	ASSERT_NO_FATAL_FAILURE(prepare());
	ASSERT_FALSE(capturePolicy(attackerSideHero).chosen);
	expectRejected(order({0}, friendly.front()->unitId()));
	auto action = focusFire();
	EXPECT_EQ(choiceRequest(*battle(), action).prayers, 0u); // Random prayers open no picker.
	EXPECT_TRUE(action.prayerChoices.empty());
	ASSERT_TRUE(submit(action));
	// Version 3 draws one random prayer for every recipient of the Order.
	for(const auto * unit : friendly)
		EXPECT_EQ(activePrayerCount(*unit), 1);
}

TEST_F(ConsecratedArmsChoiceTest, AStanceAsksForNoPrayerAndTakesNone)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	const auto stance = BattleAction::makeHeroCommand(ATTACKER, HeroCommand::PRESS_THE_ATTACK);
	EXPECT_EQ(choiceRequest(*battle(), stance).prayers, 0u);
	auto withPrayer = stance;
	withPrayer.prayerChoices = {static_cast<uint8_t>(Prayer::UNBROKEN_VOW)};
	withPrayer.prayerRecipient = friendly.front()->unitId();
	expectRejected(withPrayer);
	ASSERT_TRUE(submit(stance));
	EXPECT_EQ(prayerTotal(), 0);
}

TEST(ConsecratedArmsChoiceSerialization, ChoiceFieldsRoundTripAndRefuseOlderFormats)
{
	auto action = BattleAction::makeHeroCommand(ATTACKER, HeroCommand::PRESS_THE_ATTACK);
	action.prayerChoices = {2, 5};
	action.prayerRecipient = 7;
	CMemorySerializer current;
	current.oser & action;
	BattleAction decoded;
	current.iser & decoded;
	EXPECT_EQ(decoded, action);

	// A skipped prayer is an Order without choice fields; it round-trips unchanged.
	const auto skipped = BattleAction::makeHeroCommand(ATTACKER, HeroCommand::PRESS_THE_ATTACK);
	CMemorySerializer skippedStream;
	skippedStream.oser & skipped;
	BattleAction skippedDecoded;
	skippedDecoded.prayerChoices = {4};
	skippedStream.iser & skippedDecoded;
	EXPECT_EQ(skippedDecoded, skipped);

	const auto plain = BattleAction::makeHeroCommand(ATTACKER, HeroCommand::PRESS_THE_ATTACK);
	CMemorySerializer legacy;
	legacy.oser.version = ESerializationVersion::NEW_HORIZONS_CONSECRATED_ARMS;
	legacy.iser.version = ESerializationVersion::NEW_HORIZONS_CONSECRATED_ARMS;
	legacy.oser & plain;
	BattleAction loaded;
	loaded.prayerChoices = {1};
	loaded.prayerRecipient = 3;
	legacy.iser & loaded;
	EXPECT_EQ(loaded, plain);
}
