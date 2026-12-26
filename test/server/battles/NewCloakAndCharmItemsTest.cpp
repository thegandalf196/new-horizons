/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "ReworkedArtifactFixture.h"

#include "../../../lib/bonuses/BonusSelector.h"
#include "../../../lib/spells/ISpellMechanics.h"
#include "../../../lib/spells/ItemSpellRules.h"
#include "../../../server/battles/ItemOpenings.h"
#include "../../../server/battles/ItemRoundEffects.h"
#include "../../../server/battles/ItemVictoryRewards.h"

/// The new artifacts for shoulders, neck, fingers, feet and pockets that act in battle.
class NewCloakAndCharmItemsTest : public ReworkedArtifactFixture
{
protected:
	static const CSpell * spell(const char * id) { return SpellID(SpellID::decode(id)).toSpell(); }

	void wear(const char * artifact, ArtifactPosition slot)
	{
		ASSERT_NO_FATAL_FAILURE(startBattleWearing(artifact, slot));
	}

	static int fromItems(const CStack * stack, BonusType type)
	{
		return stack->valOfBonuses(Selector::type()(type).And(Selector::sourceTypeSel(BonusSource::ARTIFACT)));
	}

	void cast(const char * id, const CGHeroInstance * hero, const CStack * target)
	{
		spells::BattleCast event(battle(), hero, spells::Mode::HERO, spell(id));
		event.cast(gameHandler->spellEnv.get(), spells::Target{spells::Destination(target)});
	}

	void begin(bool firstRound = false) { itemRoundEffects::beginRound(*gameHandler, *battle(), firstRound); }

	static int64_t lost(const CStack * stack) { return int64_t{stack->getMaxHealth()} * stack->unitBaseAmount() - stack->getAvailableHealth(); }

	static void kill(CStack * stack, int64_t creatures)
	{
		int64_t amount = creatures * stack->getMaxHealth();
		stack->damage(amount);
	}
};

TEST_F(NewCloakAndCharmItemsTest, MantleHalvesTheFirstHarmfulSpellOnly)
{
	wear("new-horizons:constellationMantle", ArtifactPosition::SHOULDERS);
	auto * men = own("core:swordsman");
	auto * others = own("core:swordsman", 1);
	ASSERT_TRUE(itemSpellRules::firstHostileSpellWaits(*men));
	Bonus slow(BonusDuration::N_TURNS, BonusType::STACKS_SPEED, BonusSource::SPELL_EFFECT, -4, BonusSourceID(spell("core:slow")->getId()));
	slow.turnsRemain = 5;
	EXPECT_TRUE(itemSpellRules::softenHarm(*men, slow));
	EXPECT_EQ(slow.turnsRemain, 2);
	EXPECT_EQ(slow.val, -4);
	cast("core:magicArrow", defenderSideHero, men);
	const auto first = lost(men);
	ASSERT_GT(first, 0);
	EXPECT_FALSE(itemSpellRules::firstHostileSpellWaits(*others)) << "one spell for the whole army";
	cast("core:magicArrow", defenderSideHero, others);
	EXPECT_NEAR(static_cast<double>(lost(others)), 2.0 * static_cast<double>(first), 2);
}

TEST_F(NewCloakAndCharmItemsTest, BearskinHoldsAgainstSlowAndRoots)
{
	wear("new-horizons:bearskinMantle", ArtifactPosition::SHOULDERS);
	auto * men = own("core:swordsman");
	Bonus slow(BonusDuration::N_TURNS, BonusType::STACKS_SPEED, BonusSource::SPELL_EFFECT, -25, BonusSourceID());
	slow.turnsRemain = 3;
	EXPECT_TRUE(itemSpellRules::softenHarm(*men, slow));
	EXPECT_EQ(slow.val, -12);
	EXPECT_EQ(slow.turnsRemain, 3);
	Bonus root(BonusDuration::N_TURNS, BonusType::BIND_EFFECT, BonusSource::SPELL_EFFECT, 0, BonusSourceID());
	root.turnsRemain = 2;
	EXPECT_TRUE(itemSpellRules::softenHarm(*men, root));
	EXPECT_EQ(root.turnsRemain, 1);
	EXPECT_FALSE(itemSpellRules::softenHarm(*men, root));
	EXPECT_FALSE(itemSpellRules::softenHarm(*enemy("core:naga"), slow));
}

