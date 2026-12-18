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

	void guardVolley(const char * shooterName, const char * targetName, int attackers = 10, int defenders = 300)
	{
		auto * shooter = addStack(BattleSide::ATTACKER, creatureByName(shooterName), BattleHex(2, 5), attackers);
		auto * target = addStack(BattleSide::DEFENDER, creatureByName(targetName), BattleHex(12, 5), defenders);
		ASSERT_TRUE(shooter && target);
		calm(shooter, target);
		guard(battle::engagement::rangedEngagement(*battle(), *shooter, *target), shooter, target,
			[&] { return shoot(shooter, target); });
		remove(shooter, target);
	}
};

TEST_F(EngagementStateGuardTest, EveryShippedCreatureLeavesTheUnitsAsTheServerDoes)
{
	startGame();
	startBattle();
	beginCombat();
	for(const auto & creature : LIBRARY->creh->objects)
	{
		if(!creature || creature->special)
			continue;
		const auto name = creature->getJsonKey();
		for(const auto * partner : {"core:swordsman", "core:marksman"})
		{
			SCOPED_TRACE(testing::Message() << name << " strikes " << partner);
			ASSERT_NO_FATAL_FAILURE(guardMelee(name.c_str(), partner));
		}
		{
			SCOPED_TRACE(testing::Message() << name << " struck by a swordsman");
			ASSERT_NO_FATAL_FAILURE(guardMelee("core:swordsman", name.c_str()));
		}
		if(!creature->hasBonusOfType(BonusType::SHOOTER))
			continue;
		SCOPED_TRACE(testing::Message() << name << " shoots");
		ASSERT_NO_FATAL_FAILURE(guardVolley(name.c_str(), "core:marksman"));
	}
	EXPECT_GT(tally.guarded, 300);
	std::cerr << "guarded " << tally.guarded << " attacks, left out " << tally.skipped << "\n";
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
		auto * focused = addStack(BattleSide::ATTACKER, creatureByName(shooter), BattleHex(2, 5), 10);
		auto * target = addStack(BattleSide::DEFENDER, creatureByName("core:pikeman"), BattleHex(12, 5), 300);
		ASSERT_TRUE(focused && target);
		calm(focused, target);
		for(const auto & bonus : newHorizonsFocusMagic::enchantment(*focused, focus))
			focused->addNewBonus(std::make_shared<Bonus>(bonus));
		ASSERT_TRUE(newHorizonsFocusMagic::active(*focused));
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
		auto * shooter = addStack(side, creatureByName("core:marksman"), BattleHex(side == BattleSide::ATTACKER ? 2 : 12, 5), 10);
		auto * mark = addStack(other, creatureByName("core:marksman"), BattleHex(side == BattleSide::ATTACKER ? 12 : 2, 5), 300);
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
