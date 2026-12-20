/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"

#include "EngagementForecastFixture.h"
#include "EngagementStateGuard.h"
#include "../../../lib/CCreatureHandler.h"
#include "../../../lib/GameLibrary.h"
#include "../../../lib/entities/hero/CHero.h"
#include "../../../lib/entities/hero/CHeroClass.h"
#include "../../../lib/entities/hero/CHeroHandler.h"
#include "../../../lib/mapObjects/CGHeroInstance.h"
#include "../../../lib/battle/NewHorizonsArmorer.h"
#include "../../../lib/battle/NewHorizonsCombatSkills.h"
#include "../../../lib/battle/NewHorizonsOffense.h"
#include "../../../lib/battle/NewHorizonsFocusMagic.h"
#include "../../../lib/bonuses/Bonus.h"
#include "../../../lib/json/JsonNode.h"
#include "../../../lib/networkPacks/PacksForClientBattle.h"

#include <set>
#include <sstream>

/// The guard of engagementGuard over the shipped creatures and the heroes' perks.
class EngagementStateGuardTest : public engagementTest::EngagementForecastFixture
{
protected:
	engagementGuard::Tally tally;

	template<typename Act>
	void guard(const battle::engagement::Engagement & description, CStack * attacker, CStack * defender, Act && act)
	{
		engagementGuard::guard(*this, description, attacker, defender, std::forward<Act>(act), tally);
	}

	void guardMelee(const char * striker, const char * target, int attackers = 10, int defenders = 300, const Prepare & prepare = {})
	{
		auto * attacker = addStack(BattleSide::ATTACKER, creatureByName(striker), BattleHex(5, 5), attackers);
		auto * defender = addStack(BattleSide::DEFENDER, creatureByName(target), BattleHex(6, 5), defenders);
		ASSERT_TRUE(attacker && defender);
		calm(attacker, defender);
		if(prepare)
			prepare(attacker, defender);
		guard(battle::engagement::meleeEngagement(*battle(), *attacker, *defender, {attacker->getPosition()}), attacker, defender,
			[&] { return attack(attacker, defender->getPosition()); });
		remove(attacker, defender);
	}

	/// Stacks of `side` that stand beside an attack and leave with it.
	std::vector<const CStack *> bystanders;

	void stand(BattleSide side, BattleHex hex)
	{
		if(auto * stack = addStack(side, creatureByName("core:swordsman"), hex, 50))
			bystanders.push_back(stack);
		else
			ADD_FAILURE() << "a bystander at " << hex.toInt();
	}

	void leave(const CStack * attacker, const CStack * defender)
	{
		BattleUnitsChanged pack;
		pack.battleID = BattleID(0);
		for(const auto * stack : bystanders)
			pack.changedStacks.emplace_back(stack->unitId(), UnitChanges::EOperation::REMOVE);
		bystanders.clear();
		if(!pack.changedStacks.empty())
			gameHandler->sendAndApply(pack);
		remove(attacker, defender);
	}

	/// `striker` moves from (2, 5) to (5, 5) and strikes `target`, when its speed takes it there.
	void guardAfterMove(const char * striker, const char * target)
	{
		auto * attacker = addStack(BattleSide::ATTACKER, creatureByName(striker), BattleHex(2, 5), 10);
		auto * defender = addStack(BattleSide::DEFENDER, creatureByName(target), BattleHex(6, 5), 300);
		ASSERT_TRUE(attacker && defender);
		calm(attacker, defender);
		const BattleHex from(5, 5);
		const auto distance = static_cast<int>(battle()->battleGetDistances(attacker, attacker->getPosition())[from.toInt()]);
		if(distance > 0 && distance <= static_cast<int>(attacker->getMovementRange()))
		{
			const battle::engagement::Leg leg{from, distance, attacker->hasBonusOfType(BonusType::FLYING) ? distance : 0};
			guard(battle::engagement::meleeEngagement(*battle(), *attacker, *defender, leg), attacker, defender, [&]
			{
				battle()->activeStack = attacker->unitId();
				return gameHandler->battles->makePlayerBattleAction(BattleID(0), battle()->sideToPlayer(attacker->unitSide()),
					BattleAction::makeMeleeAttack(attacker, defender->getPosition(), from));
			});
		}
		remove(attacker, defender);
	}

