/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "ReworkedArtifactFixture.h"

#include "../../../lib/battle/ItemStrikes.h"
#include "../../../lib/battle/NewHorizonsOpportunityAttack.h"
#include "../../../lib/networkPacks/PacksForClientBattle.h"
#include "../../../lib/spells/ISpellMechanics.h"
#include "../../../lib/spells/ItemSpellRules.h"
#include "../../../server/battles/ItemFallenEnemies.h"
#include "../../../server/battles/ItemRoundEffects.h"

/// Artifacts that take both hands: the rule for the slots, and the effects that no other item has.
class NewTwoHandedItemsTest : public ReworkedArtifactFixture
{
protected:
	static constexpr auto RIGHT = ArtifactPosition::RIGHT_HAND;
	static constexpr auto LEFT = ArtifactPosition::LEFT_HAND;

	static const CSpell * spell(const char * id) { return SpellID(SpellID::decode(id)).toSpell(); }
	static ArtifactID item(const char * id) { return ArtifactID(ArtifactID::decode(id)); }

	void wear(const char * artifact)
	{
		ASSERT_NO_FATAL_FAILURE(startBattleWearing(artifact, RIGHT));
	}

	static int fromItems(const CStack * stack, BonusType type)
	{
		return stack->valOfBonuses(Selector::type()(type).And(Selector::sourceTypeSel(BonusSource::ARTIFACT)));
	}

	static int64_t lost(const CStack * stack) { return int64_t{stack->getMaxHealth()} * stack->unitBaseAmount() - stack->getAvailableHealth(); }

	static void kill(CStack * stack, int64_t creatures)
	{
		int64_t amount = creatures * stack->getMaxHealth();
		stack->damage(amount);
	}

	void settle() { itemFallenEnemies::settle(*gameHandler, *battle()); }

	/// What follows a melee attack that dealt this damage.
	void struck(const CStack * attacker, const CStack * target, int64_t damage, bool killed)
	{
		BattleAttack attack;
		BattleStackAttacked hit;
		hit.attackerID = attacker->unitId();
		hit.stackAttacked = target->unitId();
		hit.damageAmount = damage;
		if(killed)
			hit.flags |= BattleStackAttacked::KILLED;
		attack.bsa.push_back(hit);
		itemFallenEnemies::afterMelee(*gameHandler, *battle(), *attacker, *target, attack);
	}
};

TEST_F(NewTwoHandedItemsTest, BothHandsAreTakenAndFreedTogether)
{
	startGame();
	giveArtifact(attackerSideHero, item("new-horizons:vowKeeper"), RIGHT);
	const auto * blade = attackerSideHero->getArt(RIGHT);
	ASSERT_NE(blade, nullptr);
	const auto * other = attackerSideHero->getSlot(LEFT);
	ASSERT_NE(other, nullptr);
	EXPECT_TRUE(other->locked);
	EXPECT_EQ(other->getArt(), blade);
	EXPECT_FALSE(attackerSideHero->isPositionFree(LEFT));
	EXPECT_EQ(attackerSideHero->getArtPos(blade), ArtifactPosition(RIGHT));
	EXPECT_FALSE(item("core:shieldOfTheDwarvenLords").toArtifact()->canBePutAt(attackerSideHero, LEFT));
	EXPECT_TRUE(item("new-horizons:thinMoonStaff").toArtifact()->canBePutAt(attackerSideHero, RIGHT, true)) << "one two-handed item replaces another";
	gameState()->getMap().removeArtifactInstance(*attackerSideHero, RIGHT);
	EXPECT_TRUE(attackerSideHero->isPositionFree(LEFT));
	EXPECT_TRUE(attackerSideHero->isPositionFree(RIGHT));
}

TEST_F(NewTwoHandedItemsTest, AShieldKeepsTheItemOut)
{
	startGame();
	giveArtifact(attackerSideHero, item("core:shieldOfTheDwarvenLords"), LEFT);
	EXPECT_FALSE(item("new-horizons:vowKeeper").toArtifact()->canBePutAt(attackerSideHero, RIGHT));
	EXPECT_FALSE(item("new-horizons:vowKeeper").toArtifact()->canBePutAt(attackerSideHero, RIGHT, true));
	EXPECT_TRUE(item("core:centaurAxe").toArtifact()->canBePutAt(attackerSideHero, RIGHT));
}

