/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"

#include "EngagementForecastFixture.h"
#include "SylvanTacticsHistoricalRules.h"

#include "../../../lib/CSkillHandler.h"
#include "../../../lib/IGameSettings.h"
#include "../../../lib/battle/NewHorizonsOffense.h"

/// What an attack deals beside its target: the forecast's shares against the server.
class EngagementSharesTest : public engagementTest::EngagementForecastFixture
{
protected:
	bool historicalSylvan = false;

	void mapLoaded(CMap * loaded) override
	{
		EngagementForecastFixture::mapLoaded(loaded);
		if(historicalSylvan)
		{
			loaded->overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS_PERKS, sylvanTacticsHistoricalRules(4));
			return;
		}
		// Cleave ships inactive; these attacks need it on.
		auto perkRules = JsonNode(JsonPath::builtin("config/newHorizonsPerks"));
		for(auto & perk : perkRules["skills"][newHorizonsOffense::SKILL]["perks"].Vector())
			if(perk["id"].String() == newHorizonsOffense::CLEAVE)
				perk["effect"]["status"].String() = "active";
		loaded->overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS_PERKS, perkRules);
	}

	CStack * bystander(BattleSide side, const char * name, BattleHex hex, int count)
	{
		auto * stack = addStack(side, creatureByName(name), hex, count);
		if(stack)
			grant(stack, BonusType::NO_LUCK);
		return stack;
	}

	void removeAll(std::initializer_list<const CStack *> stacks)
	{
		BattleUnitsChanged pack;
		pack.battleID = BattleID(0);
		for(const auto * stack : stacks)
			if(battle()->battleGetUnitByID(stack->unitId()))
				pack.changedStacks.emplace_back(stack->unitId(), UnitChanges::EOperation::REMOVE);
		gameHandler->sendAndApply(pack);
	}

	static bool shares(const battle::engagement::Engagement & description, battle::engagement::ShareKind kind)
	{
		return std::ranges::any_of(description.shares, [kind](const auto & share) { return share.kind == kind; });
	}
};

TEST_F(EngagementSharesTest, ABreathStrikesTheStackBehindAsTheServerDoes)
{
	namespace engagement = battle::engagement;
	startGame();
	startBattle();
	beginCombat();
	for(int seedValue = 1; seedValue <= 6; ++seedValue)
	{
		SCOPED_TRACE(testing::Message() << "seed " << seedValue);
		auto * dragon = addStack(BattleSide::ATTACKER, creatureByName("core:redDragon"), BattleHex(5, 5), 3);
		auto * front = addStack(BattleSide::DEFENDER, creatureByName("core:swordsman"), BattleHex(6, 5), 20);
		auto * behind = bystander(BattleSide::DEFENDER, "core:pikeman", BattleHex(7, 5), 30);
		ASSERT_TRUE(dragon && front && behind);
		calm(dragon, front);
		const auto description = engagement::meleeEngagement(*battle(), *dragon, *front, {dragon->getPosition()});
		ASSERT_TRUE(description.supported()) << description.unsupported;
		EXPECT_TRUE(std::ranges::any_of(description.shares, [behind](const auto & share) { return share.victim == behind->unitId(); }));
		verify(description, dragon, front, seedValue, [&] { return attack(dragon, front->getPosition()); }, {behind});
		removeAll({behind});
	}
}