	/// `striker` strikes a Swordsman stack with enemies beside it and behind it, and a friend beside.
	void guardBeside(const char * striker, bool ranged)
	{
		const auto strikerId = creatureByName(striker);
		int dist = 10;
		if(ranged)
			if(const auto * cr = strikerId.toCreature())
				if(const auto lim = cr->getBonus(Selector::type()(BonusType::LIMITED_SHOOTING_RANGE)); lim && lim->val > 0)
					dist = std::clamp<int>(lim->val, 2, 10);
		const BattleHex from(ranged ? (12 - dist) : 5, 5);
		const BattleHex at(ranged ? 12 : 6, 5);
		auto * attacker = addStack(BattleSide::ATTACKER, strikerId, from, 10);
		auto * defender = addStack(BattleSide::DEFENDER, creatureByName("core:swordsman"), at, 300);
		ASSERT_TRUE(attacker && defender);
		calm(attacker, defender);
		stand(BattleSide::DEFENDER, at.copyToNorthWest());
		stand(BattleSide::DEFENDER, at.copyToEast());
		stand(BattleSide::ATTACKER, from.copyToSouthEast());
		if(ranged)
			guard(battle::engagement::rangedEngagement(*battle(), *attacker, *defender), attacker, defender,
				[&] { return shoot(attacker, defender); });
		else
			guard(battle::engagement::meleeEngagement(*battle(), *attacker, *defender, {attacker->getPosition()}), attacker,
				defender, [&] { return attack(attacker, defender->getPosition()); });
		leave(attacker, defender);
	}

	/// Every shipped creature's attacks: it strikes and is struck, shoots, and, `around`, strikes
	/// after a move and beside other stacks.
	void sweep(bool around)
	{
		for(const auto & creature : LIBRARY->creh->objects)
		{
			if(!creature || creature->special)
				continue;
			const auto name = creature->getJsonKey();
			const bool shooter = creature->hasBonusOfType(BonusType::SHOOTER);
			for(const auto * partner : {"core:swordsman", "core:marksman"})
			{
				SCOPED_TRACE(testing::Message() << name << " strikes " << partner);
				tally.label = name + " strikes " + partner;
				ASSERT_NO_FATAL_FAILURE(guardMelee(name.c_str(), partner));
			}
			SCOPED_TRACE(testing::Message() << name);
			tally.label = name + " struck";
			ASSERT_NO_FATAL_FAILURE(guardMelee("core:swordsman", name.c_str()));
			if(shooter)
			{
				tally.label = name + " shoots";
				ASSERT_NO_FATAL_FAILURE(guardVolley(name.c_str(), "core:marksman"));
			}
			if(!around)
				continue;
			tally.label = name + " moves";
			ASSERT_NO_FATAL_FAILURE(guardAfterMove(name.c_str(), "core:swordsman"));
			tally.label = name + " beside";
			ASSERT_NO_FATAL_FAILURE(guardBeside(name.c_str(), false));
			if(shooter)
			{
				tally.label = name + " shoots beside";
				ASSERT_NO_FATAL_FAILURE(guardBeside(name.c_str(), true));
			}
		}
	}

	void guardVolley(const char * shooterName, const char * targetName, int attackers = 10, int defenders = 300)
	{
		const auto shooterId = creatureByName(shooterName);
		int dist = 10;
		if(const auto * cr = shooterId.toCreature())
			if(const auto lim = cr->getBonus(Selector::type()(BonusType::LIMITED_SHOOTING_RANGE)); lim && lim->val > 0)
				dist = std::clamp<int>(lim->val, 2, 10);
		auto * shooter = addStack(BattleSide::ATTACKER, shooterId, BattleHex(12 - dist, 5), attackers);
		auto * target = addStack(BattleSide::DEFENDER, creatureByName(targetName), BattleHex(12, 5), defenders);
		ASSERT_TRUE(shooter && target);
		calm(shooter, target);
		guard(battle::engagement::rangedEngagement(*battle(), *shooter, *target), shooter, target,
			[&] { return shoot(shooter, target); });
		remove(shooter, target);
	}

	/// `striker` strikes so few `target` that its first blow kills some of them, or (`wipe`) all.
	void guardFew(const char * striker, const char * target, bool wipe)
	{
		auto * attacker = addStack(BattleSide::ATTACKER, creatureByName(striker), BattleHex(5, 5), 10);
		auto * probe = addStack(BattleSide::DEFENDER, creatureByName(target), BattleHex(6, 5), 1);
		ASSERT_TRUE(attacker && probe);
		calm(attacker, probe);
		const auto killed = battle()->calculateDmgRange(BattleAttackInfo(attacker, probe, 0, false)).damage.max
			/ std::max<int64_t>(1, probe->getMaxHealth());
		remove(attacker, probe);
		const auto count = wipe ? std::max<int64_t>(1, killed) : killed + std::max<int64_t>(1, killed);
		guardMelee(striker, target, 10, static_cast<int>(std::min<int64_t>(count, 300)));
	}