TEST_F(NewTwoHandedItemsTest, SwordSweepsTheHealthiestNeighbour)
{
	wear("new-horizons:vowKeeper");
	auto * men = own("core:swordsman");
	auto * target = addStack(BattleSide::DEFENDER, creatureByName("core:pikeman"), BattleHex(8, 5), 100);
	auto * small = addStack(BattleSide::DEFENDER, creatureByName("core:pikeman"), BattleHex(9, 5), 10);
	auto * large = addStack(BattleSide::DEFENDER, creatureByName("core:pikeman"), BattleHex(8, 6), 90);
	struck(men, target, 400, false);
	EXPECT_GT(lost(large), 0);
	EXPECT_LE(lost(large), 100);
	EXPECT_EQ(lost(small), 0);
	EXPECT_EQ(lost(men), 0);
	const auto before = lost(men);
	struck(target, men, 400, false);
	EXPECT_EQ(lost(men), before) << "the enemy has no such sword";
}

TEST_F(NewTwoHandedItemsTest, ExecutionsFrightenUpToALimit)
{
	wear("new-horizons:headsmanBroadblade");
	auto * men = own("core:swordsman");
	auto * mine = own("core:swordsman", 1);
	auto * witness = enemy("core:swordsman");
	auto * fallen = enemy("core:pikeman", 1);
	const auto morale = witness->moraleVal();
	const auto own = mine->moraleVal();
	struck(men, fallen, 100, false);
	EXPECT_EQ(witness->moraleVal(), morale);
	const auto dread = [witness] { return witness->valOfBonuses(Selector::type()(BonusType::MORALE).And(Selector::sourceTypeSel(BonusSource::OTHER))); };
	for(const int expected : {-1, -2, -3, -3})
	{
		struck(men, fallen, 1000, true);
		EXPECT_EQ(dread(), expected);
	}
	EXPECT_EQ(mine->moraleVal(), own);
}

TEST_F(NewTwoHandedItemsTest, HarvestCountsEveryStackOnce)
{
	wear("new-horizons:harvesterScythe");
	auto * first = enemy("core:pikeman");
	auto * second = enemy("core:pikeman", 1);
	auto * mine = own("core:pikeman");
	attackerSideHero->setNormalSpellPoints(10);
	settle();
	EXPECT_EQ(attackerSideHero->getManaAvailable(), 10);
	kill(first, 100);
	kill(mine, 100);
	settle();
	settle();
	EXPECT_EQ(attackerSideHero->getManaAvailable(), 16);
	kill(second, 100);
	settle();
	EXPECT_EQ(attackerSideHero->getManaAvailable(), 22);
}

TEST_F(NewTwoHandedItemsTest, VigilRaisesTheLivingOnly)
{
	wear("new-horizons:lastVigilStaff");
	auto * living = enemy("core:pikeman");
	auto * dead = enemy("core:zombie", 1);
	const auto skeletons = [this]
	{
		int32_t result = 0;
		for(const auto * unit : battle()->battleGetAllUnits(false))
			if(unit->unitSide() == BattleSide::ATTACKER && unit->isSummoned() && unit->alive() && unit->creatureId() == creatureByName("core:skeleton"))
				result += unit->getCount();
		return result;
	};
	kill(dead, 100);
	settle();
	EXPECT_EQ(skeletons(), 0);
	const auto id = living->unitId();
	kill(living, 100);
	settle();
	settle();
	EXPECT_EQ(skeletons(), 25);
	const auto * remains = battle()->battleGetUnitByID(id);
	EXPECT_TRUE(!remains || remains->isGhost()) << "the remains are used up";
}

TEST_F(NewTwoHandedItemsTest, CrookMendsTheMostWounded)
{
	wear("new-horizons:crookOfMercy");
	auto * bruised = own("core:angel");
	auto * wounded = own("core:angel", 1);
	auto * dead = own("core:zombie", 2);
	int64_t little = 20;
	int64_t much = 180;
	int64_t some = 10;
	bruised->damage(little);
	wounded->damage(much);
	dead->damage(some);
	itemRoundEffects::beginRound(*gameHandler, *battle(), false);
	EXPECT_EQ(lost(bruised), 20);
	EXPECT_EQ(lost(wounded), 180 - std::min(180, 30 + attackerSideHero->getPrimSkillLevel(PrimarySkill::SPELL_POWER)));
	EXPECT_EQ(lost(dead), 10);
}

