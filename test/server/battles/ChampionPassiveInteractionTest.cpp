/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "ChampionPassiveFixture.h"
#include "../../../lib/CRandomGenerator.h"
#include "../../../lib/battle/NewHorizonsStun.h"
#include "../../../lib/battle/engagement/Engagement.h"
#include "../../../lib/bonuses/BonusParameters.h"
#include "../../../lib/serializer/CMemorySerializer.h"
#include "../../../server/battles/BattleProcessor.h"
#include "../../../server/battles/BattleSpecialtyProcs.h"

/// The passives of champion classes where they meet other rules of a battle.

namespace
{
using namespace championPassiveTest;

class ChampionPassiveInteractionTest : public ChampionPassiveTest
{
protected:
	void begin(const char * champion)
	{
		ASSERT_NO_FATAL_FAILURE(prepare(champion));
		beginCombat();
		choose(champion);
	}

	std::unique_ptr<BattleInfo> saved()
	{
		CMemorySerializer wire;
		wire.oser & *battle();
		wire.iser.cb = gameState().get();
		auto result = std::make_unique<BattleInfo>(gameState().get());
		wire.iser & *result;
		return result;
	}

	/// Everybody defends until the condition holds; false when two rounds bring nothing.
	bool passTurnsUntil(const std::function<bool()> & done)
	{
		const auto last = battle()->getRound() + 2;
		while(!done())
		{
			const auto * active = battle()->battleActiveUnit();
			if(battle()->getRound() > last || !active || !gameHandler->battles->makePlayerBattleAction(BattleID(0),
				battle()->sideToPlayer(active->unitSide()), BattleAction::makeDefend(active)))
				return false;
		}
		return true;
	}

	static int gained(const battle::Unit & unit) { return unit.valOfBonuses(BonusType::GENERAL_DAMAGE_PREMY); }

	/// With this much more, a chance of 20% is 96% without the Scalelord and certain with it.
	void almostCertainAbilities()
	{
		attackerSideHero->addNewBonus(std::make_shared<Bonus>(BonusDuration::PERMANENT, BonusType::ABILITY_CHANCE_PERCENT,
			BonusSource::OTHER, 380, BonusSourceID()));
		battle()->nodeHasChanged();
	}

	battle::engagement::Forecast shown(const CStack * attacker, const CStack * defender)
	{
		namespace engagement = battle::engagement;
		engagement::Leg leg;
		leg.from = attacker->getPosition();
		const auto description = engagement::meleeEngagement(*battle(), *attacker, *defender, leg);
		EXPECT_TRUE(description.supported()) << description.unsupported;
		return engagement::forecast(*battle(), description, *attacker, *defender);
	}
};
}

TEST_F(ChampionPassiveInteractionTest, ABattleKeepsTheRecordsOfThePassivesInASave)
{
	ASSERT_NO_FATAL_FAILURE(begin("new-horizons:archmage"));
	castFreely("core:bless", attackerSideHero, swordsman);
	castFreely("core:magicArrow", attackerSideHero, enemySwordsman);
	const auto & casts = battle()->getWisdomCombatState(BattleSide::ATTACKER);
	ASSERT_EQ(casts.ownActionCasts, 2u);
	const auto loaded = saved();
	const auto & restored = loaded->getWisdomCombatState(BattleSide::ATTACKER);
	EXPECT_EQ(restored.ownActionCasts, 2u) << "Archmage";
	EXPECT_TRUE(restored.castInRound(battle()->getRound())) << "Warsinger";
	EXPECT_FALSE(restored.castInRound(battle()->getRound() + 1));
}