TEST_F(EngagementSharesTest, ALichCloudSparesTheUndeadAndStrikesTheLiving)
{
	namespace engagement = battle::engagement;
	startGame();
	startBattle();
	beginCombat();
	for(int seedValue = 1; seedValue <= 6; ++seedValue)
	{
		SCOPED_TRACE(testing::Message() << "seed " << seedValue);
		auto * lich = addStack(BattleSide::ATTACKER, creatureByName("core:lich"), BattleHex(2, 5), 10);
		auto * target = addStack(BattleSide::DEFENDER, creatureByName("core:pikeman"), BattleHex(10, 5), 30);
		auto * living = bystander(BattleSide::DEFENDER, "core:swordsman", BattleHex(11, 5), 20);
		auto * undead = bystander(BattleSide::DEFENDER, "core:skeleton", BattleHex(9, 5), 20);
		ASSERT_TRUE(lich && target && living && undead);
		calm(lich, target);
		const auto description = engagement::rangedEngagement(*battle(), *lich, *target);
		ASSERT_TRUE(description.supported()) << description.unsupported;
		EXPECT_TRUE(std::ranges::any_of(description.shares, [living](const auto & share) { return share.victim == living->unitId(); }));
		EXPECT_TRUE(std::ranges::none_of(description.shares, [undead](const auto & share) { return share.victim == undead->unitId(); }));
		verify(description, lich, target, seedValue, [&] { return shoot(lich, target); }, {living, undead});
		removeAll({living, undead});
	}
}

TEST_F(EngagementSharesTest, CleaveStrikesTheStackBesideTheOneItDestroyed)
{
	namespace engagement = battle::engagement;
	startGame();
	const int offense = SecondarySkill::decode(newHorizonsOffense::SKILL);
	ASSERT_GE(offense, 0);
	attackerSideHero->setSecSkillLevel(SecondarySkill(offense), MasteryLevel::ADVANCED, ChangeValueMode::ABSOLUTE);
	attackerSideHero->applyPerkSelection({newHorizonsOffense::SKILL, "new-horizons:offense.shockAssault"});
	attackerSideHero->applyPerkSelection({newHorizonsOffense::SKILL, newHorizonsOffense::CLEAVE});
	ASSERT_TRUE(attackerSideHero->hasActivePerk(newHorizonsOffense::SKILL, newHorizonsOffense::CLEAVE));
	startBattle();
	beginCombat();
	for(int seedValue = 1; seedValue <= 6; ++seedValue)
	{
		SCOPED_TRACE(testing::Message() << "seed " << seedValue);
		auto [attacker, defender] = deploy(Striker::SINGLE, Target::DOOMED, 30, 2);
		auto * beside = bystander(BattleSide::DEFENDER, "core:pikeman", BattleHex(7, 5), 30);
		ASSERT_TRUE(beside);
		const auto description = engagement::meleeEngagement(*battle(), *attacker, *defender, {attacker->getPosition()});
		ASSERT_TRUE(shares(description, engagement::ShareKind::CLEAVE));
		const auto shown = engagement::forecast(*battle(), description, *attacker, *defender);
		EXPECT_GT(sharedOn(shown, *beside).damage.min, 0) << "the doomed stack dies in every walk, so Cleave always follows";
		verify(description, attacker, defender, seedValue, [&] { return attack(attacker, defender->getPosition()); }, {beside});
		removeAll({beside});
	}
}

TEST_F(EngagementSharesTest, RainOfArrowsTakesItsPartOfWhatTheVolleyDealt)
{
	namespace engagement = battle::engagement;
	startGame();
	ASSERT_NO_FATAL_FAILURE(train(attackerSideHero, "archery", {"targetCaller", "highArc", "rainOfArrows"}));
	startBattle();
	beginCombat();
	for(int seedValue = 1; seedValue <= 6; ++seedValue)
	{
		SCOPED_TRACE(testing::Message() << "seed " << seedValue);
		auto [shooter, target] = deployVolley(Shooter::SINGLE, Mark::PLAIN, 20, 20);
		auto * beside = bystander(BattleSide::DEFENDER, "core:pikeman", BattleHex(11, 5), 60);
		ASSERT_TRUE(beside);
		const auto description = engagement::rangedEngagement(*battle(), *shooter, *target);
		ASSERT_TRUE(shares(description, engagement::ShareKind::RAIN));
		verify(description, shooter, target, seedValue, [&] { return shoot(shooter, target); }, {beside});
		removeAll({beside});
	}
	EXPECT_GT(sharedDealt, 0) << "the rain fell on the stack beside";
}

