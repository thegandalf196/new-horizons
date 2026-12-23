/*
 * SpellTargetIdentityTest.cpp, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#include "StdInc.h"
#include "HeroCommandFixture.h"
#include "../../mock/mock_battle_Unit.h"
#include "../../../lib/spells/BattleSpellMechanics.h"
#include "../../../lib/spells/CSpell.h"

class SpellTargetIdentityTest : public HeroCommandFixture
{
protected:
	void prepareSpell()
	{
		ASSERT_NO_FATAL_FAILURE(prepareCommands(true));
		attackerSideHero->addSpellToSpellbook(SpellID::RESURRECTION);
		setTestSpellPointTotal(attackerSideHero, 1000);
	}

	void prepareCorpseTargets(CStack * & first, CStack * & selected)
	{
		// addStack uses a summoned slot even for a non-summoned UnitInfo.
		// Current Resurrection only admits real, permanent battle casualties.
		ASSERT_NO_FATAL_FAILURE(startGame());
		attackerSideHero->clearSlots();
		ASSERT_TRUE(attackerSideHero->setCreature(SlotID(0), creatureByName("core:archangel"), 1));
		for(int slot : {1, 2})
			ASSERT_TRUE(attackerSideHero->setCreature(SlotID(slot), creatureByName("core:pikeman"), 1));
		giveArtifact(attackerSideHero, ArtifactID::SPELLBOOK, ArtifactPosition::SPELLBOOK);
		attackerSideHero->addSpellToSpellbook(SpellID::RESURRECTION);
		setTestSpellPointTotal(attackerSideHero, 1000);
		ASSERT_NO_FATAL_FAILURE(startBattle());
		ASSERT_NO_FATAL_FAILURE(beginCombat());
		ASSERT_NE(battle()->battleActiveUnit(), nullptr);
		ASSERT_EQ(battle()->battleActiveUnit()->unitSide(), BattleSide::ATTACKER);
		for(const auto & unit : battle()->stacks)
			if(unit->unitSide() == BattleSide::ATTACKER)
			{
				if(unit->unitSlot() == SlotID(1)) first = unit.get();
				if(unit->unitSlot() == SlotID(2)) selected = unit.get();
			}
		ASSERT_NE(first, nullptr);
		ASSERT_NE(selected, nullptr);
		ASSERT_FALSE(first->isSummoned());
		ASSERT_FALSE(selected->isSummoned());
		first->setPosition(BattleHex(8, 5));
		ASSERT_NO_FATAL_FAILURE(kill(first));
		selected->setPosition(first->getPosition());
		ASSERT_EQ(selected->getPosition(), first->getPosition());
	}

	void kill(CStack * unit)
	{
		auto state = unit->acquireState();
		auto damage = unit->getAvailableHealth();
		state->damage(damage);
		BattleUnitsChanged change;
		change.battleID = BattleID(0);
		change.changedStacks.emplace_back(unit->unitId(), UnitChanges::EOperation::UPDATE);
		change.changedStacks.back().data = state->save();
		change.changedStacks.back().healthDelta = -damage;
		gameHandler->sendAndApply(change);
		ASSERT_FALSE(unit->alive());
		ASSERT_FALSE(unit->isGhost());
	}

	BattleAction resurrect(const CStack * unit)
	{
		BattleAction action;
		action.actionType = EActionType::HERO_SPELL;
		action.side = BattleSide::ATTACKER;
		action.spell = SpellID::RESURRECTION;
		action.aimToUnit(unit);
		return action;
	}
};

TEST_F(SpellTargetIdentityTest, CanonicalCreatureIdentityDoesNotChangeHexOnlyOrAreaTargets)
{
	ASSERT_NO_FATAL_FAILURE(prepareSpell());
	const auto * unit = addStack(BattleSide::ATTACKER, creatureByName("core:pikeman"), BattleHex(8, 5), 1);
	const auto * spell = SpellID(SpellID::RESURRECTION).toSpell();
	spells::BattleCast cast(battle(), attackerSideHero, spells::Mode::HERO, spell);
	const auto mechanics = spell->battleMechanics(&cast);
	const auto explicitTarget = mechanics->canonicalizeTarget({spells::Destination(unit)});
	ASSERT_EQ(explicitTarget.size(), 1u);
	EXPECT_EQ(explicitTarget.front().unitValue, unit);
	EXPECT_EQ(explicitTarget.front().hexValue, unit->getPosition());
	const auto hexOnly = mechanics->canonicalizeTarget({spells::Destination(unit->getPosition())});
	ASSERT_EQ(hexOnly.size(), 1u);
	EXPECT_EQ(hexOnly.front().unitValue, nullptr);

	const auto * areaSpell = SpellID(SpellID::FIREBALL).toSpell();
	spells::BattleCast area(battle(), attackerSideHero, spells::Mode::HERO, areaSpell);
	const auto areaTarget = areaSpell->battleMechanics(&area)->canonicalizeTarget({spells::Destination(unit)});
	ASSERT_GT(areaTarget.size(), 1u);
	for(const auto & destination : areaTarget)
		EXPECT_EQ(destination.unitValue, nullptr);
}

TEST_F(SpellTargetIdentityTest, ResurrectionRevivesTheSelectedSecondCorpseNotTheFirstOnItsHex)
{
	CStack * first = nullptr;
	CStack * selected = nullptr;
	ASSERT_NO_FATAL_FAILURE(prepareCorpseTargets(first, selected));
	ASSERT_NO_FATAL_FAILURE(kill(selected));
	const auto * spell = SpellID(SpellID::RESURRECTION).toSpell();
	spells::BattleCast cast(battle(), attackerSideHero, spells::Mode::HERO, spell);
	ASSERT_TRUE(spell->battleMechanics(&cast)->canBeCastAt({spells::Destination(selected)}));
	const auto cost = attackerSideHero->getSpellCost(spell);
	ASSERT_TRUE(gameHandler->battles->makePlayerBattleAction(BattleID(0), PlayerColor(0), resurrect(selected)));
	EXPECT_TRUE(selected->alive());
	EXPECT_FALSE(first->alive());
	EXPECT_EQ(attackerSideHero->getManaAvailable(), 1000 - cost);
	EXPECT_EQ(battle()->battleCastSpells(BattleSide::ATTACKER), 1);
}

TEST_F(SpellTargetIdentityTest, RejectedExplicitGhostNeverFallsBackToAnotherCorpse)
{
	CStack * corpse = nullptr;
	CStack * selected = nullptr;
	ASSERT_NO_FATAL_FAILURE(prepareCorpseTargets(corpse, selected));
	BattleUnitsChanged remove;
	remove.battleID = BattleID(0);
	remove.changedStacks.emplace_back(selected->unitId(), UnitChanges::EOperation::REMOVE);
	gameHandler->sendAndApply(remove);
	ASSERT_TRUE(selected->isGhost());
	ASSERT_EQ(selected->getPosition(), corpse->getPosition());
	const auto * spell = SpellID(SpellID::RESURRECTION).toSpell();
	spells::BattleCast cast(battle(), attackerSideHero, spells::Mode::HERO, spell);
	const auto mechanics = spell->battleMechanics(&cast);
	ASSERT_TRUE(mechanics->canBeCastAt({spells::Destination(corpse)}));
	::testing::NiceMock<UnitMock> missing;
	auto missingId = selected->unitId() + 1;
	while(battle()->battleGetUnitByID(missingId))
		++missingId;
	ASSERT_EQ(battle()->battleGetUnitByID(missingId), nullptr);
	ON_CALL(missing, unitId()).WillByDefault(::testing::Return(missingId));
	ON_CALL(missing, getPosition()).WillByDefault(::testing::Return(corpse->getPosition()));
	const spells::Target missingAim{spells::Destination(&missing)};
	const auto unresolved = mechanics->canonicalizeTarget(missingAim);
	ASSERT_EQ(unresolved.size(), 1u);
	EXPECT_EQ(unresolved.front().unitValue, nullptr);
	EXPECT_EQ(unresolved.front().hexValue, BattleHex::INVALID);
	EXPECT_FALSE(mechanics->canBeCastAt(missingAim));
	EXPECT_FALSE(mechanics->canBeCastAt({spells::Destination(selected)}));
	EXPECT_FALSE(gameHandler->battles->makePlayerBattleAction(BattleID(0), PlayerColor(0), resurrect(selected)));
	EXPECT_FALSE(corpse->alive());
	EXPECT_TRUE(selected->isGhost());
	EXPECT_EQ(attackerSideHero->getManaAvailable(), 1000);
	EXPECT_EQ(battle()->battleCastSpells(BattleSide::ATTACKER), 0);
}
