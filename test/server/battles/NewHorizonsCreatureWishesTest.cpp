/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "NewHorizonsGenieSageFixture.h"

#include "../../../lib/CCreatureHandler.h"
#include "../../../lib/battle/CUnitState.h"
#include "../../../lib/battle/CreatureWishes.h"
#include "../../../lib/battle/PossiblePlayerBattleAction.h"
#include "../../../lib/callback/GameRandomizer.h"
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

	void removeStack(const CStack * stack)
	{
		BattleUnitsChanged remove;
		remove.battleID = BattleID(0);
		remove.changedStacks.emplace_back(stack->unitId(), UnitChanges::EOperation::REMOVE);
		gameHandler->sendAndApply(remove);
	}

	bool castWishAtHex(const BattleHex & clickedHex)
	{
		return gameHandler->battles->makePlayerBattleAction(BattleID(0), PlayerColor(0),
			BattleAction::makeCreatureSpellcast(genie, {spells::Destination(clickedHex)}, SpellID::NONE));
	}

	/// Mirrors BattleActionsController plain-click selection on a target stack:
	/// default-click named creature spells take priority 1, RANDOM_GENIE_SPELL takes 2,
	/// melee attacks take 7/8, and explicit-only named spells take 100.
	PossiblePlayerBattleAction selectPlainClickAction(const CStack * caster, const CStack * target)
	{
		BattleClientInterfaceData data;
		for(const auto & bonus : *caster->getBonusesOfType(BonusType::SPELLCASTER))
			if(!bonus->parameters && bonus->subtype.as<SpellID>().hasValue())
				data.creatureSpellsToCast.push_back(bonus->subtype.as<SpellID>());

		auto actions = battle()->getClientActionsForStack(caster, data);
		const bool friendly = target->unitOwner() == caster->unitOwner();
		const auto priority = [&](const PossiblePlayerBattleAction & item) -> int
		{
			switch(item.get())
			{
			case PossiblePlayerBattleAction::AIMED_SPELL_CREATURE:
				if(creatureWishes::isDefaultClickCreatureSpell(*caster, item.spell()))
				{
					const auto * spell = item.spell().toSpell();
					if(!(spell->isPositive() && !friendly) && !(spell->isNegative() && friendly))
						return 1;
				}
				return 100;
			case PossiblePlayerBattleAction::RANDOM_GENIE_SPELL:
				return 2;
			case PossiblePlayerBattleAction::ATTACK:
				return 7;
			case PossiblePlayerBattleAction::WALK_AND_ATTACK:
				return 8;
			default:
				return 50;
			}
		};
		std::stable_sort(actions.begin(), actions.end(), [&](const auto & lhs, const auto & rhs)
		{
			return priority(lhs) < priority(rhs);
		});

		const BattleHex hex = target->getPosition();
		for(const auto & action : actions)
		{
			if(action.get() == PossiblePlayerBattleAction::AIMED_SPELL_CREATURE)
			{
				spells::BattleCast cast(battle(), caster, spells::Mode::CREATURE_ACTIVE, action.spell().toSpell());
				if(action.spell().toSpell()->battleMechanics(&cast)->canBeCastAt({spells::Destination(hex)}))
					return action;
			}
			else if(action.get() == PossiblePlayerBattleAction::RANDOM_GENIE_SPELL)
			{
				if(target != caster && target->alive() && !battle()->getAvailableRandomCreatureSpells(caster, target).empty())
					return action;
			}
			else if(action.get() == PossiblePlayerBattleAction::ATTACK
				|| action.get() == PossiblePlayerBattleAction::WALK_AND_ATTACK)
			{
				if(!friendly && target->alive())
					return action;
			}
		}
		return PossiblePlayerBattleAction::INVALID;
	}

	const Keys blessings = {"core:bless", "new-horizons:holyArmor", "new-horizons:guardianSpirit",
		"new-horizons:divineRetribution", "new-horizons:vampirism", "new-horizons:sanctuary"};
	const Keys curses = {"core:curse", "core:slow", "core:misfortune", "core:sorrow", "core:forgetfulness"};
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
		removeStack(stack);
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