TEST_F(ChampionPassiveInteractionTest, ABattleKeepsTheMarkOfThePrimalistAndTheGainOfTheWarlordInASave)
{
	ASSERT_NO_FATAL_FAILURE(begin("new-horizons:primalist"));
	castFreely("core:magicArrow", attackerSideHero, enemySwordsman);
	ASSERT_TRUE(enemySwordsman->hasBonusOfType(BonusType::SPELL_WOUND));
	auto gain = std::make_shared<Bonus>(BonusDuration::PERMANENT, BonusType::KILL_DAMAGE, BonusSource::OTHER, 5, BonusSourceID());
	gain->parameters = std::make_shared<BonusParameters>(25);
	attackerSideHero->addNewBonus(gain);
	battle()->nodeHasChanged();
	auto * victim = addStack(BattleSide::DEFENDER, creatureByName("core:pikeman"), BattleHex(9, 2), 500);
	const auto * fighter = addStack(BattleSide::ATTACKER, creatureByName("core:swordsman"), BattleHex(8, 2), 50);
	blockRetaliation(victim);
	ASSERT_TRUE(attack(fighter, victim->getPosition()));
	ASSERT_EQ(gained(*fighter), 5);

	const auto loaded = saved();
	const auto * marked = loaded->battleGetUnitByID(enemySwordsman->unitId());
	ASSERT_TRUE(marked);
	const auto wound = marked->getBonus(Selector::type()(BonusType::SPELL_WOUND));
	ASSERT_TRUE(wound);
	EXPECT_EQ(wound->val, 20);
	EXPECT_EQ(wound->turnsRemain, 1);
	EXPECT_EQ(wound->spellCasterOwner, PlayerColor(0));
	const auto * killer = loaded->battleGetUnitByID(fighter->unitId());
	ASSERT_TRUE(killer);
	const auto held = killer->getBonus(Selector::type()(BonusType::GENERAL_DAMAGE_PREMY));
	ASSERT_TRUE(held);
	EXPECT_EQ(held->val, 5);
}

TEST_F(ChampionPassiveInteractionTest, TheWarlordCountsTheKillsOfARetaliation)
{
	ASSERT_NO_FATAL_FAILURE(begin("new-horizons:warlord"));
	const auto * defended = addStack(BattleSide::ATTACKER, creatureByName("core:swordsman"), BattleHex(8, 2), 100);
	const auto * assailant = addStack(BattleSide::DEFENDER, creatureByName("core:pikeman"), BattleHex(9, 2), 200);
	const int before = assailant->getCount();
	ASSERT_TRUE(attack(assailant, defended->getPosition()));
	ASSERT_LT(assailant->getCount(), before);
	EXPECT_EQ(gained(*defended), 5);
	EXPECT_EQ(gained(*assailant), 0) << "the enemy has no Warlord";
}

TEST_F(ChampionPassiveInteractionTest, TheWarlordCountsTheKillsAmongSecondaryTargets)
{
	ASSERT_NO_FATAL_FAILURE(begin("new-horizons:warlord"));
	auto * fighter = addStack(BattleSide::ATTACKER, creatureByName("core:pikeman"), BattleHex(8, 3), 40);
	fighter->addNewBonus(std::make_shared<Bonus>(BonusDuration::ONE_BATTLE, BonusType::ATTACKS_ALL_ADJACENT, BonusSource::OTHER, 1, BonusSourceID()));
	const auto around = fighter->getPosition().getNeighbouringTiles();
	auto * primary = addStack(BattleSide::DEFENDER, creatureByName("core:azureDragon"), fighter->getPosition().cloneInDirection(BattleHex::RIGHT), 50);
	auto * secondary = addStack(BattleSide::DEFENDER, creatureByName("core:pikeman"), fighter->getPosition().cloneInDirection(BattleHex::LEFT), 100);
	ASSERT_TRUE(around.contains(secondary->getPosition()));
	blockRetaliation(primary);
	ASSERT_TRUE(attack(fighter, primary->getPosition()));
	ASSERT_EQ(primary->getCount(), 50);
	ASSERT_LT(secondary->getCount(), 100);
	EXPECT_EQ(gained(*fighter), 5);
}

