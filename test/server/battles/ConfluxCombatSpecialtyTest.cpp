/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "CastleSpecialtyFixture.h"
#include "FullGameSnapshotTypes.h"
#include "../../../lib/battle/BattleAttackInfo.h"
#include "../../../lib/battle/NewHorizonsConfluxCombatSpecialties.h"
#include "../../../lib/battle/engagement/Engagement.h"
#include "../../../lib/entities/hero/NewHorizonsConfluxSpecialties.h"
#include "../../../lib/entities/hero/NewHorizonsRevisedSpecialties.h"
#include "../../../lib/CRandomGenerator.h"
#include "../../../lib/callback/GameRandomizer.h"
#include "../../../lib/battle/NewHorizonsFocusMagic.h"
#include <set>
namespace
{
class ConfluxCombatSpecialtyTest : public CastleSpecialtyTest
{
protected:
	void initializeSpecialty()
	{
		const auto heroType = attackerSideHero->getHeroTypeID();
		const auto level = attackerSideHero->level;
		attackerSideHero->initHero(*gameHandler->randomizer);
		ASSERT_EQ(attackerSideHero->getHeroTypeID(), heroType);
		ASSERT_EQ(attackerSideHero->level, level);
	}
};
}
TEST_F(ConfluxCombatSpecialtyTest, AvleesGiftProtectsOnlyPixieLineAndKeepsPreciseDamageGrowth)
{
	ASSERT_NO_FATAL_FAILURE(specialist("core:ciele", 11));
	ASSERT_NO_FATAL_FAILURE(initializeSpecialty());
	ASSERT_NO_FATAL_FAILURE(emptyField());
	auto * sprite = place(BattleSide::ATTACKER, "core:sprite", BattleHex(3, 5), 50, 1000);
	auto * air = place(BattleSide::ATTACKER, "core:airElemental", BattleHex(4, 5), 20, 800);
	auto * enemy = place(BattleSide::DEFENDER, "core:pikeman", BattleHex(8, 5), 200, 100);
	ASSERT_TRUE(sprite && air && enemy);
	// 10 + 0.5 per hero level, at most 20, against everything.
	EXPECT_EQ(sprite->valOfBonuses(BonusType::PHYSICAL_DAMAGE_REDUCTION_BASIS_POINTS), 1550);
	EXPECT_EQ(sprite->valOfBonuses(BonusType::SPELL_DAMAGE_REDUCTION_BASIS_POINTS), 1550);
	EXPECT_EQ(sprite->valOfBonuses(BonusType::ADDITIONAL_RETALIATION), 2);
	EXPECT_NEAR(newHorizonsConfluxCombat::damageMultiplier(*battle(), BattleAttackInfo(sprite, enemy, 0, false)), 1.195, 1e-12);
	EXPECT_DOUBLE_EQ(newHorizonsConfluxCombat::damageMultiplier(*battle(), BattleAttackInfo(air, enemy, 0, false)), 1.0);
}
TEST_F(ConfluxCombatSpecialtyTest, ActualLevelUpRefreshesOneCurrentConfluxFamilyBundle)
{
	ASSERT_NO_FATAL_FAILURE(specialist("core:ciele", 9));
	ASSERT_NO_FATAL_FAILURE(initializeSpecialty());
	ASSERT_NO_FATAL_FAILURE(emptyField());
	auto * sprite = place(BattleSide::ATTACKER, "core:sprite", BattleHex(3, 5), 50, 1000);
	ASSERT_NE(sprite, nullptr);
	EXPECT_EQ(sprite->valOfBonuses(BonusType::PHYSICAL_DAMAGE_REDUCTION_BASIS_POINTS), 1450);
	EXPECT_EQ(sprite->valOfBonuses(BonusType::ADDITIONAL_RETALIATION), 1);
	attackerSideHero->levelUp({0, 0, 0, 0});
	EXPECT_EQ(attackerSideHero->level, 10);
	EXPECT_EQ(sprite->valOfBonuses(BonusType::PHYSICAL_DAMAGE_REDUCTION_BASIS_POINTS), 1500);
	EXPECT_EQ(sprite->valOfBonuses(BonusType::ADDITIONAL_RETALIATION), 2);
	attackerSideHero->levelUp({0, 0, 0, 0});
	EXPECT_EQ(sprite->valOfBonuses(BonusType::PHYSICAL_DAMAGE_REDUCTION_BASIS_POINTS), 1550);
}
TEST_F(ConfluxCombatSpecialtyTest, HistoricalLevelUpDoesNotCreateTheCurrentConfluxFamily)
{
	stripped = {"avleesGift"};
	ASSERT_NO_FATAL_FAILURE(specialist("core:ciele", 9));
	ASSERT_NO_FATAL_FAILURE(initializeSpecialty());
	ASSERT_NO_FATAL_FAILURE(emptyField());
	auto * sprite = place(BattleSide::ATTACKER, "core:sprite", BattleHex(3, 5), 50, 1000);
	ASSERT_NE(sprite, nullptr);
	EXPECT_EQ(sprite->valOfBonuses(BonusType::PHYSICAL_DAMAGE_REDUCTION_BASIS_POINTS), 0);
	attackerSideHero->levelUp({0, 0, 0, 0});
	EXPECT_EQ(sprite->valOfBonuses(BonusType::PHYSICAL_DAMAGE_REDUCTION_BASIS_POINTS), 0);
	EXPECT_EQ(sprite->valOfBonuses(BonusType::ADDITIONAL_RETALIATION), 0);
}
TEST_F(ConfluxCombatSpecialtyTest, InteusGivesFirebirdsOneNativeRebirthAndImprovesPhoenixShare)
{
	ASSERT_NO_FATAL_FAILURE(specialist("core:inteus", 20));
	ASSERT_NO_FATAL_FAILURE(initializeSpecialty());
	ASSERT_NO_FATAL_FAILURE(emptyField());
	auto * bird = place(BattleSide::ATTACKER, "core:firebird", BattleHex(3, 5), 100, 1000);
	auto * phoenix = place(BattleSide::ATTACKER, "core:phoenix", BattleHex(3, 2), 100, 800);
	ASSERT_TRUE(bird && phoenix);
	EXPECT_EQ(bird->valOfBonuses(BonusType::REBIRTH), 20);
	EXPECT_EQ(phoenix->valOfBonuses(BonusType::REBIRTH), 40);
	for(const auto * source : {bird, phoenix})
	{
		auto state = source->acquireState();
		BattleStackAttacked first;
		first.stackAttacked = source->unitId();
		first.damageAmount = state->getAvailableHealth();
		CRandomGenerator rng(42);
		CStack::prepareAttacked(first, rng, state, battle::DamageKind::UNCLASSIFIED);
		EXPECT_TRUE(first.willRebirth());
		EXPECT_EQ(state->getCount(), source == bird ? 20 : 40);
		BattleStackAttacked second;
		second.stackAttacked = source->unitId();
		second.damageAmount = state->getAvailableHealth();
		CStack::prepareAttacked(second, rng, state, battle::DamageKind::UNCLASSIFIED);
		EXPECT_FALSE(second.willRebirth());
		EXPECT_FALSE(state->alive());
	}
}
TEST_F(ConfluxCombatSpecialtyTest, HistoricalInteusDoesNotGrantFirebirdRebirth)
{
	stripped = {"childOfFlame"};
	ASSERT_NO_FATAL_FAILURE(specialist("core:inteus", 20));
	ASSERT_NO_FATAL_FAILURE(initializeSpecialty());
	ASSERT_NO_FATAL_FAILURE(emptyField());
	auto * bird = place(BattleSide::ATTACKER, "core:firebird", BattleHex(3, 5), 20, 1000);
	ASSERT_TRUE(bird);
	EXPECT_EQ(bird->valOfBonuses(BonusType::REBIRTH), 0);
}
TEST_F(ConfluxCombatSpecialtyTest, AirElementalsShootNativelyAndAenainKeepsOnlyTheChain)
{
	ASSERT_NO_FATAL_FAILURE(specialist("core:aenain", 20));
	ASSERT_NO_FATAL_FAILURE(initializeSpecialty());
	ASSERT_NO_FATAL_FAILURE(emptyField());
	auto * air = place(BattleSide::ATTACKER, "core:airElemental", BattleHex(3, 5), 20, 1000);
	auto * storm = place(BattleSide::ATTACKER, "core:stormElemental", BattleHex(3, 2), 20, 800);
	ASSERT_TRUE(air && storm);
	EXPECT_TRUE(air->isShooter());
	EXPECT_EQ(air->shots.total(), 12);
	EXPECT_EQ(storm->shots.total(), 16);
	// Elemental Tides: the shooter clause left Storm Herald; Air Elementals fight in melee with their Melee Attack.
	EXPECT_LT(air->getAttack(false), air->getAttack(true));
	EXPECT_EQ(newHorizonsConfluxCombat::stormHeraldJumps(*battle(), *air), 3);
	EXPECT_EQ(newHorizonsConfluxCombat::stormHeraldJumps(*battle(), *storm), 3);
	attackerSideHero->level = 1;
	EXPECT_EQ(newHorizonsConfluxCombat::stormHeraldJumps(*battle(), *air), 1);
}
TEST_F(ConfluxCombatSpecialtyTest, AirElementalsShootWithoutAnySpecialty)
{
	ASSERT_NO_FATAL_FAILURE(specialist("core:ciele", 1));
	ASSERT_NO_FATAL_FAILURE(initializeSpecialty());
	ASSERT_NO_FATAL_FAILURE(emptyField());
	auto * air = place(BattleSide::ATTACKER, "core:airElemental", BattleHex(3, 5), 20, 1000);
	ASSERT_TRUE(air);
	EXPECT_TRUE(air->isShooter());
	EXPECT_EQ(air->shots.total(), 12);
	EXPECT_EQ(newHorizonsConfluxCombat::stormHeraldJumps(*battle(), *air), 0);
}
TEST_F(ConfluxCombatSpecialtyTest, HistoricalStormHeraldCaptureKeepsTwelveShotsAndFullMeleeAttack)
{
	restored["stormHerald"]["shots"].Integer() = 12;
	restored["stormHerald"]["jumps"].Integer() = 1;
	restored["stormHerald"]["levelsPerAdditionalJump"].Integer() = 10;
	restored["stormHerald"]["maximumJumps"].Integer() = 3;
	ASSERT_NO_FATAL_FAILURE(specialist("core:aenain", 20));
	ASSERT_NO_FATAL_FAILURE(initializeSpecialty());
	ASSERT_NO_FATAL_FAILURE(emptyField());
	auto * air = place(BattleSide::ATTACKER, "core:airElemental", BattleHex(3, 5), 20, 1000);
	ASSERT_TRUE(air);
	EXPECT_TRUE(air->isShooter());
	EXPECT_EQ(air->shots.total(), 12); // the native 12, not 24
	// The waived melee penalty of that capture is now a Melee Attack equal to the Ranged Attack.
	EXPECT_EQ(air->getAttack(false), air->getAttack(true));
	EXPECT_EQ(newHorizonsConfluxCombat::stormHeraldJumps(*battle(), *air), 3);
}
TEST_F(ConfluxCombatSpecialtyTest, RetainedElementalRulesUseThresholdAndLevelGrowth)
{
	ASSERT_NO_FATAL_FAILURE(specialist("core:lacus", 14));
	EXPECT_EQ(newHorizonsConfluxCombat::undertowDefense(attackerSideHero, 1), 1);
	attackerSideHero->level = 15;
	EXPECT_EQ(newHorizonsConfluxCombat::undertowDefense(attackerSideHero, 1), 2);
	attackerSideHero->setHeroType(HeroTypeID(HeroTypeID::decode("core:kalt")));
	attackerSideHero->level = 20;
	EXPECT_EQ(newHorizonsConfluxCombat::risingTideGrowth(attackerSideHero, 1), 3);
	attackerSideHero->setHeroType(HeroTypeID(HeroTypeID::decode("core:fiur")));
	attackerSideHero->level = 11;
	EXPECT_EQ(newHorizonsConfluxCombat::livingInfernoDamage(attackerSideHero, 100), 130);
}

