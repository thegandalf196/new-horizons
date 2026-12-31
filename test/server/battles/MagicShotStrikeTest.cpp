/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "MagicShotStrikeFixture.h"

#include "../../../lib/battle/NewHorizonsCartEffects.h"
#include "../../../lib/battle/NewHorizonsOffense.h"
#include "../../../lib/bonuses/BonusList.h"
#include "../../../lib/bonuses/BonusSelector.h"

namespace
{
class MagicShotStrikeTest : public MagicShotStrikeFixture
{
protected:
	void prepareProtection()
	{
		startGame();
		ASSERT_NO_FATAL_FAILURE(train(attackerSideHero, "luck", {"secondChance", "serendipity"}));
		ASSERT_NO_FATAL_FAILURE(train(defenderSideHero, "armorer", {"shieldMaster", "veteran", "bastion"}));
		startBattle();
	}

	void checkDefenses(CStack * source, CStack * target, bool physical, bool spellLike, bool converted)
	{
		target->defending = true;
		ASSERT_TRUE(battle()->battleHasBastionProtection(target));
		const auto round = battle()->battleGetRound();
		ASSERT_GE(round, 1);
		const auto before = target->getAvailableHealth();
		const auto sourceHealth = source->getAvailableHealth();
		const BattleAttackInfo info(source, target, 0, true);
		EXPECT_EQ(info.physicalDamage, physical);
		EXPECT_EQ(info.magicShot, !physical && !spellLike);
		server.battleLogLines.clear();
		ASSERT_NO_FATAL_FAILURE(shoot(source, target));
		const auto & packet = server.attacks.back();
		EXPECT_EQ(packet.spellLike(), spellLike);
		EXPECT_EQ(packet.focusMagicConverted, converted);
		ASSERT_TRUE(packet.luckSerendipityState);
		EXPECT_TRUE(packet.luckSerendipityState->firstAttackUsed);
		EXPECT_TRUE(battle()->getLuckSerendipityState(BattleSide::ATTACKER).firstAttackUsed);

		const auto & hit = packet.bsa.front();
		// Read the accepted strike before a following activation changes it.
		auto struck = target->acquireState();
		struck->load(hit.newState.data);
		const auto lost = before - struck->getAvailableHealth();
		ASSERT_EQ(lost, hit.damageAmount);
		ASSERT_GE(lost, 10);
		EXPECT_EQ(battle()->battleHasBastionProtection(struck.get()), !physical);
		EXPECT_EQ(struck->armorerBastionRound, physical ? round : -1);
		EXPECT_EQ(sourceHealth - source->getAvailableHealth(), 0) << "nothing is sent back at the shooter";
		const auto bastionLines = std::ranges::count_if(server.battleLogLines,
			[](const auto & line) { return line.starts_with("Armorer Bastion reduces"); });
		EXPECT_EQ(bastionLines, physical ? 1 : 0);
	}

