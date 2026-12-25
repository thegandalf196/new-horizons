/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "ReworkedArtifactFixture.h"

#include "../../../lib/battle/ItemStrikes.h"
#include "../../../lib/battle/NewHorizonsBeasts.h"
#include "../../../lib/battle/NewHorizonsCreatureBurn.h"
#include "../../../lib/battle/PhysicalPoison.h"
#include "../../../lib/battle/StrikeAftermath.h"
#include "../../../lib/spells/ISpellMechanics.h"
#include "../../../lib/spells/ItemGrimoire.h"
#include "../../../lib/spells/MirrorScales.h"
#include "../../../lib/spells/NewHorizonsMagic.h"
#include "../../../server/battles/ItemRoundEffects.h"

/// The new artifacts for the right and the left hand. Effects that share a rule are tested once for the rule.
class NewHandItemsTest : public ReworkedArtifactFixture
{
protected:
	static const CSpell * spell(const char * id) { return SpellID(SpellID::decode(id)).toSpell(); }

	void wear(const char * artifact, ArtifactPosition slot)
	{
		ASSERT_NO_FATAL_FAILURE(startBattleWearing(artifact, slot));
	}

	int cost(const char * id) const { return battle()->battleGetSpellCost(spell(id), attackerSideHero); }

	static int fromItems(const CStack * stack, BonusType type)
	{
		return stack->valOfBonuses(Selector::type()(type).And(Selector::sourceTypeSel(BonusSource::ARTIFACT)));
	}

	void cast(const char * id, const CGHeroInstance * hero, const CStack * target)
	{
		spells::BattleCast event(battle(), hero, spells::Mode::HERO, spell(id));
		event.cast(gameHandler->spellEnv.get(), spells::Target{spells::Destination(target)});
	}

	static std::shared_ptr<Bonus> harm(const char * id, int rounds)
	{
		auto result = std::make_shared<Bonus>(BonusDuration::N_TURNS, BonusType::STACKS_SPEED, BonusSource::SPELL_EFFECT, -1,
			BonusSourceID(spell(id)->getId()));
		result->turnsRemain = rounds;
		return result;
	}

	static bool suffers(const CStack * stack, const char * id)
	{
		return stack->hasBonus(Selector::source(BonusSource::SPELL_EFFECT, BonusSourceID(spell(id)->getId())));
	}
};

TEST_F(NewHandItemsTest, SickleDiscountsNatureAndHealing)
{
	wear("new-horizons:goldenSickle", ArtifactPosition::RIGHT_HAND);
	const auto less = [](int full) { return (full * 85 + 99) / 100; };
	for(const auto * id : {"new-horizons:regeneration", "core:resurrection", "core:cure"})
		EXPECT_EQ(cost(id), less(attackerSideHero->getListedSpellCost(spell(id)))) << id;
	EXPECT_EQ(cost("core:fireball"), attackerSideHero->getListedSpellCost(spell("core:fireball")));
}

TEST_F(NewHandItemsTest, AxeCountsForTheFirstMeleeAttackOnly)
{
	wear("new-horizons:raidersBeardedAxe", ArtifactPosition::RIGHT_HAND);
	auto * men = own("core:swordsman");
	auto * other = own("core:swordsman", 1);
	auto * target = enemy("core:naga");
	const BattleAttackInfo attack(men, target, 0, false);
	EXPECT_EQ(itemStrikes::firstMeleeDamagePercent(attack), 15);
	EXPECT_EQ(itemStrikes::firstMeleeDamagePercent(BattleAttackInfo(men, target, 0, true)), 0);
	const auto first = damage(men, target);
	strikeAftermath::PrimaryHit hit;
	hit.landed = true;
	hit.damage = 10;
	int marked = 0;
	for(const auto & plan : strikeAftermath::primaryPlans(*battle(), attack, hit))
		for(const auto & bonus : plan.add)
			if(plan.target == men->unitId() && bonus.type == BonusType::FIRST_MELEE_DAMAGE)
			{
				++marked;
				men->addNewBonus(std::make_shared<Bonus>(bonus));
			}
	EXPECT_EQ(marked, 1);
	EXPECT_EQ(itemStrikes::firstMeleeDamagePercent(attack), 0);
	EXPECT_LT(damage(men, target), first);
	EXPECT_EQ(damage(other, target), first) << "each stack has its own first attack";
}

TEST_F(NewHandItemsTest, FalchionSetsTheTargetOnFire)
{
	wear("new-horizons:kilnheartFalchion", ArtifactPosition::RIGHT_HAND);
	auto * men = own("core:swordsman");
	auto * target = enemy("core:naga");
	const BattleAttackInfo attack(men, target, 0, false);
	ASSERT_TRUE(newHorizonsCreatureBurn::eligible(*battle(), attack));
	EXPECT_FALSE(newHorizonsCreatureBurn::eligible(*battle(), BattleAttackInfo(target, men, 0, false)));
	const auto plan = newHorizonsCreatureBurn::plan(*battle(), attack, 500);
	ASSERT_EQ(plan.add.size(), 1);
	EXPECT_EQ(plan.target, target->unitId());
	EXPECT_EQ(plan.add.front().val, 50);
	EXPECT_TRUE(newHorizonsCreatureBurn::isBurn(&plan.add.front()));
	EXPECT_EQ(plan.add.front().source, BonusSource::ARTIFACT);
}