TEST_F(ConfluxCombatSpecialtyTest, StormHeraldReusesOneShotWithFreshTargetDefenseAndNoRepeatedOrFriendlyHits)
{
	ASSERT_NO_FATAL_FAILURE(specialist("core:aenain", 20));
	ASSERT_NO_FATAL_FAILURE(initializeSpecialty());
	ASSERT_NO_FATAL_FAILURE(emptyField());
	auto * source = place(BattleSide::ATTACKER, "core:airElemental", BattleHex(7, 5), 10, 1000);
	auto * primary = place(BattleSide::DEFENDER, "core:pikeman", BattleHex(11, 5), 500, 100);
	auto * low = place(BattleSide::DEFENDER, "core:pikeman", BattleHex(12, 5), 500, 90);
	auto * high = place(BattleSide::DEFENDER, "core:pikeman", BattleHex(13, 5), 500, 80);
	auto * last = place(BattleSide::DEFENDER, "core:pikeman", BattleHex(14, 5), 500, 70);
	auto * friendNear = place(BattleSide::ATTACKER, "core:pixie", BattleHex(11, 4), 100, 60);
	ASSERT_TRUE(source && primary && low && high && last && friendNear);
	effect(high, Bonus(BonusDuration::ONE_BATTLE, BonusType::PHYSICAL_DEFENSE, BonusSource::OTHER, 100, BonusSourceID()));
	forceMaximumDamage(source);
	ASSERT_NO_FATAL_FAILURE(beginCombat());
	ASSERT_NO_FATAL_FAILURE(activate(source));
	const auto ammo = source->shots.available();
	const auto friendHealth = friendNear->getAvailableHealth();
	const auto lowHealth = low->getAvailableHealth();
	const auto highHealth = high->getAvailableHealth();
	const auto lastHealth = last->getAvailableHealth();
	const auto primaryHealth = primary->getAvailableHealth();
	// The attack forecast follows the same jumps on the same base roll.
	const auto description = battle::engagement::rangedEngagement(*battle(), *source, *primary);
	ASSERT_TRUE(description.supported()) << description.unsupported;
	const auto shown = battle::engagement::forecast(*battle(), description, *source, *primary);
	server.attacks.clear();
	ASSERT_TRUE(submit(BattleAction::makeShotAttack(source, primary)));
	const auto shared = [&shown](const CStack * unit)
	{
		DamageRange result{0, 0};
		for(const auto & range : shown.shared)
			if(range.victim == unit->unitId())
				result = range.range.damage;
		return result;
	};
	for(const auto & [unit, before] : {std::pair{low, lowHealth}, std::pair{high, highHealth}, std::pair{last, lastHealth}})
	{
		EXPECT_GE(before - unit->getAvailableHealth(), shared(unit).min);
		EXPECT_LE(before - unit->getAvailableHealth(), shared(unit).max);
		EXPECT_GT(shared(unit).max, 0);
	}
	EXPECT_EQ(shared(friendNear).max, 0);
	EXPECT_GE(primaryHealth - primary->getAvailableHealth(), shown.dealt.damage.min);
	EXPECT_LE(primaryHealth - primary->getAvailableHealth(), shown.dealt.damage.max);
	std::vector<const BattleAttack *> shots;
	std::set<uint32_t> recipients;
	for(const auto & attack : server.attacks)
		if(attack.stackAttacking == source->unitId() && attack.shot())
		{
			shots.push_back(&attack);
			ASSERT_EQ(attack.bsa.size(), 1u);
			EXPECT_TRUE(recipients.insert(attack.bsa.front().stackAttacked).second);
			EXPECT_FALSE(attack.counter());
		}
	ASSERT_EQ(shots.size(), 4u);
	EXPECT_EQ(shots[1]->rangedChainOrigin, primary->getPosition());
	EXPECT_EQ(shots[1]->bsa.front().stackAttacked, low->unitId());
	EXPECT_EQ(shots[2]->rangedChainOrigin, low->getPosition());
	EXPECT_EQ(shots[3]->rangedChainOrigin, high->getPosition());
	EXPECT_EQ(source->shots.available(), ammo - 1);
	EXPECT_EQ(friendNear->getAvailableHealth(), friendHealth);
	EXPECT_GT(lowHealth - low->getAvailableHealth(), highHealth - high->getAvailableHealth());
}
TEST_F(ConfluxCombatSpecialtyTest, StormHeraldBreaksNearestTiesByUnitId)
{
	ASSERT_NO_FATAL_FAILURE(specialist("core:aenain", 1));
	ASSERT_NO_FATAL_FAILURE(initializeSpecialty());
	ASSERT_NO_FATAL_FAILURE(emptyField());
	auto * source = place(BattleSide::ATTACKER, "core:airElemental", BattleHex(7, 5), 10, 1000);
	auto * primary = place(BattleSide::DEFENDER, "core:pikeman", BattleHex(11, 5), 500, 100);
	auto * first = place(BattleSide::DEFENDER, "core:pikeman", BattleHex(12, 5), 500, 90);
	auto * second = place(BattleSide::DEFENDER, "core:pikeman", BattleHex(11, 4), 500, 80);
	ASSERT_TRUE(source && primary && first && second);
	ASSERT_LT(first->unitId(), second->unitId());
	ASSERT_EQ(BattleHex::getDistance(primary->getPosition(), first->getPosition()), 1);
	ASSERT_EQ(BattleHex::getDistance(primary->getPosition(), first->getPosition()),
		BattleHex::getDistance(primary->getPosition(), second->getPosition()));
	ASSERT_NO_FATAL_FAILURE(beginCombat());
	ASSERT_NO_FATAL_FAILURE(activate(source));
	server.attacks.clear();
	ASSERT_TRUE(submit(BattleAction::makeShotAttack(source, primary)));
	const auto jump = std::ranges::find_if(server.attacks, [](const BattleAttack & attack)
		{ return attack.rangedChainOrigin != BattleHex::INVALID; });
	ASSERT_NE(jump, server.attacks.end());
	ASSERT_EQ(jump->bsa.size(), 1u);
	EXPECT_EQ(jump->bsa.front().stackAttacked, first->unitId());
}

