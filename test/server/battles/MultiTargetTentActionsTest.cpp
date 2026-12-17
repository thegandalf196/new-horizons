/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "HeroCommandFixture.h"
#include "../../../lib/battle/BattleAction.h"
#include "../../../lib/battle/CUnitState.h"
#include "../../../lib/battle/FirstAidTargeting.h"
#include "../../../lib/battle/tentActions/TentMultiTargetPlan.h"
#include "../../../lib/mapObjects/CGHeroInstance.h"
#include "../../../lib/modding/CModHandler.h"
#include "../../../lib/networkPacks/PacksForClientBattle.h"

namespace
{
class MultiTargetTentActionsTest : public HeroCommandFixture
{
protected:
	void SetUp() override
	{
		useRevisedOrders = true;
		HeroCommandFixture::SetUp();
		if(!vstd::contains(LIBRARY->modh->getActiveMods(), GameConstants::NEW_HORIZONS_MOD_SCOPE))
			GTEST_SKIP() << "Requires curated New Horizons content";
	}

	CStack * tent = nullptr;
	std::vector<CStack *> allies;
	std::vector<CStack *> enemies;

	void prepareBattle(const char * tentArtifact, const std::vector<std::pair<const char *, int>> & attackerArmy,
		const std::vector<std::pair<const char *, int>> & defenderArmy, const char * heroId = nullptr)
	{
		startGame();
		if(heroId)
			attackerSideHero->setHeroType(HeroTypeID(HeroTypeID::decode(heroId)));
		const SecondarySkill qm(SecondarySkill::decode("new-horizons:quartermaster"));
		attackerSideHero->setSecSkillLevel(qm, MasteryLevel::EXPERT, ChangeValueMode::ABSOLUTE);
		giveArtifact(attackerSideHero, ArtifactID(ArtifactID::decode(tentArtifact)), ArtifactPosition::MACH3);
		attackerSideHero->clearSlots();
		for(size_t i = 0; i < attackerArmy.size(); ++i)
			ASSERT_TRUE(attackerSideHero->setCreature(SlotID(static_cast<int>(i)),
				creatureByName(attackerArmy[i].first), attackerArmy[i].second));
		defenderSideHero->clearSlots();
		for(size_t i = 0; i < defenderArmy.size(); ++i)
			ASSERT_TRUE(defenderSideHero->setCreature(SlotID(static_cast<int>(i)),
				creatureByName(defenderArmy[i].first), defenderArmy[i].second));
		startBattle();
		for(const auto & stack : battle()->stacks)
		{
			if(stack->unitSide() == BattleSide::ATTACKER)
			{
				if(stack->isFirstAidTent())
					tent = stack.get();
				else
					allies.push_back(stack.get());
			}
			else if(!stack->hasBonusOfType(BonusType::SIEGE_WEAPON))
				enemies.push_back(stack.get());
		}
		ASSERT_NE(tent, nullptr);
		std::ranges::sort(allies, [](const CStack * a, const CStack * b) { return a->unitId() < b->unitId(); });
		std::ranges::sort(enemies, [](const CStack * a, const CStack * b) { return a->unitId() < b->unitId(); });
		beginCombat();
	}

	void placeStack(CStack * stack, BattleHex hex)
	{
		auto state = stack->acquireState();
		state->setPosition(hex);
		BattleUnitsChanged pack;
		pack.battleID = BattleID(0);
		UnitChanges upd(stack->unitId(), UnitChanges::EOperation::UPDATE);
		upd.data = state->save();
		pack.changedStacks.push_back(std::move(upd));
		gameHandler->sendAndApply(pack);
	}

	void injure(CStack * stack, int64_t damage)
	{
		auto state = stack->acquireState();
		state->damage(damage);
		BattleUnitsChanged pack;
		pack.battleID = BattleID(0);
		UnitChanges upd(stack->unitId(), UnitChanges::EOperation::UPDATE);
		upd.data = state->save();
		upd.healthDelta = -damage;
		pack.changedStacks.push_back(std::move(upd));
		gameHandler->sendAndApply(pack);
	}