	/// Every shipped creature strikes, and is struck by, stacks so small its blows kill.
	void sweepFew()
	{
		for(const auto & creature : LIBRARY->creh->objects)
		{
			if(!creature || creature->special)
				continue;
			const auto name = creature->getJsonKey();
			for(const bool wipe : {false, true})
			{
				const std::string size = wipe ? " wiped" : " thinned";
				for(const auto * partner : {"core:swordsman", "core:marksman"})
				{
					tally.label = name + size + " " + partner;
					ASSERT_NO_FATAL_FAILURE(guardFew(name.c_str(), partner, wipe));
				}
				tally.label = name + size + " by core:swordsman";
				ASSERT_NO_FATAL_FAILURE(guardFew("core:swordsman", name.c_str(), wipe));
			}
		}
	}
};

TEST_F(EngagementStateGuardTest, EveryShippedCreatureAgainstFewLeavesTheUnitsAsTheServerDoes)
{
	startGame();
	startBattle();
	beginCombat();
	ASSERT_NO_FATAL_FAILURE(sweepFew());
	EXPECT_GT(tally.guarded, 600);
	std::cerr << "guarded " << tally.guarded << " attacks, left out " << tally.skipped << "\n";
	// The causes the forecast tests pin: what kills a few in one blow rolls as it does against many.
	const std::map<std::string, std::set<std::string>> expected{
		{"a chance struck only when asked", {
			"core:mightyGorgon thinned core:marksman",
			"core:mightyGorgon thinned core:swordsman"}},
		{"a double damage chance", {
			"core:dreadKnight thinned by core:swordsman",
			"core:dreadKnight thinned core:marksman",
			"core:dreadKnight thinned core:swordsman",
			"core:dreadKnight wiped by core:swordsman",
			"core:dreadKnight wiped core:marksman",
			"core:dreadKnight wiped core:swordsman"}},
		{"after-hit rolls", {
			"core:basilisk thinned by core:swordsman",
			"core:basilisk thinned core:marksman",
			"core:basilisk thinned core:swordsman",
			"core:blackKnight thinned by core:swordsman",
			"core:blackKnight thinned core:marksman",
			"core:blackKnight thinned core:swordsman",
			"core:blackKnight wiped by core:swordsman",
			"core:ghostDragon thinned by core:swordsman",
			"core:ghostDragon thinned core:marksman",
			"core:ghostDragon thinned core:swordsman",
			"core:ghostDragon wiped by core:swordsman",
			"core:greaterBasilisk thinned by core:swordsman",
			"core:greaterBasilisk thinned core:marksman",
			"core:greaterBasilisk thinned core:swordsman",
			"core:iceElemental thinned by core:swordsman",
			"core:iceElemental thinned core:marksman",
			"core:iceElemental thinned core:swordsman",
			"core:iceElemental wiped by core:swordsman",
			"core:medusa thinned by core:swordsman",
			"core:medusa thinned core:marksman",
			"core:medusa thinned core:swordsman",
			"core:medusaQueen thinned by core:swordsman",
			"core:medusaQueen thinned core:marksman",
			"core:medusaQueen thinned core:swordsman",
			"core:mummy thinned by core:swordsman",
			"core:mummy thinned core:marksman",
			"core:mummy thinned core:swordsman",
			"core:rustDragon thinned by core:swordsman",
			"core:rustDragon thinned core:marksman",
			"core:rustDragon thinned core:swordsman",
			"core:rustDragon wiped by core:swordsman",
			"core:scorpicore thinned by core:swordsman",
			"core:scorpicore thinned core:marksman",
			"core:scorpicore thinned core:swordsman",
			"core:scorpicore wiped by core:swordsman",
			"core:thunderbird thinned by core:swordsman",
			"core:thunderbird thinned core:marksman",
			"core:thunderbird thinned core:swordsman",
			"core:unicorn thinned by core:swordsman",
			"core:unicorn thinned core:marksman",
			"core:unicorn thinned core:swordsman",
			"core:unicorn wiped by core:swordsman",
			"core:warUnicorn thinned by core:swordsman",
			"core:warUnicorn thinned core:marksman",
			"core:warUnicorn thinned core:swordsman",
			"core:warUnicorn wiped by core:swordsman",
			"core:wyvernMonarch thinned by core:swordsman",
			"core:wyvernMonarch thinned core:marksman",
			"core:wyvernMonarch thinned core:swordsman",
			"core:wyvernMonarch wiped by core:swordsman",
			"core:zombieLord thinned by core:swordsman",
			"core:zombieLord thinned core:marksman",
			"core:zombieLord thinned core:swordsman",
			"core:zombieLord wiped core:swordsman",
			"new-horizons:faerie thinned by core:swordsman",
			"new-horizons:faerie thinned core:marksman",
			"new-horizons:faerie thinned core:swordsman",
			"new-horizons:faerie wiped core:swordsman"}},
		{"not shown: too many outcomes", {
			"core:efreetSultan thinned core:marksman",
			"core:efreetSultan wiped core:marksman"}}};
	EXPECT_EQ(tally.left, expected) << tally.written();
}