TEST_F(NewHorizonsCreatureWishesTest, WheelOfFortuneAbilitiesDoNotHijackPlainClickWishes)
{
	ASSERT_NO_FATAL_FAILURE(prepareGenie(false, "core:iona"));
	ASSERT_TRUE(newHorizonsHeroes::isExplicitGenieLuckCast(*genie, bestow()));
	EXPECT_FALSE(creatureWishes::isDefaultClickCreatureSpell(*genie, bestow()));
	EXPECT_FALSE(creatureWishes::isDefaultClickCreatureSpell(*genie, turn()));
	EXPECT_TRUE(creatureWishes::isDefaultClickCreatureSpell(*ally, SpellID::RESURRECTION));

	EXPECT_EQ(selectPlainClickAction(genie, ally).get(), PossiblePlayerBattleAction::RANDOM_GENIE_SPELL);
	EXPECT_EQ(selectPlainClickAction(genie, enemy).get(), PossiblePlayerBattleAction::ATTACK);

	// Explicit Bestow Luck selection from the action bar remains functional.
	ASSERT_TRUE(castGenie(ally, bestow()));
	EXPECT_EQ(server.casts.back().announcement.spellID, bestow());

	TearDown();
	SetUp();
	ASSERT_NO_FATAL_FAILURE(prepareGenie(true, "core:iona"));
	ASSERT_TRUE(newHorizonsHeroes::isExplicitGenieLuckCast(*genie, bestow()));
	ASSERT_TRUE(newHorizonsHeroes::isExplicitGenieLuckCast(*genie, turn()));
	EXPECT_EQ(selectPlainClickAction(genie, ally).get(), PossiblePlayerBattleAction::RANDOM_GENIE_SPELL);
	EXPECT_EQ(selectPlainClickAction(genie, enemy).get(), PossiblePlayerBattleAction::RANDOM_GENIE_SPELL);

	// Once an enemy holds every curse in the pool, a plain click attacks rather than forcing Turn of Fate.
	for(const auto spell : battle()->getAvailableRandomCreatureSpells(genie, enemy))
	{
		spells::BattleCast cast(battle(), genie, spells::Mode::CREATURE_ACTIVE, spell.toSpell());
		cast.setSpellLevel(2);
		cast.cast(gameHandler->spellEnv.get(), {spells::Destination(enemy)});
	}
	ASSERT_TRUE(wishes(enemy).empty());
	EXPECT_EQ(selectPlainClickAction(genie, enemy).get(), PossiblePlayerBattleAction::ATTACK);

	// Explicit Turn of Fate selection from the action bar still works.
	ASSERT_TRUE(castGenie(enemy, turn()));
	EXPECT_EQ(server.casts.back().announcement.spellID, turn());
}

TEST_F(NewHorizonsCreatureWishesTest, PlainClickWishesProduceVarietyOfBuffsAndCursesOverManyDraws)
{
	ASSERT_NO_FATAL_FAILURE(prepareGenie(false, "core:iona"));
	gameHandler->randomizer->setSeed(20261231);
	Keys observedBlessings;
	for(int batch = 0; batch < 12; ++batch)
	{
		removeStack(genie);
		genie = addStack(BattleSide::ATTACKER, creatureByName("core:genie"), BattleHex(2, 2), 10);
		auto * subject = addStack(BattleSide::ATTACKER, creatureByName("core:pikeman"), BattleHex(5, 8), 20);
		for(int use = 0; use < 3; ++use)
		{
			activateGenie(false);
			ASSERT_EQ(selectPlainClickAction(genie, subject).get(), PossiblePlayerBattleAction::RANDOM_GENIE_SPELL);
			const auto before = server.casts.size();
			ASSERT_TRUE(castWishAtHex(subject->getPosition()));
			ASSERT_EQ(server.casts.size(), before + 1);
			const auto castSpell = server.casts.back().announcement.spellID;
			observedBlessings.insert(castSpell.toSpell()->getJsonKey());
			EXPECT_FALSE(luckFamily(*subject, castSpell)->empty()) << castSpell.toSpell()->getJsonKey();
		}
		removeStack(subject);
	}
	EXPECT_EQ(observedBlessings, blessings);

	TearDown();
	SetUp();
	ASSERT_NO_FATAL_FAILURE(prepareGenie(true, "core:iona"));
	gameHandler->randomizer->setSeed(20261231);
	Keys observedCurses;
	for(int batch = 0; batch < 10; ++batch)
	{
		removeStack(genie);
		genie = addStack(BattleSide::ATTACKER, creatureByName("core:masterGenie"), BattleHex(2, 2), 10);
		auto * subject = addStack(BattleSide::DEFENDER, creatureByName("core:pikeman"), BattleHex(10, 8), 20);
		for(int use = 0; use < 3; ++use)
		{
			activateGenie(false);
			ASSERT_EQ(selectPlainClickAction(genie, subject).get(), PossiblePlayerBattleAction::RANDOM_GENIE_SPELL);
			const auto before = server.casts.size();
			ASSERT_TRUE(castWishAtHex(subject->getPosition()));
			ASSERT_EQ(server.casts.size(), before + 1);
			const auto castSpell = server.casts.back().announcement.spellID;
			observedCurses.insert(castSpell.toSpell()->getJsonKey());
			EXPECT_FALSE(luckFamily(*subject, castSpell)->empty()) << castSpell.toSpell()->getJsonKey();
		}
		removeStack(subject);
	}
	EXPECT_EQ(observedCurses, curses);
}