	static void checkNoQuarter(const CStack * unit, bool applies)
	{
		const auto retaliation = unit->getAllBonuses(CSelector(newHorizonsOffense::isNoQuarterRetaliationBonus));
		const auto morale = unit->getAllBonuses(CSelector(newHorizonsOffense::isNoQuarterMoralePenalty));
		EXPECT_EQ(retaliation && !retaliation->empty(), applies);
		EXPECT_EQ(morale && !morale->empty(), applies);
		EXPECT_EQ(unit->noQuarterMoraleActivationsRemaining, applies ? 1 : 0);
	}
};

TEST_F(MagicShotStrikeTest, ASpellLikeAndAConvertedShooterKeepTheirPhysicalStrikeOutcomes)
{
	ASSERT_NO_FATAL_FAILURE(prepareProtection());
	auto * magog = addStack(BattleSide::ATTACKER, creatureByName("core:magog"), BattleHex(4, 3), 100);
	auto * converted = addStack(BattleSide::ATTACKER, creatureByName("core:angel"), BattleHex(4, 7), 20);
	auto * first = addStack(BattleSide::DEFENDER, creatureByName("core:pikeman"), BattleHex(10, 3), 1000);
	auto * second = addStack(BattleSide::DEFENDER, creatureByName("core:pikeman"), BattleHex(10, 7), 1000);
	for(auto * source : {magog, converted})
	{
		ASSERT_FALSE(source->hasBonusOfType(BonusType::MAGIC_SHOT));
		forceMaximumDamage(source);
	}
	ASSERT_TRUE(magog->hasBonusOfType(BonusType::SPELL_LIKE_ATTACK));
	beginCombat();
	ASSERT_NO_FATAL_FAILURE(convertWithFocusMagic(converted));
	ASSERT_NO_FATAL_FAILURE(checkDefenses(magog, first, true, true, false));
	ASSERT_NO_FATAL_FAILURE(checkDefenses(converted, second, false, false, true));
	EXPECT_EQ(converted->shots.available(), 2);
}

TEST_F(MagicShotStrikeTest, ASplashStrikesStacksInTheOrderOfTheirIds)
{
	startGame();
	startBattle();
	auto * magog = addStack(BattleSide::ATTACKER, creatureByName("core:magog"), BattleHex(3, 5), 10);
	// The aim is neither the first nor the last of its neighbours.
	std::vector<CStack *> crowd;
	const BattleHex center(10, 5);
	crowd.push_back(addStack(BattleSide::DEFENDER, creatureByName("core:pikeman"), center.cloneInDirection(BattleHex::RIGHT), 1000));
	crowd.push_back(addStack(BattleSide::DEFENDER, creatureByName("core:pikeman"), center.cloneInDirection(BattleHex::TOP_LEFT), 1000));
	auto * aimed = addStack(BattleSide::DEFENDER, creatureByName("core:pikeman"), center, 1000);
	crowd.push_back(addStack(BattleSide::DEFENDER, creatureByName("core:pikeman"), center.cloneInDirection(BattleHex::BOTTOM_LEFT), 1000));
	crowd.push_back(addStack(BattleSide::DEFENDER, creatureByName("core:pikeman"), center.cloneInDirection(BattleHex::TOP_RIGHT), 1000));
	beginCombat();
	ASSERT_NO_FATAL_FAILURE(shoot(magog, aimed));

	std::vector<uint32_t> expected{aimed->unitId()};
	for(const auto * stack : crowd)
		expected.push_back(stack->unitId());
	std::vector<uint32_t> struck;
	for(const auto & hit : server.attacks.back().bsa)
		struck.push_back(hit.stackAttacked);
	EXPECT_EQ(struck, expected);
}

TEST_F(MagicShotStrikeTest, AMagicShotDoesNotTriggerBastion)
{
	ASSERT_NO_FATAL_FAILURE(prepareProtection());
	auto * mage = addStack(BattleSide::ATTACKER, creatureByName("core:mage"), BattleHex(leftHex - 5), 100);
	auto * target = addStack(BattleSide::DEFENDER, creatureByName("core:pikeman"), BattleHex(rightHex), 1000);
	ASSERT_FALSE(mage->hasBonusOfType(BonusType::SPELL_LIKE_ATTACK));
	grant(mage, BonusType::MAGIC_SHOT, 1);
	forceMaximumDamage(mage);
	beginCombat();
	ASSERT_NO_FATAL_FAILURE(checkDefenses(mage, target, false, false, false));
}

TEST_F(MagicShotStrikeTest, AMagicShotIsNotAPhysicalStrikeForNoQuarter)
{
	startGame();
	ASSERT_NO_FATAL_FAILURE(train(attackerSideHero, "offense", {"shockAssault", "armorPiercer", "noQuarter"}));
	startBattle();
	auto * source = addStack(BattleSide::ATTACKER, creatureByName("core:titan"), BattleHex(leftHex - 5), 1);
	auto * target = addStack(BattleSide::DEFENDER, creatureByName("core:pikeman"), BattleHex(rightHex), 1000);
	grant(source, BonusType::MAGIC_SHOT, 1);
	forceMaximumDamage(source);
	blockRetaliation(source);
	beginCombat();

	auto state = target->acquireState();
	int64_t damage = state->getAvailableHealth() - state->getTotalHealth() / 4 + 1;
	state->damage(damage);
	BattleUnitsChanged wounded;
	wounded.battleID = battle()->getBattleID();
	auto & update = wounded.changedStacks.emplace_back(target->unitId(), UnitChanges::EOperation::UPDATE);
	update.data = state->save();
	update.healthDelta = -damage;
	gameHandler->sendAndApply(wounded);
	ASSERT_TRUE(newHorizonsOffense::belowNoQuarterThreshold(target->getAvailableHealth(), target->getTotalHealth()));
	const BattleAttackInfo shot(source, target, 0, true);
	ASSERT_TRUE(shot.magicShot);
	EXPECT_FALSE(shot.physicalDamage);
	EXPECT_FALSE(battle()->battleCanTriggerNoQuarter(shot));
	ASSERT_NO_FATAL_FAILURE(shoot(source, target));
	ASSERT_TRUE(target->alive());
	checkNoQuarter(target, false);

	BattleStackMoved moved;
	moved.battleID = battle()->getBattleID();
	moved.stack = source->unitId();
	moved.tilesToMove.insert(BattleHex(leftHex));
	gameHandler->sendAndApply(moved);
	const BattleAttackInfo melee(source, target, 0, false);
	ASSERT_TRUE(melee.physicalDamage);
	ASSERT_TRUE(battle()->battleCanTriggerNoQuarter(melee));
	ASSERT_TRUE(attack(source, target->getPosition()));
	ASSERT_TRUE(target->alive());
	checkNoQuarter(target, true);
}

TEST_F(MagicShotStrikeTest, ThePrimaryStrikeOfAMagicShotIsNotPhysical)
{
	startGame();
	for(const auto * name : {"new-horizons:warMachines", "new-horizons:quartermaster"})
		attackerSideHero->setSecSkillLevel(SecondarySkill(SecondarySkill::decode(name)),
			MasteryLevel::EXPERT, ChangeValueMode::ABSOLUTE);
	giveArtifact(attackerSideHero, ArtifactID(ArtifactID::decode("new-horizons:venomCauldron")), ArtifactPosition::MACH2);
	startBattle();
	ASSERT_EQ(newHorizonsCartEffects::cartScaling(attackerSideHero), 60);
	// Keep the wounded target out of the next activation until its poison is inspected.
	addStack(BattleSide::DEFENDER, creatureByName("core:griffin"), BattleHex(12, 8), 1);

	// The Cauldron uses the primary aftermath's physical flag, after damage has landed.
	for(const bool bearer : {false, true})
	{
		SCOPED_TRACE(bearer);
		const int row = bearer ? 7 : 3;
		auto * lizard = addStack(BattleSide::ATTACKER, creatureByName("core:lizardman"), BattleHex(4, row), 100);
		auto * target = addStack(BattleSide::DEFENDER, creatureByName("core:pikeman"), BattleHex(10, row), 1000);
		if(bearer)
			grant(lizard, BonusType::MAGIC_SHOT, 1);
		forceMaximumDamage(lizard);
		const BattleAttackInfo info(lizard, target, 0, true);
		ASSERT_EQ(info.magicShot, bearer);
		ASSERT_EQ(newHorizonsCartEffects::primaryHit(*battle(), info, 100).poison, bearer ? 0 : 8);
		const auto before = target->getAvailableHealth();
		ASSERT_NO_FATAL_FAILURE(shoot(lizard, target));
		ASSERT_FALSE(server.attacks.back().spellLike());
		const auto lost = before - target->getAvailableHealth();
		ASSERT_GE(lost, 100);
		EXPECT_EQ(target->equipmentPoison, !bearer);
		EXPECT_EQ(target->physicalPoisonBaseDamage, bearer ? 0 : lost * 8 / 100);
		EXPECT_EQ(target->physicalPoisonActivationsRemaining, bearer ? 0 : 2);
	}
}
}