TEST_F(EngagementStateGuardTest, EveryShippedCreatureLeavesTheUnitsAsTheServerDoes)
{
	startGame();
	startBattle();
	beginCombat();
	ASSERT_NO_FATAL_FAILURE(sweep(true));
	EXPECT_GT(tally.guarded, 700);
	std::cerr << "guarded " << tally.guarded << " attacks, left out " << tally.skipped << "\n";
	// Every attack left out, and every one whose forecast is not shown, by cause.
	const std::map<std::string, std::set<std::string>> expected{
		{"a chance struck only when asked", {
			"core:mightyGorgon beside",
			"core:mightyGorgon moves",
			"core:mightyGorgon strikes core:marksman",
			"core:mightyGorgon strikes core:swordsman"}},
		{"a double damage chance", {
			"core:dreadKnight beside",
			"core:dreadKnight moves",
			"core:dreadKnight strikes core:marksman",
			"core:dreadKnight strikes core:swordsman",
			"core:dreadKnight struck"}},
		{"after-hit rolls", {
			"core:basilisk beside",
			"core:basilisk moves",
			"core:basilisk strikes core:marksman",
			"core:basilisk strikes core:swordsman",
			"core:blackKnight beside",
			"core:blackKnight moves",
			"core:blackKnight strikes core:marksman",
			"core:blackKnight strikes core:swordsman",
			"core:ghostDragon beside",
			"core:ghostDragon moves",
			"core:ghostDragon strikes core:marksman",
			"core:ghostDragon strikes core:swordsman",
			"core:greaterBasilisk beside",
			"core:greaterBasilisk moves",
			"core:greaterBasilisk strikes core:marksman",
			"core:greaterBasilisk strikes core:swordsman",
			"core:iceElemental beside",
			"core:iceElemental moves",
			"core:iceElemental strikes core:marksman",
			"core:iceElemental strikes core:swordsman",
			"core:medusa beside",
			"core:medusa moves",
			"core:medusa strikes core:marksman",
			"core:medusa strikes core:swordsman",
			"core:medusaQueen beside",
			"core:medusaQueen moves",
			"core:medusaQueen strikes core:marksman",
			"core:medusaQueen strikes core:swordsman",
			"core:mummy beside",
			"core:mummy moves",
			"core:mummy strikes core:marksman",
			"core:mummy strikes core:swordsman",
			"core:rustDragon beside",
			"core:rustDragon moves",
			"core:rustDragon strikes core:marksman",
			"core:rustDragon strikes core:swordsman",
			"core:scorpicore beside",
			"core:scorpicore moves",
			"core:scorpicore strikes core:marksman",
			"core:scorpicore strikes core:swordsman",
			"core:thunderbird beside",
			"core:thunderbird moves",
			"core:thunderbird strikes core:marksman",
			"core:thunderbird strikes core:swordsman",
			"core:unicorn beside",
			"core:unicorn moves",
			"core:unicorn strikes core:marksman",
			"core:unicorn strikes core:swordsman",
			"core:warUnicorn beside",
			"core:warUnicorn moves",
			"core:warUnicorn strikes core:marksman",
			"core:warUnicorn strikes core:swordsman",
			"core:wyvernMonarch beside",
			"core:wyvernMonarch moves",
			"core:wyvernMonarch strikes core:marksman",
			"core:wyvernMonarch strikes core:swordsman",
			"core:zombieLord beside",
			"core:zombieLord moves",
			"core:zombieLord strikes core:marksman",
			"core:zombieLord strikes core:swordsman",
			"core:zombieLord struck",
			"new-horizons:faerie beside",
			"new-horizons:faerie moves",
			"new-horizons:faerie strikes core:marksman",
			"new-horizons:faerie strikes core:swordsman"}},
		{"not shown: too many outcomes", {
			"core:efreetSultan strikes core:marksman"}},
	};
	EXPECT_EQ(tally.left, expected) << tally.written();
}