TEST_F(ConfluxCombatSpecialtyTest, StormHeraldFreezesOneUseOutgoingBonusesAndSpendsOneFocusCharge)
{
	ASSERT_NO_FATAL_FAILURE(specialist("core:aenain", 20));
	ASSERT_NO_FATAL_FAILURE(initializeSpecialty());
	ASSERT_NO_FATAL_FAILURE(emptyField());
	auto * source = place(BattleSide::ATTACKER, "core:airElemental", BattleHex(7, 5), 10, 1000);
	auto * primary = place(BattleSide::DEFENDER, "core:pikeman", BattleHex(11, 5), 500, 100);
	ASSERT_TRUE(source && primary);
	for(int column = 12; column <= 14; ++column)
		ASSERT_NE(place(BattleSide::DEFENDER, "core:pikeman", BattleHex(column, 5), 500, 90 - column), nullptr);
	forceMaximumDamage(source);
	effect(source, Bonus(BonusDuration::ONE_BATTLE, BonusType::NO_DISTANCE_PENALTY, BonusSource::OTHER, 1, BonusSourceID()));
	ASSERT_NO_FATAL_FAILURE(beginCombat());
	ASSERT_NO_FATAL_FAILURE(activate(source));
	// Native receivers remove this bonus upon publishing the first packet.
	// All admitted jump payloads must already contain its outgoing contribution.
	const auto oneUse = Bonus(BonusDuration::UNTIL_ATTACK, BonusType::PRIMARY_SKILL,
		BonusSource::OTHER, 100, BonusSourceID(), BonusSubtypeID(PrimarySkill::ATTACK));
	effect(source, oneUse);
	const auto spell = SpellID(SpellID::decode(newHorizonsFocusMagic::SPELL));
	ASSERT_TRUE(spell.hasValue());
	for(auto bonus : newHorizonsFocusMagic::enchantment(*source, spell))
	{
		if(newHorizonsFocusMagic::isChargeMarker(bonus)) bonus.val = 1;
		effect(source, bonus);
	}
	ASSERT_EQ(newHorizonsFocusMagic::charges(*source), 1);
	server.attacks.clear();
	ASSERT_TRUE(submit(BattleAction::makeShotAttack(source, primary)));
	std::optional<int64_t> damage;
	int shots = 0;
	for(const auto & packet : server.attacks)
	{
		if(packet.stackAttacking != source->unitId() || !packet.shot()) continue;
		ASSERT_EQ(packet.bsa.size(), 1u);
		EXPECT_TRUE(packet.focusMagicRanged);
		if(!damage) damage = packet.bsa.front().damageAmount;
		EXPECT_EQ(packet.bsa.front().damageAmount, *damage);
		if(shots++ > 0) EXPECT_TRUE(packet.attackerChanges.changedStacks.empty());
	}
	EXPECT_EQ(shots, 4);
	EXPECT_EQ(newHorizonsFocusMagic::charges(*source), 0);
	const auto remaining = source->getBonusesOfType(BonusType::PRIMARY_SKILL);
	EXPECT_FALSE(std::ranges::any_of(*remaining, [](const auto & bonus)
		{ return bonus->duration == BonusDuration::UNTIL_ATTACK; }));
}