TEST_F(NewCloakAndCharmItemsTest, RavensFrightenStacksThatHaveLostHalf)
{
	wear("new-horizons:ravenMantle", ArtifactPosition::SHOULDERS);
	auto * bleeding = enemy("core:swordsman");
	auto * whole = enemy("core:swordsman", 1);
	auto * mine = own("core:swordsman");
	const auto morale = bleeding->moraleVal();
	kill(bleeding, 50);
	kill(mine, 60);
	const auto mineBefore = mine->moraleVal();
	begin();
	EXPECT_EQ(bleeding->moraleVal(), morale - 2);
	EXPECT_EQ(whole->moraleVal(), morale);
	EXPECT_EQ(mine->moraleVal(), mineBefore);
}

TEST_F(NewCloakAndCharmItemsTest, BeadsEncourageOnceAfterTheFirstLoss)
{
	wear("new-horizons:beadsOfTheLongNight", ArtifactPosition::NECK);
	auto * fallen = own("core:pikeman");
	auto * second = own("core:pikeman", 1);
	auto * men = own("core:swordsman", 2);
	const auto gained = [men] { return men->valOfBonuses(Selector::type()(BonusType::MORALE).And(Selector::sourceTypeSel(BonusSource::OTHER))); };
	begin();
	EXPECT_EQ(gained(), 0);
	kill(fallen, 100);
	begin();
	EXPECT_EQ(gained(), 2);
	kill(second, 100);
	begin();
	EXPECT_EQ(gained(), 2) << "once in a battle";
}

TEST_F(NewCloakAndCharmItemsTest, StormComesBackOnce)
{
	wear("new-horizons:bottledStorm", ArtifactPosition::NECK);
	auto * target = enemy("core:naga");
	cast("core:lightningBolt", attackerSideHero, target);
	const auto first = lost(target);
	ASSERT_GT(first, 1);
	begin();
	EXPECT_EQ(lost(target), first + first / 2);
	begin();
	EXPECT_EQ(lost(target), first + first / 2);
	cast("core:lightningBolt", attackerSideHero, target);
	const auto after = lost(target);
	begin();
	EXPECT_EQ(lost(target), after) << "only the first spell of the battle";
}

TEST_F(NewCloakAndCharmItemsTest, CinderWalkersIgnoreFireWalls)
{
	wear("new-horizons:cinderWalkers", ArtifactPosition::FEET);
	EXPECT_TRUE(own("core:swordsman")->hasBonusOfType(BonusType::FIRE_WALL_PROTECTION));
	EXPECT_FALSE(enemy("core:naga")->hasBonusOfType(BonusType::FIRE_WALL_PROTECTION));
}

TEST_F(NewCloakAndCharmItemsTest, MirrorLendsOneEnemySpell)
{
	startGame();
	giveArtifact(attackerSideHero, ArtifactID(ArtifactID::decode("new-horizons:mirrorOfTheOtherSide")), ArtifactPosition::MISC1);
	defenderSideHero->addSpellToSpellbook(spell("core:magicArrow")->getId());
	defenderSideHero->addSpellToSpellbook(spell("core:lightningBolt")->getId());
	startBattle();
	itemOpenings::borrowEnemySpell(*gameHandler, *battle(), BattleSide::ATTACKER, *attackerSideHero);
	const auto lent = attackerSideHero->getBonusesOfType(BonusType::BORROWED_SPELL);
	ASSERT_EQ(lent->size(), 1);
	const auto borrowed = lent->front()->subtype.as<SpellID>();
	EXPECT_LE(attackerSideHero->getSpellLevel(borrowed.toSpell()), 3);
	EXPECT_TRUE(attackerSideHero->canCastThisSpell(borrowed.toSpell()));
	itemOpenings::borrowEnemySpell(*gameHandler, *battle(), BattleSide::DEFENDER, *defenderSideHero);
	EXPECT_FALSE(defenderSideHero->hasBonusOfType(BonusType::BORROWED_SPELL));
}

TEST_F(NewCloakAndCharmItemsTest, MothKeepsTheLastHelpfulSpell)
{
	wear("new-horizons:mothInAmber", ArtifactPosition::NECK);
	auto * men = own("core:swordsman");
	auto * others = own("core:swordsman", 1);
	const auto haste = spell("core:haste")->getId();
	const auto hasted = [haste](const CStack * stack) { return stack->hasBonus(Selector::source(BonusSource::SPELL_EFFECT, BonusSourceID(haste))); };
	itemOpenings::keepLastSpell(*gameHandler, *attackerSideHero, {haste, spell("core:magicArrow")->getId()});
	ASSERT_TRUE(attackerSideHero->hasBonusOfType(BonusType::KEPT_SPELL));
	itemOpenings::castWaitingSpells(*gameHandler, *battle(), *attackerSideHero);
	EXPECT_TRUE(hasted(men));
	EXPECT_TRUE(hasted(others));
	EXPECT_FALSE(attackerSideHero->hasBonusOfType(BonusType::KEPT_SPELL));
	itemOpenings::keepLastSpell(*gameHandler, *attackerSideHero, {spell("new-horizons:theChosen")->getId()});
	EXPECT_FALSE(attackerSideHero->hasBonusOfType(BonusType::KEPT_SPELL));
}