TEST_F(EngagementStateGuardTest, EveryShippedCreatureUnderTrainedHeroesLeavesTheUnitsAsTheServerDoes)
{
	startGame();
	// Perks of either hero that change what an attack deals or which blows it makes.
	ASSERT_NO_FATAL_FAILURE(learn(attackerSideHero, newHorizonsOffense::SKILL,
		{"new-horizons:offense.shockAssault", newHorizonsOffense::VENGEANCE, newHorizonsOffense::NO_QUARTER}));
	ASSERT_NO_FATAL_FAILURE(learn(defenderSideHero, newHorizonsArmorer::SKILL_ID,
		{newHorizonsCombatSkills::PAVISE_PERK_ID, "new-horizons:armorer.defiant", newHorizonsCombatSkills::BASTION_PERK_ID}));
	ASSERT_NO_FATAL_FAILURE(train(defenderSideHero, "battlecraft", {"entrench", "preEmptiveStrike"}));
	startBattle();
	beginCombat();
	ASSERT_NO_FATAL_FAILURE(sweep(false));
	EXPECT_GT(tally.guarded, 300);
	std::cerr << "guarded " << tally.guarded << " attacks, left out " << tally.skipped << "\n";
	const std::map<std::string, std::set<std::string>> expected{
		{"a chance struck only when asked", {
			"core:mightyGorgon strikes core:marksman",
			"core:mightyGorgon strikes core:swordsman"}},
		{"a double damage chance", {
			"core:dreadKnight strikes core:marksman",
			"core:dreadKnight strikes core:swordsman",
			"core:dreadKnight struck"}},
		{"after-hit rolls", {
			"core:basilisk strikes core:marksman",
			"core:basilisk strikes core:swordsman",
			"core:blackKnight strikes core:marksman",
			"core:blackKnight strikes core:swordsman",
			"core:ghostDragon strikes core:marksman",
			"core:ghostDragon strikes core:swordsman",
			"core:greaterBasilisk strikes core:marksman",
			"core:greaterBasilisk strikes core:swordsman",
			"core:iceElemental strikes core:marksman",
			"core:iceElemental strikes core:swordsman",
			"core:medusa strikes core:marksman",
			"core:medusa strikes core:swordsman",
			"core:medusaQueen strikes core:marksman",
			"core:medusaQueen strikes core:swordsman",
			"core:mummy strikes core:marksman",
			"core:mummy strikes core:swordsman",
			"core:rustDragon strikes core:marksman",
			"core:rustDragon strikes core:swordsman",
			"core:scorpicore strikes core:marksman",
			"core:scorpicore strikes core:swordsman",
			"core:thunderbird strikes core:marksman",
			"core:thunderbird strikes core:swordsman",
			"core:unicorn strikes core:marksman",
			"core:unicorn strikes core:swordsman",
			"core:warUnicorn strikes core:marksman",
			"core:warUnicorn strikes core:swordsman",
			"core:wyvernMonarch strikes core:marksman",
			"core:wyvernMonarch strikes core:swordsman",
			"core:zombieLord strikes core:marksman",
			"core:zombieLord strikes core:swordsman",
			"core:zombieLord struck",
			"new-horizons:faerie strikes core:marksman",
			"new-horizons:faerie strikes core:swordsman"}},
		{"not shown: too many outcomes", {
			"core:efreetSultan strikes core:marksman"}},
	};
	EXPECT_EQ(tally.left, expected) << tally.written();
}

TEST_F(EngagementStateGuardTest, DeadeyeAndSuppressionLeaveTheUnitsAsTheServerDoes)
{
	startGame();
	ASSERT_NO_FATAL_FAILURE(train(attackerSideHero, "archery", {"pointBlankShot", "suppression", "deadeye"}));
	startBattle();
	beginCombat();
	for(const auto * shooter : {"core:marksman", "core:archer", "core:grandElf"})
	{
		SCOPED_TRACE(shooter);
		ASSERT_NO_FATAL_FAILURE(guardVolley(shooter, "core:marksman"));
		ASSERT_NO_FATAL_FAILURE(guardVolley(shooter, "core:swordsman"));
	}
	EXPECT_EQ(tally.guarded, 6);
}

TEST_F(EngagementStateGuardTest, CrossfireAndRainOfArrowsLeaveTheUnitsAsTheServerDoes)
{
	startGame();
	ASSERT_NO_FATAL_FAILURE(train(attackerSideHero, "archery", {"targetCaller", "crossfire", "rainOfArrows"}));
	startBattle();
	beginCombat();
	for(const auto * shooter : {"core:marksman", "core:archer"})
	{
		SCOPED_TRACE(shooter);
		ASSERT_NO_FATAL_FAILURE(guardVolley(shooter, "core:marksman"));
	}
	EXPECT_EQ(tally.guarded, 2);
}

TEST_F(EngagementStateGuardTest, BulwarkPerksLeaveTheUnitsAsTheServerDoes)
{
	startGame();
	ASSERT_NO_FATAL_FAILURE(train(defenderSideHero, "bulwarkOfTheMire", {"thickHide", "mireGrip", "immovable"}));
	startBattle();
	beginCombat();
	// Immovable and Mire Grip answer only a stack that defends.
	const auto defending = [this](CStack *, CStack * defender)
	{
		spend(defender, [](battle::CUnitState & state) { state.defending = true; });
	};
	for(const auto * striker : {"core:swordsman", "core:crusader"})
	{
		SCOPED_TRACE(striker);
		ASSERT_NO_FATAL_FAILURE(guardMelee(striker, "core:swordsman", 10, 300, defending));
	}
	EXPECT_EQ(tally.guarded, 2);
}