	bool act(BattleAction action)
	{
		BattleSetActiveStack active;
		active.battleID = BattleID(0);
		active.stack = tent->unitId();
		active.reason = BattleUnitTurnReason::TURN_QUEUE;
		gameHandler->sendAndApply(active);
		action.side = BattleSide::ATTACKER;
		action.actionType = EActionType::STACK_HEAL;
		action.stackNumber = tent->unitId();
		return gameHandler->battles->makePlayerBattleAction(BattleID(0), PlayerColor(0), action);
	}
};

TEST_F(MultiTargetTentActionsTest, GroveSanctuaryRedistributesPoolAndIgnoresEnemies)
{
	ASSERT_NO_FATAL_FAILURE(prepareBattle("new-horizons:groveSanctuary",
		{{"core:woodElf", 20}, {"core:woodElf", 20}, {"core:woodElf", 20}},
		{{"core:pikeman", 20}}));
	const BattleHex center(75);
	const auto neighbours = center.getNeighbouringTiles();
	placeStack(allies[0], neighbours[0]);
	placeStack(allies[1], neighbours[1]);
	placeStack(allies[2], neighbours[2]);
	placeStack(enemies[0], neighbours[3]);

	// Center hex is empty; all allies full -> illegal.
	const auto ctx = tentActions::context(*battle(), tent);
	ASSERT_TRUE(ctx);
	EXPECT_FALSE(tentActions::planMultiTarget(*ctx, {battle::Destination(center)}).legal());

	// Injure ally 0 lightly (10 HP), allies 1 & 2 heavily (200 HP), and enemy heavily (50 HP).
	injure(allies[0], 10);
	injure(allies[1], 200);
	injure(allies[2], 200);
	injure(enemies[0], 50);

	const auto enemyHpBefore = enemies[0]->getAvailableHealth();
	const auto ally0Before = allies[0]->getAvailableHealth();
	const auto ally1Before = allies[1]->getAvailableHealth();
	const auto ally2Before = allies[2]->getAvailableHealth();

	const auto perCap = tentActions::grovePerStack(ctx->supply);
	const auto pool = tentActions::grovePool(ctx->supply);
	ASSERT_GT(pool, 10 + perCap); // Ensures redistribution reaches per-stack cap on remaining allies.

	BattleAction action;
	action.aimToHex(center);
	ASSERT_TRUE(act(action));

	EXPECT_EQ(enemies[0]->getAvailableHealth(), enemyHpBefore) << "Grove Sanctuary must not heal enemies";
	EXPECT_EQ(allies[0]->getAvailableHealth() - ally0Before, 10);
	const int64_t expectedRest = std::min(perCap, (pool - 10) / 2);
	EXPECT_GE(allies[1]->getAvailableHealth() - ally1Before, expectedRest);
	EXPECT_GE(allies[2]->getAvailableHealth() - ally2Before, expectedRest);
	EXPECT_LE(allies[1]->getAvailableHealth() - ally1Before, perCap);
	EXPECT_LE(allies[2]->getAvailableHealth() - ally2Before, perCap);
}

TEST_F(MultiTargetTentActionsTest, EmbalmersPavilionAffectsBothSidesAndRefusesNegativeNetValue)
{
	ASSERT_NO_FATAL_FAILURE(prepareBattle("new-horizons:embalmersPavilion",
		{{"core:skeleton", 20}, {"core:pikeman", 20}},
		{{"core:skeleton", 20}, {"core:pikeman", 20}},
		"new-horizons:vulnavia"));
	attackerSideHero->level = 21; // +50% Embalmer specialty on Undead recovery only.

	// Isolate friendly living pikeman only -> AI chooser must refuse negative net value.
	placeStack(allies[0], BattleHex(20)); // Friendly skeleton (healthy)
	placeStack(allies[1], BattleHex(75)); // Friendly pikeman
	placeStack(enemies[0], BattleHex(30)); // Enemy skeleton (healthy)
	placeStack(enemies[1], BattleHex(160)); // Enemy pikeman far away
	EXPECT_TRUE(tentActions::hasAnyLegalAction(*battle(), tent));

	// Place all 4 around center 75 with injured skeletons on both sides.
	const BattleHex center(75);
	const auto neighbours = center.getNeighbouringTiles();
	placeStack(allies[0], neighbours[0]);  // Friendly skeleton
	placeStack(allies[1], neighbours[1]);  // Friendly pikeman
	placeStack(enemies[0], neighbours[2]); // Enemy skeleton
	placeStack(enemies[1], neighbours[3]); // Enemy pikeman
	injure(allies[0], 100);
	injure(enemies[0], 100);

	const auto ctx = tentActions::context(*battle(), tent);
	ASSERT_TRUE(ctx);
	const int64_t baseFumes = tentActions::embalmerFumes(ctx->supply);
	const int64_t boostedUndead = tentActions::scalePercent(baseFumes, 150);

	const auto allySkelBefore = allies[0]->getAvailableHealth();
	const auto allyPikeBefore = allies[1]->getAvailableHealth();
	const auto enemySkelBefore = enemies[0]->getAvailableHealth();
	const auto enemyPikeBefore = enemies[1]->getAvailableHealth();

	BattleAction action;
	action.aimToHex(center);
	ASSERT_TRUE(act(action));

	EXPECT_EQ(allies[0]->getAvailableHealth() - allySkelBefore, boostedUndead);
	EXPECT_EQ(enemies[0]->getAvailableHealth() - enemySkelBefore, boostedUndead);
	EXPECT_EQ(allyPikeBefore - allies[1]->getAvailableHealth(), baseFumes) << "Embalmer specialty must not boost fume damage";
	EXPECT_EQ(enemyPikeBefore - enemies[1]->getAvailableHealth(), baseFumes);
}

TEST_F(MultiTargetTentActionsTest, EmbalmersPavilionFumesMeetEachStacksMagicResistance)
{
	ASSERT_NO_FATAL_FAILURE(prepareBattle("new-horizons:embalmersPavilion",
		{{"core:skeleton", 20}},
		{{"core:pikeman", 20}, {"core:pikeman", 20}}));
	const BattleHex center(75);
	const auto neighbours = center.getNeighbouringTiles();
	placeStack(allies[0], neighbours[0]);
	placeStack(enemies[0], neighbours[2]);
	placeStack(enemies[1], neighbours[3]);
	injure(allies[0], 100);
	enemies[1]->addNewBonus(std::make_shared<Bonus>(BonusDuration::PERMANENT, BonusType::MAGIC_RESISTANCE,
		BonusSource::OTHER, 40, BonusSourceID()));
	const auto ctx = tentActions::context(*battle(), tent);
	ASSERT_TRUE(ctx);
	const int64_t baseFumes = tentActions::embalmerFumes(ctx->supply);
	ASSERT_GT(baseFumes, 0);
	BattleAction action;
	action.aimToHex(center);
	const auto plan = tentActions::planMultiTarget(*ctx, action.getTarget(battle()));
	ASSERT_EQ(plan.damages.size(), 2u);
	const auto plainBefore = enemies[0]->getAvailableHealth();
	const auto resistantBefore = enemies[1]->getAvailableHealth();
	ASSERT_TRUE(act(action));
	const auto resistantLoss = resistantBefore - enemies[1]->getAvailableHealth();
	EXPECT_EQ(plainBefore - enemies[0]->getAvailableHealth(), baseFumes);
	EXPECT_LT(resistantLoss, baseFumes) << "The fumes are Magical Damage";
	EXPECT_GT(resistantLoss, 0);
	for(const auto & entry : plan.damages)
		EXPECT_EQ(entry.damage, entry.unitId == enemies[1]->unitId() ? resistantLoss : baseFumes)
			<< "The plan the chooser and the AI read is what the server deals";
}

TEST_F(MultiTargetTentActionsTest, EmbalmersPavilionChooserRefusesOnlyFriendlyLivingArmy)
{
	ASSERT_NO_FATAL_FAILURE(prepareBattle("new-horizons:embalmersPavilion",
		{{"core:pikeman", 20}},
		{{"core:skeleton", 20}}));
	// Enemy is healthy Undead, ally is living -> every legal center either harms ally or does nothing.
	EXPECT_FALSE(newHorizonsEquipment::chooseTentTreatment(*battle(), tent));
}

TEST_F(MultiTargetTentActionsTest, PainAltarSacrificesTwoToThreeAndKeepsDonorAliveAtOneHP)
{
	ASSERT_NO_FATAL_FAILURE(prepareBattle("new-horizons:painAltar",
		{{"core:imp", 30}, {"core:gog", 30}},
		{{"core:pikeman", 10}}));
	const auto ctx = tentActions::context(*battle(), tent);
	ASSERT_TRUE(ctx);
	// Injure gogs heavily (300 HP) and imps so imps have only 11 HP left (max sacrifice = 10 -> max restore = 15).
	injure(allies[1], 300);
	const int64_t impFull = allies[0]->getAvailableHealth();
	injure(allies[0], impFull - 11);
	ASSERT_EQ(allies[0]->getAvailableHealth(), 11);

	const auto recipientBefore = allies[1]->getAvailableHealth();
	BattleAction action;
	action.aimToUnit(allies[0]);
	action.aimToUnit(allies[1]);
	ASSERT_TRUE(act(action));

	EXPECT_EQ(allies[0]->getAvailableHealth(), 1) << "Donor must always keep at least 1 HP";
	EXPECT_TRUE(allies[0]->alive());
	EXPECT_EQ(allies[1]->getAvailableHealth() - recipientBefore, 15) << "10 HP sacrificed restores floor(3*10/2) = 15 HP";
}

TEST_F(MultiTargetTentActionsTest, ShadowApothecaryHealsAndRelocatesWithinRange)
{
	ASSERT_NO_FATAL_FAILURE(prepareBattle("new-horizons:shadowApothecary",
		{{"core:troglodyte", 20}},
		{{"core:pikeman", 10}}));
	const auto ctx = tentActions::context(*battle(), tent);
	ASSERT_TRUE(ctx);
	placeStack(allies[0], BattleHex(75));
	injure(allies[0], 50);

	// Far destination outside range must fail.
	BattleAction tooFar;
	tooFar.aimToUnit(allies[0]);
	tooFar.aimToHex(BattleHex(85));
	EXPECT_FALSE(tentActions::planMultiTarget(*ctx, tooFar.getTarget(battle())).legal());

	// Automatic chooser chooses treat-only (1 destination) without teleporting.
	const auto autoChoice = newHorizonsEquipment::chooseTentTreatment(*battle(), tent);
	ASSERT_TRUE(autoChoice);
	EXPECT_EQ(autoChoice->getTarget(battle()).size(), 1u);

	// Legal 1-hex relocation + treatment succeeds.
	const BattleHex dest(76);
	const auto hpBefore = allies[0]->getAvailableHealth();
	BattleAction action;
	action.aimToUnit(allies[0]);
	action.aimToHex(dest);
	ASSERT_TRUE(act(action));
	EXPECT_EQ(allies[0]->getPosition(), dest);
	EXPECT_EQ(allies[0]->getAvailableHealth() - hpBefore, 50);
}

TEST_F(MultiTargetTentActionsTest, ElementalSanctuarySkipsOpposingFamilyAndIncludesSameFamily)
{
	ASSERT_NO_FATAL_FAILURE(prepareBattle("new-horizons:elementalSanctuary",
		{{"core:fireElemental", 10}, {"core:energyElemental", 10}, {"core:waterElemental", 10}, {"core:airElemental", 10}},
		{{"core:pikeman", 10}}));
	// Allies: [0] Fire, [1] Energy (same family), [2] Water (opposes Fire), [3] Air (neutral to Fire).
	injure(allies[1], 100);
	injure(allies[2], 100);
	injure(allies[3], 100);

	// Fire (allies[0]) is at full HP, yet selecting it IS legal because Energy & Air are injured!
	const auto ctx = tentActions::context(*battle(), tent);
	ASSERT_TRUE(ctx);
	const auto energyBefore = allies[1]->getAvailableHealth();
	const auto waterBefore = allies[2]->getAvailableHealth();
	const auto airBefore = allies[3]->getAvailableHealth();

	BattleAction action;
	action.aimToUnit(allies[0]);
	ASSERT_TRUE(act(action));

	EXPECT_EQ(allies[2]->getAvailableHealth(), waterBefore) << "Opposing family (Water) must not receive healing";
	const int64_t expectedSecondary = tentActions::elementalSanctuarySecondary(ctx->supply);
	const int64_t actualSplit = (allies[1]->getAvailableHealth() - energyBefore)
		+ (allies[3]->getAvailableHealth() - airBefore);
	EXPECT_EQ(actualSplit, expectedSecondary);
	EXPECT_GT(allies[1]->getAvailableHealth(), energyBefore) << "Same family (Energy) must receive secondary healing";
	EXPECT_GT(allies[3]->getAvailableHealth(), airBefore) << "Non-opposing family (Air) must receive secondary healing";
}
}