TEST_F(ConfluxCombatSpecialtyTest, StormHeraldNearestDistanceIncludesBothOccupiedHexes)
{
	ASSERT_NO_FATAL_FAILURE(specialist("core:aenain", 1));
	ASSERT_NO_FATAL_FAILURE(initializeSpecialty());
	ASSERT_NO_FATAL_FAILURE(emptyField());
	auto * source = place(BattleSide::ATTACKER, "core:airElemental", BattleHex(7, 5), 10, 1000);
	auto * primary = place(BattleSide::DEFENDER, "core:hydra", BattleHex(11, 5), 500, 100);
	auto * behind = place(BattleSide::DEFENDER, "core:pikeman", BattleHex(13, 5), 500, 90);
	auto * inFront = place(BattleSide::DEFENDER, "core:pikeman", BattleHex(10, 5), 500, 80);
	ASSERT_TRUE(source && primary && behind && inFront);
	ASSERT_TRUE(primary->doubleWide());
	ASSERT_EQ(primary->occupiedHex(), BattleHex(12, 5));
	ASSERT_EQ(BattleHex::getDistance(primary->getPosition(), behind->getPosition()), 2);
	ASSERT_EQ(BattleHex::getDistance(primary->occupiedHex(), behind->getPosition()), 1);
	ASSERT_EQ(BattleHex::getDistance(primary->getPosition(), inFront->getPosition()), 1);
	ASSERT_LT(behind->unitId(), inFront->unitId());
	ASSERT_NO_FATAL_FAILURE(beginCombat());
	ASSERT_NO_FATAL_FAILURE(activate(source));
	server.attacks.clear();
	ASSERT_TRUE(submit(BattleAction::makeShotAttack(source, primary)));
	const auto jump = std::ranges::find_if(server.attacks, [](const BattleAttack & packet)
		{ return packet.rangedChainOrigin != BattleHex::INVALID; });
	ASSERT_NE(jump, server.attacks.end());
	ASSERT_EQ(jump->bsa.size(), 1u);
	EXPECT_EQ(jump->bsa.front().stackAttacked, behind->unitId());
}