TEST_F(EngagementStateGuardTest, ToxicSpinesLeaveTheUnitsAsTheServerDoes)
{
	startGame();
	ASSERT_NO_FATAL_FAILURE(train(defenderSideHero, "bulwarkOfTheMire", {"toxicSpines", "sharedCover", "vengefulMire"}));
	startBattle();
	beginCombat();
	// The reflection of a Defending stack poisons its melee attacker.
	const auto defending = [this](CStack *, CStack * defender)
	{
		spend(defender, [](battle::CUnitState & state) { state.defending = true; });
	};
	for(const auto * striker : {"core:swordsman", "core:crusader"})
	{
		SCOPED_TRACE(striker);
		ASSERT_NO_FATAL_FAILURE(guardMelee(striker, "core:swordsman", 10, 300, defending));
	}
	EXPECT_EQ(tally.guarded, 2);
}

TEST_F(EngagementStateGuardTest, LastStandsDefendStanceMeetsTheSecondBlow)
{
	startGame();
	ASSERT_NO_FATAL_FAILURE(train(defenderSideHero, "armorer", {"pavise", "veteran", "lastStand"}));
	ASSERT_NO_FATAL_FAILURE(train(defenderSideHero, "battlecraft", {"entrench", "preEmptiveStrike", "battlefieldMastery"}));
	startBattle();
	beginCombat();
	// The first blow is lethal; Last Stand keeps one creature, which then Defends, so the
	// Crusaders' second blow meets its Defense and Battlecraft's pre-emptive strike.
	auto * attacker = addStack(BattleSide::ATTACKER, creatureByName("core:crusader"), BattleHex(5, 5), 40);
	auto * defender = addStack(BattleSide::DEFENDER, creatureByName("core:swordsman"), BattleHex(6, 5), 3);
	ASSERT_TRUE(attacker && defender);
	calm(attacker, defender);
	ASSERT_TRUE(newHorizonsArmorer::canTriggerLastStand(defenderSideHero, defender));
	ASSERT_NO_FATAL_FAILURE(guard(battle::engagement::meleeEngagement(*battle(), *attacker, *defender,
		{attacker->getPosition()}), attacker, defender, [&] { return attack(attacker, defender->getPosition()); }));
	EXPECT_TRUE(battle()->armorerLastStandUsed(BattleSide::DEFENDER));
	EXPECT_EQ(tally.guarded, 1);
}

TEST_F(EngagementStateGuardTest, ShroudFlankPerksLeaveTheUnitsAsTheServerDoes)
{
	startGame();
	ASSERT_NO_FATAL_FAILURE(train(attackerSideHero, "shroudOfMalassa", {"shadowAssault", "evasiveShroud", "encircledDoom"}));
	startBattle();
	beginCombat();
	// A rear attack: the attacker's ally stands on the target's other side.
	for(const auto * striker : {"core:swordsman", "core:crusader"})
	{
		SCOPED_TRACE(striker);
		auto * defender = addStack(BattleSide::DEFENDER, creatureByName("core:swordsman"), BattleHex(81), 300);
		auto * attacker = addStack(BattleSide::ATTACKER, creatureByName(striker), BattleHex(82), 10);
		auto * ally = addStack(BattleSide::ATTACKER, creatureByName("core:pikeman"), BattleHex(80), 10);
		ASSERT_TRUE(attacker && defender && ally);
		calm(attacker, defender);
		ASSERT_TRUE(battle()->battleIsShroudFlankingAttack(BattleAttackInfo(attacker, defender, 0, false)));
		ASSERT_NO_FATAL_FAILURE(guard(battle::engagement::meleeEngagement(*battle(), *attacker, *defender,
			{attacker->getPosition()}), attacker, defender, [&] { return attack(attacker, defender->getPosition()); }));
		remove(attacker, defender);
		BattleUnitsChanged pack;
		pack.battleID = BattleID(0);
		pack.changedStacks.emplace_back(ally->unitId(), UnitChanges::EOperation::REMOVE);
		gameHandler->sendAndApply(pack);
	}
	EXPECT_EQ(tally.guarded, 2);
}