TEST_F(EngagementSharesTest, ABreathStrikesAFriendlyStackBehind)
{
	namespace engagement = battle::engagement;
	startGame();
	startBattle();
	beginCombat();
	for(int seedValue = 1; seedValue <= 6; ++seedValue)
	{
		SCOPED_TRACE(testing::Message() << "seed " << seedValue);
		auto * dragon = addStack(BattleSide::ATTACKER, creatureByName("core:redDragon"), BattleHex(5, 5), 3);
		auto * front = addStack(BattleSide::DEFENDER, creatureByName("core:swordsman"), BattleHex(6, 5), 20);
		auto * friendly = bystander(BattleSide::ATTACKER, "core:pikeman", BattleHex(7, 5), 30);
		ASSERT_TRUE(dragon && front && friendly);
		calm(dragon, front);
		const auto description = engagement::meleeEngagement(*battle(), *dragon, *front, {dragon->getPosition()});
		ASSERT_TRUE(description.supported()) << description.unsupported;
		verify(description, dragon, front, seedValue, [&] { return attack(dragon, front->getPosition()); }, {friendly});
		removeAll({friendly});
	}
}

TEST_F(EngagementSharesTest, ABreathAfterAFlightStrikesFromWhereTheDragonLands)
{
	namespace engagement = battle::engagement;
	startGame();
	startBattle();
	beginCombat();
	sharedDealt = 0;
	for(int seedValue = 1; seedValue <= 6; ++seedValue)
	{
		SCOPED_TRACE(testing::Message() << "seed " << seedValue);
		auto * dragon = addStack(BattleSide::ATTACKER, creatureByName("core:redDragon"), BattleHex(3, 5), 3);
		auto * front = addStack(BattleSide::DEFENDER, creatureByName("core:swordsman"), BattleHex(10, 5), 20);
		auto * behind = bystander(BattleSide::DEFENDER, "core:pikeman", BattleHex(11, 5), 30);
		ASSERT_TRUE(dragon && front && behind);
		calm(dragon, front);
		const BattleHex from(9, 5);
		const int distance = static_cast<int>(battle()->battleGetDistances(dragon, dragon->getPosition())[from.toInt()]);
		ASSERT_GT(distance, 0);
		const auto description = engagement::meleeEngagement(*battle(), *dragon, *front, {from, distance, distance});
		ASSERT_TRUE(description.supported()) << description.unsupported;
		EXPECT_TRUE(std::ranges::any_of(description.shares, [behind](const auto & share) { return share.victim == behind->unitId(); }));
		verify(description, dragon, front, seedValue, [&]
		{
			battle()->activeStack = dragon->unitId();
			return gameHandler->battles->makePlayerBattleAction(BattleID(0), battle()->sideToPlayer(dragon->unitSide()),
				BattleAction::makeMeleeAttack(dragon, front->getPosition(), from));
		}, {behind});
		removeAll({behind});
	}
	EXPECT_GT(sharedDealt, 0);
}

TEST_F(EngagementSharesTest, FrenzyReachesTheStackBehindTheBreath)
{
	namespace engagement = battle::engagement;
	startGame();
	startBattle();
	beginCombat();
	for(int seedValue = 1; seedValue <= 6; ++seedValue)
	{
		SCOPED_TRACE(testing::Message() << "seed " << seedValue);
		auto * dragon = addStack(BattleSide::ATTACKER, creatureByName("core:redDragon"), BattleHex(5, 5), 3);
		auto * front = addStack(BattleSide::DEFENDER, creatureByName("core:swordsman"), BattleHex(6, 5), 20);
		auto * behind = bystander(BattleSide::DEFENDER, "core:pikeman", BattleHex(7, 5), 30);
		ASSERT_TRUE(dragon && front && behind);
		calm(dragon, front);
		dragon->addNewBonus(std::make_shared<Bonus>(BonusDuration::UNTIL_ATTACK, BonusType::IN_FRENZY, BonusSource::SPELL_EFFECT, 100,
			BonusSourceID(SpellID(SpellID::FRENZY))));
		const auto description = engagement::meleeEngagement(*battle(), *dragon, *front, {dragon->getPosition()});
		ASSERT_TRUE(description.supported()) << description.unsupported;
		verify(description, dragon, front, seedValue, [&] { return attack(dragon, front->getPosition()); }, {behind});
		removeAll({behind});
	}
}