TEST_F(ConfluxCombatSpecialtyTest, StormHeraldVisualHopDoesNotMoveShooterBesideDoubleWideVictims)
{
	ASSERT_NO_FATAL_FAILURE(specialist("core:aenain", 1));
	ASSERT_NO_FATAL_FAILURE(initializeSpecialty());
	ASSERT_NO_FATAL_FAILURE(emptyField());
	auto * source = place(BattleSide::ATTACKER, "core:airElemental", BattleHex(8, 5), 10, 1000);
	auto * primary = place(BattleSide::DEFENDER, "core:hydra", BattleHex(12, 5), 500, 100);
	auto * adjacent = place(BattleSide::DEFENDER, "core:hydra", BattleHex(12, 4), 500, 90);
	ASSERT_TRUE(source && primary && adjacent);
	ASSERT_TRUE(primary->doubleWide() && adjacent->doubleWide());
	ASSERT_EQ(BattleHex::getDistance(primary->getPosition(), adjacent->getPosition()), 1);
	int footprintDistance = GameConstants::BFIELD_SIZE;
	for(const auto from : primary->getHexes())
		for(const auto to : adjacent->getHexes())
			footprintDistance = std::min<int>(footprintDistance, BattleHex::getDistance(from, to));
	ASSERT_EQ(footprintDistance, 1);
	for(const auto hex : primary->getHexes()) ASSERT_FALSE(adjacent->coversPos(hex));
	ASSERT_FALSE(source->doubleWide());
	const auto phantomNeighbors = source->getSurroundingHexes(primary->getPosition());
	const auto realNeighbors = source->getSurroundingHexes();
	ASSERT_TRUE(std::ranges::any_of(adjacent->getHexes(), [&](const auto hex)
		{ return phantomNeighbors.contains(hex); }));
	ASSERT_FALSE(std::ranges::any_of(adjacent->getHexes(), [&](const auto hex)
		{ return realNeighbors.contains(hex); }));
	forceMaximumDamage(source);
	effect(source, Bonus(BonusDuration::ONE_BATTLE, BonusType::NO_DISTANCE_PENALTY, BonusSource::OTHER, 1, BonusSourceID()));
	ASSERT_NO_FATAL_FAILURE(beginCombat());
	ASSERT_NO_FATAL_FAILURE(activate(source));
	BattleAttackInfo real(source, adjacent, 0, true);
	// Use the actual human-hover entry, which binds the same integer base as authority.
	const auto expected = battle()->battleEstimateDamage(real).damage;
	ASSERT_EQ(expected.min, expected.max);
	ASSERT_GT(expected.min, 0);
	// Reusing the visual origin invents a neighboring shooter and its physical
	// adjacent-shot penalty, even though the actual shooter is still far away.
	auto phantom = real;
	phantom.attackerPos = primary->getPosition();
	ASSERT_LT(battle()->battleEstimateDamage(phantom).damage.max, expected.min);
	const auto ammo = source->shots.available();
	server.attacks.clear();
	ASSERT_TRUE(submit(BattleAction::makeShotAttack(source, primary)));
	const auto jump = std::ranges::find_if(server.attacks, [](const BattleAttack & packet)
		{ return packet.rangedChainOrigin != BattleHex::INVALID; });
	ASSERT_NE(jump, server.attacks.end());
	ASSERT_EQ(jump->bsa.size(), 1u);
	EXPECT_EQ(jump->bsa.front().stackAttacked, adjacent->unitId());
	EXPECT_EQ(jump->rangedChainOrigin, primary->getPosition());
	EXPECT_EQ(jump->bsa.front().damageAmount, expected.min);
	EXPECT_EQ(source->shots.available(), ammo - 1);
}