TEST_F(EngagementStateGuardTest, SoulHarvestAndFocusMagicLeaveTheUnitsAsTheServerDoes)
{
	startGame();
	startBattle();
	beginCombat();
	// Ghosts that kill grow by what they kill.
	ASSERT_NO_FATAL_FAILURE(guardMelee("new-horizons:ghost", "core:peasant", 60, 300));
	ASSERT_NO_FATAL_FAILURE(guardMelee("core:swordsman", "new-horizons:ghost", 60, 40));
	// Each focused shot pays one charge.
	const auto focus = SpellID(SpellID::decode(newHorizonsFocusMagic::SPELL));
	for(const auto * shooter : {"core:swordsman", "core:marksman"})
	{
		SCOPED_TRACE(shooter);
		auto * focused = addStack(BattleSide::ATTACKER, creatureByName(shooter), BattleHex(6, 5), 10);
		auto * target = addStack(BattleSide::DEFENDER, creatureByName("core:pikeman"), BattleHex(12, 5), 300);
		ASSERT_TRUE(focused && target);
		calm(focused, target);
		for(const auto & bonus : newHorizonsFocusMagic::magicShotEnchantment(*focused, focus, 1))
			focused->addNewBonus(std::make_shared<Bonus>(bonus));
		focused->shots.reset();
		ASSERT_TRUE(focused->isShooter());
		ASSERT_NO_FATAL_FAILURE(guard(battle::engagement::rangedEngagement(*battle(), *focused, *target), focused, target,
			[&] { return shoot(focused, target); }));
		remove(focused, target);
	}
	EXPECT_EQ(tally.guarded, 4);
}

/// A Cart and the shooter its primary-hit results belong to.
struct CartShooter
{
	const char * cart;
	const char * shooter;
};

class EngagementCartGuardTest : public EngagementStateGuardTest, public testing::WithParamInterface<CartShooter>
{
};

TEST_P(EngagementCartGuardTest, PrimaryHitResultsLeaveTheUnitsAsTheServerDoes)
{
	const auto [cart, shooter] = GetParam();
	startGame();
	attackerSideHero->setSecSkillLevel(SecondarySkill(SecondarySkill::decode("new-horizons:warMachines")),
		MasteryLevel::EXPERT, ChangeValueMode::ABSOLUTE);
	attackerSideHero->setSecSkillLevel(SecondarySkill(SecondarySkill::decode("new-horizons:quartermaster")),
		MasteryLevel::EXPERT, ChangeValueMode::ABSOLUTE);
	giveArtifact(attackerSideHero, ArtifactID(ArtifactID::decode(cart)), ArtifactPosition::MACH2);
	startBattle();
	beginCombat();
	ASSERT_NO_FATAL_FAILURE(guardVolley(shooter, "core:swordsman"));
	ASSERT_NO_FATAL_FAILURE(guardVolley(shooter, "core:marksman"));
	EXPECT_EQ(tally.guarded, 2);
}

INSTANTIATE_TEST_SUITE_P(Carts, EngagementCartGuardTest, testing::ValuesIn(std::vector<CartShooter>{
	{"new-horizons:arcaneCapacitor", "core:mage"}, {"new-horizons:hellforge", "core:gog"},
	{"new-horizons:venomCauldron", "core:lizardman"}}),
	[](const testing::TestParamInfo<CartShooter> & info) { return std::string(info.param.shooter).substr(5); });

TEST_F(EngagementStateGuardTest, EveryHerosSpecialtyLeavesTheUnitsAsTheServerDoes)
{
	startGame();
	startBattle();
	beginCombat();
	// Both sides fight under the hero; each creature of its faction attacks once.
	for(const auto & type : LIBRARY->heroh->objects)
	{
		if(!type || type->special || !type->heroClass)
			continue;
		attackerSideHero->setHeroType(type->getId());
		defenderSideHero->setHeroType(type->getId());
		for(const auto & creature : LIBRARY->creh->objects)
		{
			if(!creature || creature->special || creature->getFactionID() != type->heroClass->faction
				|| creature->getLevel() < 1 || creature->getLevel() > 7)
				continue;
			const auto name = creature->getJsonKey();
			SCOPED_TRACE(testing::Message() << type->getJsonKey() << ": " << name);
			if(creature->hasBonusOfType(BonusType::SHOOTER))
				ASSERT_NO_FATAL_FAILURE(guardVolley(name.c_str(), "core:marksman"));
			else
				ASSERT_NO_FATAL_FAILURE(guardMelee(name.c_str(), "core:swordsman"));
		}
	}
	EXPECT_GT(tally.guarded, 1000);
	std::cerr << "guarded " << tally.guarded << " attacks, left out " << tally.skipped << "\n";
}

/// One combat Skill, its perks split between the two heroes: each hero takes a basic, an advanced
/// and an expert perk, so the two halves cover every perk of the Skill but the second experts.
struct PerkHalf
{
	const char * skill;
	int half; ///< 0: the first two of each rank, 1: the next two
};

