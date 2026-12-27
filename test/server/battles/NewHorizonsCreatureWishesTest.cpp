/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "NewHorizonsGenieSageFixture.h"

#include "../../../lib/CCreatureHandler.h"
#include "../../../lib/battle/CreatureWishes.h"
#include "../../../lib/spells/CSpellHandler.h"
#include "../../../lib/spells/NewHorizonsSpellAvailability.h"

class NewHorizonsCreatureWishesTest : public NewHorizonsGenieSageFixture
{
protected:
	using Keys = std::set<std::string>;

	Keys wishes(const CStack * subject)
	{
		Keys result;
		for(const auto spell : battle()->getAvailableRandomCreatureSpells(genie, subject))
			result.insert(spell.toSpell()->getJsonKey());
		return result;
	}

	const Keys blessings = {"core:bless", "new-horizons:holyArmor", "new-horizons:guardianSpirit",
		"new-horizons:divineRetribution", "new-horizons:vampirism", "new-horizons:sanctuary"};
};

TEST_F(NewHorizonsCreatureWishesTest, BlessingsAreCurrentSpellsThatSuitTheAlly)
{
	ASSERT_NO_FATAL_FAILURE(prepareGenie());
	EXPECT_EQ(wishes(ally), blessings);

	auto forShooter = blessings;
	forShooter.insert("new-horizons:focusMagic");
	EXPECT_EQ(wishes(addStack(BattleSide::ATTACKER, creatureByName("core:marksman"), BattleHex(2, 8), 10)), forShooter);
	EXPECT_TRUE(wishes(enemy).empty()) << "Only Master Genies curse";
}

TEST_F(NewHorizonsCreatureWishesTest, CursesAreCurrentSpells)
{
	ASSERT_NO_FATAL_FAILURE(prepareGenie(true));
	EXPECT_EQ(wishes(ally), blessings);
	// Forgetfulness suits every enemy: it suppresses special abilities as well as shooting.
	const Keys curses = {"core:curse", "core:slow", "core:misfortune", "core:sorrow", "core:forgetfulness"};
	EXPECT_EQ(wishes(enemy), curses);
	EXPECT_EQ(wishes(addStack(BattleSide::DEFENDER, creatureByName("core:marksman"), BattleHex(12, 8), 10)), curses);
}

TEST_F(NewHorizonsCreatureWishesTest, NoRetiredSpellIsInEitherPoolAtAnyLevel)
{
	ASSERT_NO_FATAL_FAILURE(prepareGenie());
	const auto & rules = battle()->getBattle()->getMagicRules();
	ASSERT_FALSE(newHorizonsMagic::spellIsCurrent(rules, SpellID::HASTE));
	for(const auto & spell : LIBRARY->spellh->objects)
		for(int level = 0; spell && level <= 3; ++level)
			for(const auto kind : {creatureWishes::Kind::BLESSING, creatureWishes::Kind::CURSE})
				if(creatureWishes::inPool(rules, *spell, kind, level))
					EXPECT_TRUE(newHorizonsMagic::spellIsCurrent(rules, spell->getId())) << spell->getJsonKey();
}

TEST_F(NewHorizonsCreatureWishesTest, EveryOrdinaryCreatureHasAWish)
{
	ASSERT_NO_FATAL_FAILURE(prepareGenie());
	for(const auto & creature : LIBRARY->creh->objects)
	{
		if(!creature || creature->special || creature->hasBonusOfType(BonusType::SIEGE_WEAPON)
			|| creature->hasBonusOfType(BonusType::LEVEL_SPELL_IMMUNITY))
			continue;
		auto * stack = addStack(BattleSide::ATTACKER, creature->getId(), BattleHex(4, 8), 1);
		EXPECT_FALSE(wishes(stack).empty()) << creature->getJsonKey();
		BattleUnitsChanged remove;
		remove.battleID = BattleID(0);
		remove.changedStacks.emplace_back(stack->unitId(), UnitChanges::EOperation::REMOVE);
		gameHandler->sendAndApply(remove);
	}
}

TEST_F(NewHorizonsCreatureWishesTest, EveryBlessingLeavesItsEffectOnTheAlly)
{
	ASSERT_NO_FATAL_FAILURE(prepareGenie());
	auto * shooter = addStack(BattleSide::ATTACKER, creatureByName("core:marksman"), BattleHex(2, 8), 10);
	const auto pool = battle()->getAvailableRandomCreatureSpells(genie, shooter);
	ASSERT_FALSE(pool.empty());
	for(const auto spell : pool)
	{
		SCOPED_TRACE(spell.toSpell()->getJsonKey());
		spells::BattleCast cast(battle(), genie, spells::Mode::CREATURE_ACTIVE, spell.toSpell());
		cast.setSpellLevel(2);
		cast.cast(gameHandler->spellEnv.get(), {spells::Destination(shooter)});
		EXPECT_FALSE(luckFamily(*shooter, spell)->empty());
	}
	EXPECT_TRUE(wishes(shooter).empty()) << "A wish never repeats an active effect";
}

TEST_F(NewHorizonsCreatureWishesTest, AcceptedWishAnnouncesACurrentSpell)
{
	ASSERT_NO_FATAL_FAILURE(prepareGenie(true));
	for(int uses = 3; uses > 0; --uses)
	{
		auto * target = uses == 2 ? enemy : ally;
		const auto pool = battle()->getAvailableRandomCreatureSpells(genie, target);
		ASSERT_TRUE(castGenie(target, SpellID::NONE));
		EXPECT_TRUE(vstd::contains(pool, server.casts.back().announcement.spellID));
		EXPECT_EQ(genie->casts.available(), uses - 1);
		if(uses > 1)
			activateGenie();
	}
}