TEST_F(ConfluxCombatSpecialtyTest, SharedShotHoverBoundsPreserveNativeDamageKillsBeforeDefenseAndRng)
{
	ASSERT_NO_FATAL_FAILURE(specialist("core:aenain", 1));
	ASSERT_NO_FATAL_FAILURE(initializeSpecialty());
	ASSERT_NO_FATAL_FAILURE(emptyField());
	auto * source = place(BattleSide::ATTACKER, "core:airElemental", BattleHex(2, 5), 10, 1000);
	auto * victim = place(BattleSide::DEFENDER, "core:pikeman", BattleHex(12, 5), 100, 100);
	ASSERT_TRUE(source && victim);
	BattleAttackInfo info(source, victim, 0, true);
	const auto range = battle()->battleAttackBaseDamageRange(info);
	ASSERT_LT(range.min, range.max);
	auto low = info; low.sampledBaseDamage = range.min;
	auto high = info; high.sampledBaseDamage = range.max;
	const auto expectedLow = battle()->calculateDmgRange(low);
	const auto expectedHigh = battle()->calculateDmgRange(high);
	const auto rng = heroQueueTest::wire(*gameHandler->randomizer);
	const auto before = source->acquireState()->save();
	DamageEstimation retaliation;
	const auto hover = battle()->battleEstimateDamage(info, &retaliation);
	EXPECT_EQ(hover.damage.min, expectedLow.damage.min);
	EXPECT_EQ(hover.damage.max, expectedHigh.damage.max);
	EXPECT_EQ(hover.kills.min, expectedLow.kills.min);
	EXPECT_EQ(hover.kills.max, expectedHigh.kills.max);
	EXPECT_EQ(hover.damageBeforeDefense.min, expectedLow.damageBeforeDefense.min);
	EXPECT_EQ(hover.damageBeforeDefense.max, expectedHigh.damageBeforeDefense.max);
	EXPECT_EQ(retaliation.damage.min, 0);
	EXPECT_EQ(retaliation.damage.max, 0);
	EXPECT_EQ(battle()->battleEstimateDamage(low).damage.min, expectedLow.damage.min);
	auto melee = info; melee.shooting = false;
	EXPECT_EQ(battle()->battleEstimateDamage(melee).damage.min, battle()->calculateDmgRange(melee).damage.min);
	EXPECT_EQ(heroQueueTest::wire(*gameHandler->randomizer), rng);
	EXPECT_EQ(source->acquireState()->save(), before);
}
TEST_F(ConfluxCombatSpecialtyTest, HistoricalStormShooterKeepsOrdinaryUnboundHover)
{
	stripped = {"stormHerald"};
	ASSERT_NO_FATAL_FAILURE(specialist("core:aenain", 1));
	ASSERT_NO_FATAL_FAILURE(initializeSpecialty());
	ASSERT_NO_FATAL_FAILURE(emptyField());
	auto * source = place(BattleSide::ATTACKER, "core:stormElemental", BattleHex(2, 5), 10, 1000);
	auto * victim = place(BattleSide::DEFENDER, "core:hydra", BattleHex(12, 4), 500, 100);
	ASSERT_TRUE(source && victim);
	ASSERT_TRUE(source->isShooter());
	forceMaximumDamage(source);
	BattleAttackInfo info(source, victim, 0, true);
	const auto ordinary = battle()->calculateDmgRange(info);
	const auto hover = battle()->battleEstimateDamage(info);
	EXPECT_EQ(hover.damage.min, ordinary.damage.min);
	EXPECT_EQ(hover.damage.max, ordinary.damage.max);
	EXPECT_EQ(hover.kills.min, ordinary.kills.min);
	EXPECT_EQ(hover.kills.max, ordinary.kills.max);
	EXPECT_EQ(hover.damageBeforeDefense.min, ordinary.damageBeforeDefense.min);
	EXPECT_EQ(hover.damageBeforeDefense.max, ordinary.damageBeforeDefense.max);
}