TEST_F(ChampionPassiveInteractionTest, BurnAwayLeavesTheBeneficialSpellsOfAnArchdruid)
{
	ASSERT_NO_FATAL_FAILURE(prepare("new-horizons:archdruid"));
	defenderSideHero->setHeroType(HeroTypeID(HeroTypeID::decode("core:xarfax")));
	defenderSideHero->replaceCapturedPrimaryGrowthRules(resolveHeroRules(heroRules(), defenderSideHero->getHeroClassID()));
	battle()->nodeHasChanged();
	beginCombat();
	const auto blessed = [this] { return swordsman->hasBonusFrom(BonusSource::SPELL_EFFECT, BonusSourceID(SpellID(SpellID::BLESS))); };
	for(const char * champion : {"", "new-horizons:archdruid"})
	{
		choose(champion);
		castFreely("core:bless", attackerSideHero, swordsman);
		ASSERT_TRUE(blessed());
		const auto health = swordsman->getAvailableHealth();
		castFreely("core:fireball", defenderSideHero, spells::Destination(swordsman->getPosition()));
		ASSERT_LT(swordsman->getAvailableHealth(), health);
		EXPECT_EQ(blessed(), *champion != 0) << champion;
	}
}

TEST_F(ChampionPassiveInteractionTest, TheHexweaverStrengthensAHarmfulSpellWithoutDamage)
{
	ASSERT_NO_FATAL_FAILURE(prepare("new-horizons:hexweaver"));
	beginCombat();
	attackerSideHero->setPrimarySkill(PrimarySkill::SPELL_POWER, 20, ChangeValueMode::ABSOLUTE);
	const auto strength = [this](const char * champion, int place)
	{
		choose(champion);
		const auto * target = enemy("core:swordsman", place);
		const SpellID spell(SpellID::decode("new-horizons:frailty"));
		castFreely("new-horizons:frailty", attackerSideHero, target);
		int result = 0;
		const auto effects = target->getBonuses(Selector::source(BonusSource::SPELL_EFFECT, BonusSourceID(spell)));
		for(const auto & effect : *effects)
			result = std::max(result, std::abs(effect->val));
		return result;
	};
	const int plain = strength("", 2);
	const int stronger = strength("new-horizons:hexweaver", 3);
	ASSERT_GT(plain, 0);
	EXPECT_NEAR(100.0 * stronger / plain, 120, 100.0 / plain + 0.5);
}

TEST_F(ChampionPassiveInteractionTest, TheGravecallerAndThePrimalistFollowTheLaterHitsOfALastingSpell)
{
	for(const std::string champion : {"new-horizons:gravecaller", "new-horizons:primalist"})
	{
		SCOPED_TRACE(champion);
		ASSERT_NO_FATAL_FAILURE(begin(champion.c_str()));
		attackerSideHero->setPrimarySkill(PrimarySkill::SPELL_POWER, 50, ChangeValueMode::ABSOLUTE);
		loseCreatures(skeleton, 50);
		castFreely("new-horizons:poison", attackerSideHero, enemySwordsman);
		// From the next round on only the poison itself hurts the stack.
		endRound();
		const auto enemyBefore = enemySwordsman->getAvailableHealth();
		const auto ownBefore = skeleton->getAvailableHealth();
		EXPECT_FALSE(enemySwordsman->hasBonusOfType(BonusType::SPELL_WOUND));
		ASSERT_TRUE(passTurnsUntil([&] { return enemySwordsman->getAvailableHealth() < enemyBefore; })) << "the poison never hurt";
		const auto lost = enemyBefore - enemySwordsman->getAvailableHealth();
		if(champion == "new-horizons:gravecaller")
			EXPECT_EQ(skeleton->getAvailableHealth() - ownBefore, lost * 15 / 100);
		else
			EXPECT_EQ(enemySwordsman->valOfBonuses(BonusType::SPELL_WOUND), 20);
	}
}