class EngagementPerkGuardTest : public EngagementStateGuardTest, public testing::WithParamInterface<PerkHalf>
{
protected:
	/// The perks of `rank` in config order; the deployment perks (Tactics, Redeployment, Grand
	/// Tactics) open a deployment phase, which no attack of this sweep plays.
	static std::vector<std::string> perksOf(const JsonNode & skill, const std::string & rank)
	{
		std::vector<std::string> result;
		for(const auto & perk : skill["perks"].Vector())
			if(perk["requires"].String() == rank && !perk["id"].String().ends_with("actics")
				&& !perk["id"].String().ends_with(".redeployment"))
				result.push_back(perk["id"].String().substr(perk["id"].String().find('.') + 1));
		return result;
	}
};

TEST_P(EngagementPerkGuardTest, LeavesTheUnitsAsTheServerDoes)
{
	const auto [name, half] = GetParam();
	startGame();
	const JsonNode perks(JsonPath::builtin("config/newHorizonsPerks"));
	const auto & skill = perks["skills"]["new-horizons:" + std::string(name)];
	ASSERT_FALSE(skill.isNull()) << name;
	const auto basic = perksOf(skill, "basic");
	const auto advanced = perksOf(skill, "advanced");
	const auto expert = perksOf(skill, "expert");
	ASSERT_FALSE(basic.empty() || advanced.empty() || expert.empty());
	for(auto * hero : {attackerSideHero, defenderSideHero})
	{
		const size_t pick = 2 * half + (hero == attackerSideHero ? 0 : 1);
		ASSERT_NO_FATAL_FAILURE(train(hero, name, {basic[pick % basic.size()].c_str(), advanced[pick % advanced.size()].c_str(),
			expert[pick % expert.size()].c_str()}));
	}
	startBattle();
	beginCombat();
	for(const auto side : {BattleSide::ATTACKER, BattleSide::DEFENDER})
	{
		const auto other = side == BattleSide::ATTACKER ? BattleSide::DEFENDER : BattleSide::ATTACKER;
		for(const auto & [striker, target] : std::initializer_list<std::pair<const char *, const char *>>{
			{"core:swordsman", "core:swordsman"}, {"core:crusader", "core:pikeman"}, {"core:zealot", "core:marksman"}})
		{
			SCOPED_TRACE(testing::Message() << striker << " strikes " << target << " for side " << static_cast<int>(side));
			auto * attacker = addStack(side, creatureByName(striker), BattleHex(side == BattleSide::ATTACKER ? 82 : 81), 10);
			auto * defender = addStack(other, creatureByName(target), BattleHex(side == BattleSide::ATTACKER ? 81 : 82), 300);
			ASSERT_TRUE(attacker && defender);
			calm(attacker, defender);
			guard(battle::engagement::meleeEngagement(*battle(), *attacker, *defender, {attacker->getPosition()}), attacker,
				defender, [&] { return attack(attacker, defender->getPosition()); });
			remove(attacker, defender);
		}
		SCOPED_TRACE(testing::Message() << "volley for side " << static_cast<int>(side));
		auto * shooter = addStack(side, creatureByName("core:marksman"), BattleHex(side == BattleSide::ATTACKER ? 5 : 12, 5), 10);
		auto * mark = addStack(other, creatureByName("core:marksman"), BattleHex(side == BattleSide::ATTACKER ? 12 : 5, 5), 300);
		ASSERT_TRUE(shooter && mark);
		calm(shooter, mark);
		guard(battle::engagement::rangedEngagement(*battle(), *shooter, *mark), shooter, mark, [&] { return shoot(shooter, mark); });
		remove(shooter, mark);
	}
	std::cerr << name << " " << half << ": guarded " << tally.guarded << " attacks, left out " << tally.skipped << "\n";
}

INSTANTIATE_TEST_SUITE_P(CombatSkills, EngagementPerkGuardTest, testing::ValuesIn(std::vector<PerkHalf>{
	{"offense", 0}, {"offense", 1}, {"armorer", 0}, {"armorer", 1}, {"archery", 0}, {"archery", 1},
	{"battlecraft", 0}, {"battlecraft", 1}, {"discipline", 0}, {"discipline", 1}, {"command", 0}, {"command", 1},
	{"luck", 0}, {"luck", 1}, {"sylvanLuck", 0}, {"sylvanLuck", 1}, {"shroudOfMalassa", 0}, {"shroudOfMalassa", 1},
	{"bloodrage", 0}, {"bloodrage", 1}, {"bulwarkOfTheMire", 0}, {"bulwarkOfTheMire", 1}, {"divineMandate", 0},
	{"divineMandate", 1}, {"warcasting", 0}, {"warcasting", 1}, {"warcast", 0}, {"warcast", 1},
	{"elementalRebirth", 0}, {"elementalRebirth", 1}}),
	[](const testing::TestParamInfo<PerkHalf> & info) { return std::string(info.param.skill) + std::to_string(info.param.half); });