namespace
{
struct FreshConfluxCase
{
	const char * hero;
	const char * creature;
	const char * row;
	BonusType type;
	int value;
	int bundleSize;
};
class FreshConfluxPassiveTest : public ConfluxCombatSpecialtyTest,
	public testing::WithParamInterface<FreshConfluxCase>
{
protected:
	void fresh()
	{
		const auto & entry = GetParam();
		TinyH3M::TinyH3MBuilder builder(EMapFormat::SOD);
		builder.size(36).playerActive(PlayerColor(0)).playerActive(PlayerColor(1))
			.hero({5, 5, 0}, HeroTypeID(HeroTypeID::decode(entry.hero)), PlayerColor(0)).heroExperience(0)
			.heroGarrison({{creatureByName(entry.creature), 10}, {creatureByName("core:pikeman"), 10}})
			.hero({7, 7, 0}, HeroTypeID(HeroTypeID::decode("core:orrin")), PlayerColor(1)).heroExperience(0)
			.heroGarrison({{creatureByName("core:pikeman"), 10}});
		startWithMap(std::move(builder));
		server.gameState = gameState();
		gameHandler = std::make_shared<CGameHandler>(server, gameState());
		attackerSideHero = findHeroByOwner(PlayerColor(0));
		defenderSideHero = findHeroByOwner(PlayerColor(1));
		ASSERT_NE(attackerSideHero, nullptr);
		ASSERT_NE(defenderSideHero, nullptr);
		ASSERT_EQ(attackerSideHero->getHeroTypeID(), HeroTypeID(HeroTypeID::decode(entry.hero)));
		ASSERT_EQ(attackerSideHero->level, 1);
	}
	int bundleSize(const CGHeroInstance & hero) const
	{
		return static_cast<int>(std::ranges::count_if(hero.getExportedBonusList(), [](const auto & bonus)
		{ return bonus && bonus->stacking.starts_with("new-horizons:conflux:"); }));
	}
};
}
TEST_P(FreshConfluxPassiveTest, FreshDefaultsInstallOnceBeforeCombatAndSurviveWorldRoundtrip)
{
	ASSERT_NO_FATAL_FAILURE(fresh()); // No identity mutation, bonus injection, or initHero reentry.
	const auto & entry = GetParam();
	ASSERT_EQ(bundleSize(*attackerSideHero), entry.bundleSize);
	EXPECT_EQ(attackerSideHero->getStackPtr(SlotID(0))->valOfBonuses(entry.type), entry.value);
	EXPECT_EQ(attackerSideHero->getStackPtr(SlotID(1))->valOfBonuses(entry.type), 0);
	const auto before = attackerSideHero->getExportedBonusList().toJsonNode();
	CGameState restored;
	restored.preInit(LIBRARY);
	restored.loadFromMemory(gameState()->saveToMemory());
	const auto * loaded = restored.getHero(attackerSideHero->id);
	ASSERT_NE(loaded, nullptr);
	EXPECT_EQ(loaded->getPrimaryGrowthRules(), attackerSideHero->getPrimaryGrowthRules());
	EXPECT_EQ(bundleSize(*loaded), entry.bundleSize);
	EXPECT_EQ(loaded->getStackPtr(SlotID(0))->valOfBonuses(entry.type), entry.value);
	EXPECT_EQ(loaded->getStackPtr(SlotID(1))->valOfBonuses(entry.type), 0);
	ASSERT_NO_FATAL_FAILURE(startBattle());
	const auto units = battle()->battleGetAllUnits(false);
	const auto found = std::ranges::find_if(units, [&](const auto * unit)
	{ return unit->unitSide() == BattleSide::ATTACKER && unit->creatureId() == creatureByName(entry.creature); });
	ASSERT_NE(found, units.end());
	EXPECT_EQ((*found)->valOfBonuses(entry.type), entry.value);
	EXPECT_EQ(attackerSideHero->getExportedBonusList().toJsonNode(), before);
}
TEST_P(FreshConfluxPassiveTest, HistoricalDefaultsDoNotInstallTheNewFamily)
{
	stripped = {GetParam().row};
	ASSERT_NO_FATAL_FAILURE(fresh());
	EXPECT_EQ(bundleSize(*attackerSideHero), 0);
	EXPECT_EQ(attackerSideHero->getStackPtr(SlotID(0))->valOfBonuses(GetParam().type), 0);
}
INSTANTIATE_TEST_SUITE_P(CieleAndInteus, FreshConfluxPassiveTest, testing::Values(
	// Avlee's Gift at hero level 1: 10 + 0.5.
	FreshConfluxCase{"core:ciele", "core:sprite", "avleesGift", BonusType::PHYSICAL_DAMAGE_REDUCTION_BASIS_POINTS, 1050, 4},
	FreshConfluxCase{"core:inteus", "core:firebird", "childOfFlame", BonusType::REBIRTH, 20, 3}));