TEST_F(NewTwoHandedItemsTest, SpearIsMadeForLargeGame)
{
	wear("new-horizons:boarSpear");
	auto * men = own("core:swordsman");
	auto * same = enemy("core:swordsman");
	EXPECT_NEAR(percentMore(damage(men, enemy("core:angel", 1)), damage(same, own("core:angel", 1))), 15, 1);
	EXPECT_NEAR(percentMore(damage(men, enemy("core:pikeman", 2)), damage(same, own("core:pikeman", 2))), 0, 1);
}

TEST_F(NewTwoHandedItemsTest, GlaiveGivesMeleeTroopsOneMoreAttack)
{
	wear("new-horizons:longReachGlaive");
	const auto limit = [](const CStack * stack) { return newHorizonsOpportunityAttack::maxPerRound(*stack); };
	EXPECT_EQ(limit(own("core:swordsman")), limit(enemy("core:swordsman")) + 1);
	EXPECT_EQ(limit(own("core:marksman", 1)), limit(enemy("core:marksman", 1)));
	EXPECT_EQ(limit(own("core:hydra", 2)), std::numeric_limits<int32_t>::max());
}

TEST_F(NewTwoHandedItemsTest, HalberdAnswersWhileHolding)
{
	wear("new-horizons:gatewardenHalberd");
	auto * men = own("core:swordsman");
	auto * target = enemy("core:naga");
	BattleAttackInfo answer(men, target, 0, false);
	answer.retaliation = true;
	EXPECT_EQ(itemStrikes::holdingRetaliationPercent(answer), 0);
	men->defending = true;
	if(men->holding())
	{
		EXPECT_EQ(itemStrikes::holdingRetaliationPercent(answer), 15);
	}
	answer.retaliation = false;
	EXPECT_EQ(itemStrikes::holdingRetaliationPercent(answer), 0);
}

TEST_F(NewTwoHandedItemsTest, ThinMoonShinesOnTheFirstSpell)
{
	wear("new-horizons:thinMoonStaff");
	const auto power = [this] { return itemSpellRules::spellPower(*attackerSideHero, *spell("core:magicArrow"), 50); };
	EXPECT_EQ(power(), 70);
	EXPECT_EQ(itemSpellRules::firstSpellPenetration(*attackerSideHero), 2500);
	EXPECT_EQ(itemSpellRules::firstSpellPenetration(*defenderSideHero), 0);
	auto * target = enemy("core:naga");
	spells::BattleCast event(battle(), attackerSideHero, spells::Mode::HERO, spell("core:magicArrow"));
	event.cast(gameHandler->spellEnv.get(), spells::Target{spells::Destination(target)});
	settle();
	EXPECT_EQ(power(), 50);
	EXPECT_EQ(itemSpellRules::firstSpellPenetration(*attackerSideHero), 0);
}

TEST_F(NewTwoHandedItemsTest, FrostSpellsSlow)
{
	wear("new-horizons:deepShellStaff");
	const auto slowed = [](const CStack * stack) { return stack->hasBonus(Selector::source(BonusSource::SPELL_EFFECT, BonusSourceID(spell("core:slow")->getId()))); };
	auto * frozen = enemy("core:naga");
	auto * struckByLightning = enemy("core:naga", 1);
	const auto cast = [this](const char * id, const CStack * target)
	{
		spells::BattleCast event(battle(), attackerSideHero, spells::Mode::HERO, spell(id));
		event.cast(gameHandler->spellEnv.get(), spells::Target{spells::Destination(target)});
	};
	cast("core:lightningBolt", struckByLightning);
	EXPECT_FALSE(slowed(struckByLightning));
	cast("core:iceBolt", frozen);
	EXPECT_TRUE(slowed(frozen));
}

TEST_F(NewTwoHandedItemsTest, BellRingsInTheFirstRound)
{
	wear("new-horizons:pilgrimBellStaff");
	auto * men = own("core:swordsman");
	beginCombat();
	EXPECT_EQ(fromItems(men, BonusType::MORALE), 2);
	advanceRound();
	EXPECT_EQ(fromItems(men, BonusType::MORALE), 0);
}