TEST_F(NewHandItemsTest, SerpentWandStrengthensPoison)
{
	wear("new-horizons:serpentWand", ArtifactPosition::RIGHT_HAND);
	EXPECT_EQ(hazardousBeasts::poisonPercent(*own("core:wyvernMonarch")), 130);
	EXPECT_EQ(hazardousBeasts::poisonPercent(*enemy("core:wyvernMonarch")), 100);
	EXPECT_EQ(newHorizonsMagic::poisonBaseBonusPercent(attackerSideHero), 30);
	EXPECT_EQ(newHorizonsMagic::poisonBaseBonusPercent(defenderSideHero), 0);
}

TEST_F(NewHandItemsTest, StormRodLetsLightningJumpOnce)
{
	wear("new-horizons:copperStormRod", ArtifactPosition::RIGHT_HAND);
	auto * target = enemy("core:naga");
	auto * neighbour = addStack(BattleSide::DEFENDER, creatureByName("core:naga"),
		BattleHex(target->getPosition().toInt() - 1), 60);
	auto * far = enemy("core:naga", 2);
	const auto before = std::array{target->getAvailableHealth(), neighbour->getAvailableHealth(), far->getAvailableHealth()};
	cast("core:lightningBolt", attackerSideHero, target);
	const auto whole = before[0] - target->getAvailableHealth();
	ASSERT_GT(whole, 0);
	EXPECT_EQ(before[1] - neighbour->getAvailableHealth(), whole * 40 / 100);
	EXPECT_EQ(far->getAvailableHealth(), before[2]);
	const auto after = neighbour->getAvailableHealth();
	cast("core:magicArrow", attackerSideHero, target);
	EXPECT_EQ(neighbour->getAvailableHealth(), after) << "no other spell jumps";
}

TEST_F(NewHandItemsTest, CenserEndsTheLongestHarmEachRound)
{
	wear("new-horizons:swingingCenser", ArtifactPosition::LEFT_HAND);
	auto * men = own("core:swordsman");
	auto * others = own("core:swordsman", 1);
	auto * theirs = enemy("core:naga");
	men->addNewBonus(harm("core:slow", 2));
	others->addNewBonus(harm("core:curse", 5));
	theirs->addNewBonus(harm("core:slow", 9));
	ASSERT_TRUE(physicalPoison::apply(men, 40, 0));
	const auto begin = [this] { itemRoundEffects::beginRound(*gameHandler, *battle(), false); };
	begin();
	EXPECT_FALSE(suffers(others, "core:curse"));
	EXPECT_TRUE(suffers(men, "core:slow"));
	begin();
	EXPECT_EQ(physicalPoison::tickDamage(men), 0) << "Poison lasts three turns, Slow two";
	EXPECT_TRUE(suffers(men, "core:slow"));
	begin();
	EXPECT_FALSE(suffers(men, "core:slow"));
	EXPECT_TRUE(suffers(theirs, "core:slow"));
	begin();
}

TEST_F(NewHandItemsTest, DaggerTakesItsPriceFromTheLargestLivingStack)
{
	wear("new-horizons:ritualWaveDagger", ArtifactPosition::RIGHT_HAND);
	EXPECT_EQ(attackerSideHero->valOfBonuses(BonusType::COMBAT_MANA_BONUS), 20);
	auto * men = own("core:swordsman");
	auto * dead = own("core:skeleton", 1);
	auto * theirs = enemy("core:naga");
	itemRoundEffects::beginRound(*gameHandler, *battle(), false);
	EXPECT_EQ(men->getCount(), 100);
	itemRoundEffects::beginRound(*gameHandler, *battle(), true);
	int living = 0;
	for(const auto * stack : battle()->battleGetAllStacks(false))
		if(stack->unitSide() == BattleSide::ATTACKER && stack != dead)
			living += stack->unitBaseAmount() - stack->getCount();
	EXPECT_GE(living, 1);
	EXPECT_EQ(dead->getCount(), 100);
	EXPECT_EQ(theirs->getCount(), 100);
}