TEST_F(NewHorizonsCreatureWishesTest, DoubleWideNagaAcceptsEveryWishIncludingVampirismOnBothHexes)
{
	ASSERT_NO_FATAL_FAILURE(prepareGenie(false, "core:iona"));
	auto * naga = addStack(BattleSide::ATTACKER, creatureByName("core:naga"), BattleHex(5, 8), 10);
	ASSERT_TRUE(naga->doubleWide());
	ASSERT_TRUE(naga->getPosition().isAvailable());
	ASSERT_TRUE(naga->occupiedHex().isAvailable());
	ASSERT_EQ(wishes(naga), blessings);

	// Exhaust all 6 blessings onto the same Naga by clicking alternating front and rear hexes,
	// reproducing the human client wire format that previously failed on Vampirism.
	Keys landed;
	for(int castIndex = 0; castIndex < 6; ++castIndex)
	{
		if(genie->casts.available() == 0)
		{
			removeStack(genie);
			genie = addStack(BattleSide::ATTACKER, creatureByName("core:genie"), BattleHex(2, 2), 10);
		}
		activateGenie(false);
		const BattleHex clickedHex = (castIndex % 2 == 0) ? naga->getPosition() : naga->occupiedHex();
		const auto before = server.casts.size();
		ASSERT_TRUE(castWishAtHex(clickedHex)) << "Refused Wish #" << castIndex << " on Naga hex " << clickedHex.toInt();
		ASSERT_EQ(server.casts.size(), before + 1);
		const auto spell = server.casts.back().announcement.spellID;
		landed.insert(spell.toSpell()->getJsonKey());
		EXPECT_FALSE(luckFamily(*naga, spell)->empty()) << spell.toSpell()->getJsonKey();
	}
	EXPECT_EQ(landed, blessings);
	EXPECT_TRUE(wishes(naga).empty());
}

TEST_F(NewHorizonsCreatureWishesTest, HexOnlyTargetingMatchesUnitTargetingForNativeUnitEffects)
{
	ASSERT_NO_FATAL_FAILURE(prepareGenie(true, "core:solmyr"));
	auto * friendlyNaga = addStack(BattleSide::ATTACKER, creatureByName("core:naga"), BattleHex(5, 8), 10);
	auto * hostileNaga = addStack(BattleSide::DEFENDER, creatureByName("core:naga"), BattleHex(10, 8), 10);

	for(const auto * key : {"new-horizons:vampirism", "new-horizons:doom"})
	{
		const SpellID id(SpellID::decode(key));
		ASSERT_TRUE(id.hasValue());
		const auto * subject = id.toSpell()->isNegative() ? hostileNaga : friendlyNaga;
		spells::BattleCast cast(battle(), genie, spells::Mode::CREATURE_ACTIVE, id.toSpell());
		cast.setSpellLevel(2);
		const auto mechanics = id.toSpell()->battleMechanics(&cast);
		EXPECT_TRUE(mechanics->canBeCastAt({spells::Destination(subject)})) << key;
		EXPECT_TRUE(mechanics->canBeCastAt({spells::Destination(subject->getPosition())})) << key << " front";
		EXPECT_TRUE(mechanics->canBeCastAt({spells::Destination(subject->occupiedHex())})) << key << " rear";
	}

	// Cabir Repair also uses a native UnitEffect and receives hex-only targeting from the battle UI.
	TearDown();
	SetUp();
	startAs("core:solmyr");
	attackerSideHero->clearSlots();
	defenderSideHero->clearSlots();
	ASSERT_TRUE(attackerSideHero->setCreature(SlotID(0), creatureByName("core:masterGremlin"), 10));
	ASSERT_TRUE(attackerSideHero->setCreature(SlotID(1), creatureByName("core:stoneGolem"), 5));
	ASSERT_TRUE(defenderSideHero->setCreature(SlotID(0), creatureByName("core:pikeman"), 10));
	startBattle();
	CStack * cabir = nullptr;
	CStack * golem = nullptr;
	for(auto * stack : battle()->battleGetAllStacks(false))
	{
		if(stack->unitSide() == BattleSide::ATTACKER && stack->unitSlot() == SlotID(0))
			cabir = battle()->getStack(stack->unitId());
		else if(stack->unitSide() == BattleSide::ATTACKER && stack->unitSlot() == SlotID(1))
			golem = battle()->getStack(stack->unitId());
	}
	ASSERT_NE(cabir, nullptr);
	ASSERT_NE(golem, nullptr);
	beginCombat();

	auto state = golem->acquireState();
	int64_t damage = 20;
	state->damage(damage, false);
	UnitChanges update(golem->unitId(), UnitChanges::EOperation::UPDATE);
	update.data = state->save();
	update.healthDelta = -20;
	BattleUnitsChanged changed;
	changed.battleID = BattleID(0);
	changed.changedStacks.push_back(std::move(update));
	gameHandler->sendAndApply(changed);

	BattleSetActiveStack active;
	active.battleID = BattleID(0);
	active.stack = cabir->unitId();
	active.reason = BattleUnitTurnReason::TURN_QUEUE;
	gameHandler->sendAndApply(active);

	const SpellID repair(SpellID::decode("new-horizons:cabirRepair"));
	const auto healthBefore = golem->getAvailableHealth();
	ASSERT_TRUE(gameHandler->battles->makePlayerBattleAction(BattleID(0), PlayerColor(0),
		BattleAction::makeCreatureSpellcast(cabir, {spells::Destination(golem->getPosition())}, repair)));
	EXPECT_GT(golem->getAvailableHealth(), healthBefore);
}