TEST_F(ChampionPassiveInteractionTest, TheGravecallerCountsOnlyTheHealthThatALethalSpellTook)
{
	ASSERT_NO_FATAL_FAILURE(begin("new-horizons:gravecaller"));
	setSpellPowerRating(attackerSideHero, 400);
	loseCreatures(skeleton, 50);
	const auto * victim = addStack(BattleSide::DEFENDER, creatureByName("core:pikeman"), BattleHex(12, 2), 4);
	const auto health = victim->getAvailableHealth();
	const auto before = skeleton->getAvailableHealth();
	castFreely("core:lightningBolt", attackerSideHero, victim);
	ASSERT_FALSE(victim->alive());
	EXPECT_EQ(skeleton->getAvailableHealth() - before, health * 15 / 100);
}

TEST_F(ChampionPassiveInteractionTest, TheScalelordRaisesTheRollsOfTheServer)
{
	ASSERT_NO_FATAL_FAILURE(prepare("new-horizons:scalelord"));
	beginCombat();
	almostCertainAbilities();
	const auto & rules = battle()->getMagicRules();
	ASSERT_EQ(newHorizonsFrozen::chancePercent(rules), 20);
	const auto freezes = [&](const char * champion, int line)
	{
		choose(champion);
		const auto * ice = addStack(BattleSide::ATTACKER, creatureByName("core:iceElemental"), BattleHex(8, line), 5);
		auto * target = addStack(BattleSide::DEFENDER, creatureByName("core:pikeman"), BattleHex(9, line), 500);
		for(const auto * unit : {ice, static_cast<const CStack *>(target)})
			for(const auto none : {BonusType::NO_LUCK, BonusType::NO_MORALE, BonusType::ALWAYS_MAXIMUM_DAMAGE})
				const_cast<CStack *>(unit)->addNewBonus(std::make_shared<Bonus>(BonusDuration::ONE_BATTLE, none, BonusSource::OTHER, 1, BonusSourceID()));
		// The roll that decides comes first from this seed: 96 to 99 of 0 to 99.
		for(const auto side : {BattleSide::ATTACKER, BattleSide::DEFENDER})
			EXPECT_FALSE(gameHandler->randomizer->rollCombatAbility(battle()->getSideArmy(side)->id, 0));
		int seed = 0;
		while(CRandomGenerator(seed).nextInt(0, 99) < 96)
			++seed;
		gameHandler->randomizer->setSeed(seed);
		EXPECT_TRUE(attack(ice, target->getPosition()));
		return target->frozenLastAppliedRound() == battle()->getRound();
	};
	EXPECT_FALSE(freezes("", 2));
	EXPECT_TRUE(freezes("new-horizons:scalelord", 4));

	const auto * cyclops = addStack(BattleSide::ATTACKER, creatureByName("core:cyclop"), BattleHex(2, 6), 5);
	for(int time = 0; time < 20; ++time)
	{
		const auto * target = addStack(BattleSide::DEFENDER, creatureByName("core:pikeman"), BattleHex(12, 6), 10);
		battleSpecialtyProcs::resolveStun(*gameHandler, *gameHandler->battles, *battle(), cyclops->unitId(), target->unitId(), 20);
		EXPECT_TRUE(newHorizonsStun::isStunned(*target)) << time;
		battle()->removeUnit(target->unitId());
	}
}

TEST_F(ChampionPassiveInteractionTest, TheForecastOfAnAttackKnowsTheScalelord)
{
	ASSERT_NO_FATAL_FAILURE(prepare("new-horizons:scalelord"));
	beginCombat();
	almostCertainAbilities();
	int line = 2;
	// Frozen and petrified stacks strike nobody back: a certain effect takes the retaliation out of the forecast.
	for(const char * creature : {"core:iceElemental", "core:basilisk"})
	{
		const auto * attacker = addStack(BattleSide::ATTACKER, creatureByName(creature), BattleHex(8, line), 10);
		const auto * defender = addStack(BattleSide::DEFENDER, creatureByName("core:pikeman"), BattleHex(9, line), 500);
		choose("");
		EXPECT_GT(shown(attacker, defender).taken.damage.max, 0) << creature;
		choose("new-horizons:scalelord");
		EXPECT_EQ(shown(attacker, defender).taken.damage.max, 0) << creature;
		line += 3;
	}
}