TEST_F(NewCloakAndCharmItemsTest, MandrakeWorksOnceAWeek)
{
	wear("new-horizons:bottledMandrake", ArtifactPosition::MISC1);
	attackerSideHero->recordItemDay({});
	const auto regeneration = Selector::source(BonusSource::SPELL_EFFECT, BonusSourceID(spell("new-horizons:regeneration")->getId()));
	auto * men = own("core:swordsman");
	auto * dead = own("core:skeleton", 1);
	attackerSideHero->addNewBonus(std::make_shared<Bonus>(BonusDuration::PERMANENT, BonusType::WEEKLY_OPENING_SPELL,
		BonusSource::HERO_SPECIAL, 3, BonusSourceID(), BonusSubtypeID(spell("new-horizons:regeneration")->getId())));
	itemOpenings::castWaitingSpells(*gameHandler, *battle(), *attackerSideHero);
	EXPECT_TRUE(men->hasBonus(regeneration));
	EXPECT_FALSE(dead->hasBonus(regeneration));
	auto * late = own("core:swordsman", 2);
	itemOpenings::castWaitingSpells(*gameHandler, *battle(), *attackerSideHero);
	EXPECT_FALSE(late->hasBonus(regeneration));
}

TEST_F(NewCloakAndCharmItemsTest, FerrymanAndTenantCountTheLosses)
{
	startGame();
	giveArtifact(attackerSideHero, ArtifactID(ArtifactID::decode("new-horizons:ferrymanReliquary")), ArtifactPosition::MISC1);
	giveArtifact(attackerSideHero, ArtifactID(ArtifactID::decode("new-horizons:ringOfTheLastTenant")), ArtifactPosition::RIGHT_RING);
	const auto gone = creatureByName("core:griffin");
	BattleResult result;
	result.winner = BattleSide::ATTACKER;
	const auto weak = creatureByName("core:pikeman");
	result.casualties[BattleSide::ATTACKER] = {{weak, 10}, {gone, 41}, {creatureByName("core:zombie"), 8}};
	const auto back = itemVictoryRewards::returning(*attackerSideHero, result);
	EXPECT_EQ(back.creature, gone);
	EXPECT_EQ(back.count, 6);
	const bool pikemenLeft = std::ranges::any_of(attackerSideHero->Slots(), [weak](const auto & slot) { return slot.second->getCreatureID() == weak; });
	EXPECT_EQ(itemVictoryRewards::skeletonsFromFallen(*attackerSideHero, result), 10 + (pikemenLeft ? 0 : 2)) << "Undead leave no Skeletons";
	EXPECT_EQ(itemVictoryRewards::returning(*defenderSideHero, result).count, 0);
}

TEST_F(NewCloakAndCharmItemsTest, DiceRollForBothSides)
{
	wear("new-horizons:weightedDice", ArtifactPosition::MISC1);
	EXPECT_EQ(fromItems(own("core:swordsman"), BonusType::LUCK), 3);
	EXPECT_EQ(fromItems(enemy("core:naga"), BonusType::LUCK), 3);
}

TEST_F(NewCloakAndCharmItemsTest, SmallCharmsReachTheRightCreatures)
{
	startGame();
	giveArtifact(attackerSideHero, ArtifactID(ArtifactID::decode("new-horizons:acornOfTheFirstOak")), ArtifactPosition::NECK);
	giveArtifact(attackerSideHero, ArtifactID(ArtifactID::decode("new-horizons:saplingRing")), ArtifactPosition::RIGHT_RING);
	giveArtifact(attackerSideHero, ArtifactID(ArtifactID::decode("new-horizons:briarBloodRing")), ArtifactPosition::LEFT_RING);
	startBattle();
	auto * elf = own("core:woodElf");
	auto * men = own("core:swordsman", 1);
	auto * dead = own("core:skeleton", 2);
	EXPECT_EQ(fromItems(elf, BonusType::STACK_HEALTH), 10);
	EXPECT_EQ(fromItems(men, BonusType::STACK_HEALTH), 0);
	EXPECT_EQ(fromItems(men, BonusType::HP_REGENERATION), 5);
	EXPECT_EQ(fromItems(dead, BonusType::HP_REGENERATION), 0);
	EXPECT_EQ(fromItems(men, BonusType::PRIMARY_SKILL), -1);
	EXPECT_EQ(fromItems(elf, BonusType::PRIMARY_SKILL), 0) << "shooters neither heal nor bleed";
}