TEST_F(EngagementSharesTest, AttackHexHighlightMatchesEngagementSharesAndWildChanceSparesFriends)
{
	historicalSylvan = true;
	startGame();
	startBattle();
	beginCombat();

	// 1. Ordinary Green Dragon breath: attack-hex highlight includes both target and friendly stack behind it.
	{
		auto * dragon = addStack(BattleSide::ATTACKER, creatureByName("core:greenDragon"), BattleHex(5, 5), 3);
		auto * front = addStack(BattleSide::DEFENDER, creatureByName("core:swordsman"), BattleHex(6, 5), 20);
		auto * allyBehind = bystander(BattleSide::ATTACKER, "core:pikeman", BattleHex(7, 5), 20);
		ASSERT_TRUE(dragon && front && allyBehind);
		const auto hexes = battle()->battleGetAttackedHexes(dragon, front->getPosition(), dragon->getPosition());
		EXPECT_TRUE(hexes.contains(front->getPosition()));
		EXPECT_TRUE(hexes.contains(allyBehind->getPosition())) << "ordinary breath hits friendly stack behind target";
		removeAll({allyBehind});
		remove(dragon, front);
	}

	// 2. Wild Chance breath: engagement shares and attack-hex highlight both spare the friendly stack behind target.
	{
		ASSERT_NO_FATAL_FAILURE(train(attackerSideHero, "sylvanLuck", {"elvenPrecision", "wildChance"}));
		auto * dragon = addStack(BattleSide::ATTACKER, creatureByName("core:greenDragon"), BattleHex(5, 5), 3);
		auto * front = addStack(BattleSide::DEFENDER, creatureByName("core:swordsman"), BattleHex(6, 5), 20);
		auto * allyBehind = bystander(BattleSide::ATTACKER, "core:pikeman", BattleHex(7, 5), 20);
		ASSERT_TRUE(dragon && front && allyBehind);
		const auto hexes = battle()->battleGetAttackedHexes(dragon, front->getPosition(), dragon->getPosition());
		EXPECT_TRUE(hexes.contains(front->getPosition()));
		EXPECT_FALSE(hexes.contains(allyBehind->getPosition())) << "Wild Chance breath spares friendly stack behind target";
		removeAll({allyBehind});
		remove(dragon, front);
	}

	// 3. Chaos Hydra multi-hex attack: highlights adjacent enemies, excludes adjacent friends.
	{
		auto * hydra = addStack(BattleSide::ATTACKER, creatureByName("core:chaosHydra"), BattleHex(5, 5), 3);
		auto * front = addStack(BattleSide::DEFENDER, creatureByName("core:swordsman"), BattleHex(6, 5), 20);
		auto * enemyBeside = bystander(BattleSide::DEFENDER, "core:pikeman", BattleHex(5, 4), 20);
		auto * allyBeside = bystander(BattleSide::ATTACKER, "core:pikeman", BattleHex(5, 6), 20);
		ASSERT_TRUE(hydra && front && enemyBeside && allyBeside);
		const auto hexes = battle()->battleGetAttackedHexes(hydra, front->getPosition(), hydra->getPosition());
		EXPECT_TRUE(hexes.contains(front->getPosition()));
		EXPECT_TRUE(hexes.contains(enemyBeside->getPosition()));
		EXPECT_FALSE(hexes.contains(allyBeside->getPosition()));
		removeAll({enemyBeside, allyBeside});
		remove(hydra, front);
	}
}