TEST_F(NewHandItemsTest, ShieldTurnsOneSpellForTheWholeArmy)
{
	wear("new-horizons:stillWaterShield", ArtifactPosition::LEFT_HAND);
	auto * men = own("core:swordsman");
	auto * others = own("core:swordsman", 1);
	auto * theirs = enemy("core:naga");
	EXPECT_FALSE(newHorizonsMirrorScales::ready(*men)) << "the item is not the creature's own ability";
	EXPECT_TRUE(newHorizonsMirrorScales::itemReady(*battle(), *men));
	EXPECT_FALSE(newHorizonsMirrorScales::itemReady(*battle(), *theirs));
	const auto turned = [this](const CStack * target)
	{
		spells::BattleCast event(battle(), defenderSideHero, spells::Mode::HERO, spell("core:magicArrow"));
		return newHorizonsMirrorScales::turnedTo(*spell("core:magicArrow")->battleMechanics(&event), *target);
	};
	ASSERT_NE(turned(men), nullptr);
	EXPECT_EQ(turned(men)->unitSide(), BattleSide::DEFENDER);
	const auto health = men->getAvailableHealth();
	cast("core:magicArrow", defenderSideHero, men);
	EXPECT_EQ(men->getAvailableHealth(), health);
	EXPECT_EQ(turned(men), nullptr);
	EXPECT_EQ(turned(others), nullptr);
	cast("core:magicArrow", defenderSideHero, others);
	EXPECT_LT(others->getAvailableHealth(), others->getMaxHealth() * 100);
}

TEST_F(NewHandItemsTest, GrimoireOpensOnePageAWeek)
{
	wear("new-horizons:liddedGrimoire", ArtifactPosition::LEFT_HAND);
	const auto open = itemGrimoire::openSpell(*attackerSideHero);
	ASSERT_TRUE(open.hasValue());
	EXPECT_LE(attackerSideHero->getSpellLevel(open.toSpell()), 3);
	EXPECT_TRUE(open.toSpell()->isCombat());
	const auto next = itemGrimoire::openSpell(*attackerSideHero, 1);
	EXPECT_NE(next, open);
	EXPECT_TRUE(itemGrimoire::sourceOf(*attackerSideHero, open).has_value());
	EXPECT_FALSE(itemGrimoire::sourceOf(*attackerSideHero, next).has_value());
	EXPECT_TRUE(attackerSideHero->canCastThisSpell(open.toSpell()));
	EXPECT_FALSE(itemGrimoire::openSpell(*defenderSideHero).hasValue());
	std::set<SpellID> pages;
	for(int week = 0; week < 10; ++week)
		pages.insert(itemGrimoire::openSpell(*attackerSideHero, week));
	EXPECT_EQ(pages.size(), 10) << "no spell returns before all the others were open";
}

TEST_F(NewHandItemsTest, SceptreFrightensOnlyTheUndeadOfTheEnemy)
{
	wear("new-horizons:sunSceptre", ArtifactPosition::RIGHT_HAND);
	EXPECT_EQ(fromItems(enemy("core:skeleton"), BonusType::STACKS_INITIATIVE_FLAT), -2);
	EXPECT_EQ(fromItems(enemy("core:naga", 1), BonusType::STACKS_INITIATIVE_FLAT), 0);
	EXPECT_EQ(fromItems(own("core:skeleton"), BonusType::STACKS_INITIATIVE_FLAT), 0);
}

TEST_F(NewHandItemsTest, SabreLetsRidersPass)
{
	wear("new-horizons:outriderSabre", ArtifactPosition::RIGHT_HAND);
	EXPECT_TRUE(own("core:champion")->hasBonusOfType(BonusType::IGNORES_OPPORTUNITY_ATTACKS));
	EXPECT_FALSE(own("core:swordsman", 1)->hasBonusOfType(BonusType::IGNORES_OPPORTUNITY_ATTACKS));
}

TEST_F(NewHandItemsTest, MarshbackShieldProtectsTheSlow)
{
	wear("new-horizons:marshbackShield", ArtifactPosition::LEFT_HAND);
	auto * slow = own("core:walkingDead");
	auto * fast = own("core:champion", 1);
	EXPECT_EQ(fromItems(slow, BonusType::RESISTANCE), 2000) << "10 points each against melee and ranged attacks";
	EXPECT_EQ(fromItems(fast, BonusType::RESISTANCE), 0);
	slow->addNewBonus(std::make_shared<Bonus>(BonusDuration::ONE_BATTLE, BonusType::STACKS_SPEED, BonusSource::SPELL_EFFECT, 5, BonusSourceID()));
	EXPECT_EQ(fromItems(slow, BonusType::RESISTANCE), 2000) << "the natural Speed counts";
}

TEST_F(NewHandItemsTest, HornAndTallowRuleTheFirstRound)
{
	startGame();
	giveArtifact(attackerSideHero, ArtifactID(ArtifactID::decode("new-horizons:firstChargeHorn")), ArtifactPosition::LEFT_HAND);
	giveArtifact(defenderSideHero, ArtifactID(ArtifactID::decode("new-horizons:handOfTallow")), ArtifactPosition::LEFT_HAND);
	startBattle();
	const auto * men = own("core:swordsman");
	beginCombat();
	EXPECT_EQ(fromItems(men, BonusType::STACKS_SPEED), 2);
	EXPECT_EQ(fromItems(men, BonusType::STACKS_INITIATIVE_FLAT), -3);
	advanceRound();
	EXPECT_EQ(fromItems(men, BonusType::STACKS_SPEED), 0);
	EXPECT_EQ(fromItems(men, BonusType::STACKS_INITIATIVE_FLAT), 0);
}
