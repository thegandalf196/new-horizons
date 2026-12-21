/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
// Cannibalism, a Basic ability of Handling of Hazardous Beasts (Gnolls and Gnoll Marauders): as
// their action the Gnolls devour the corpse of an organic stack in reach, regaining 30% of its
// Health (45% with Frenzied Appetite) up to their battle-start count. The corpse is consumed.
#include "StdInc.h"
#include "CastleSpecialtyFixture.h"
#include "../../../client/windows/BeastStatusPresentation.h"
#include "../../../lib/CStack.h"
#include "../../../lib/battle/BeastAbility.h"
#include "../../../lib/battle/CUnitState.h"
#include "../../../lib/battle/NewHorizonsBeasts.h"
#include "../../../lib/battle/resistance/DamageClassification.h"
#include "../../../lib/spells/CSpell.h"
#include "../../../lib/spells/ISpellMechanics.h"
#include "../../../lib/networkPacks/PacksForClientBattle.h"
#include "../../../server/CGameHandler.h"
#include "../../../server/battles/BattleProcessor.h"
#include "../../../server/battles/BattleResultProcessor.h"
#include "../../../server/queries/BattleQueries.h"
#include "../../../server/queries/QueriesProcessor.h"

namespace
{
const std::string BEASTS = "new-horizons:bulwarkOfTheMire";

SpellID devour()
{
	return SpellID(SpellID::decode(hazardousBeasts::DEVOUR_SPELL));
}

class NewHorizonsCannibalismTest : public CastleSpecialtyTest
{
protected:
	void arena(int rank)
	{
		ASSERT_NO_FATAL_FAILURE(specialist("core:wystan", 1, false));
		ASSERT_NO_FATAL_FAILURE(emptyField());
		attackerSideHero->setSecSkillLevel(SecondarySkill(SecondarySkill::decode(BEASTS)), rank, ChangeValueMode::ABSOLUTE);
	}

	/// Kills `creatures` whole creatures of a stack whose top creature is unhurt.
	void kill(CStack * victim, int creatures)
	{
		BattleStackAttacked hit;
		hit.attackerID = victim->unitId();
		hit.stackAttacked = victim->unitId();
		hit.damageAmount = static_cast<int64_t>(creatures) * victim->getMaxHealth();
		const battle::DamageContext context{battle::DamageClass::UNCLASSIFIED, battle::DamageOrigin::OTHER};
		CStack::prepareAttacked(hit, gameHandler->getRandomGenerator(), victim->acquireState(),
			battle::DamageKind::UNCLASSIFIED, false, false, battle::DamageProvenance::OTHER, nullptr, &context);
		StacksInjured injury;
		injury.battleID = battle()->getBattle()->getBattleID();
		injury.stacks.push_back(hit);
		gameHandler->sendAndApply(injury);
	}

	/// Devours `corpse` through the spell effect itself (the action's reach is tested elsewhere).
	void devourNow(const CStack * gnolls, const CStack * corpse)
	{
		spells::BattleCast cast(battle(), gnolls, spells::Mode::CREATURE_ACTIVE, devour().toSpell());
		cast.cast(gameHandler->spellEnv.get(), battle::Target{spells::Destination(corpse)});
	}

	CStack * troop(BattleSide side, SlotID slot)
	{
		for(auto * stack : battle()->getStacksIf([](const CStack *) { return true; }))
			if(stack->unitSide() == side && stack->unitSlot() == slot)
				return const_cast<CStack *>(stack);
		return nullptr;
	}

	bool eat(const CStack * gnolls, BattleHex from, const CStack * corpse)
	{
		return submit(BattleAction::makeWalkAndCast(gnolls, from, corpse, devour()));
	}

	/// Resurrection, Animate Dead and the other raising spells find their corpses through these
	/// queries; a consumed corpse is in neither.
	bool findable(const CStack * corpse) const
	{
		const auto dead = battle()->battleGetUnitsIf([](const battle::Unit * unit) { return unit->isDead(); });
		return std::find(dead.begin(), dead.end(), corpse) != dead.end()
			&& battle()->battleGetUnitByPos(corpse->getPosition(), false) == corpse;
	}

	bool logged(const std::string & text) const
	{
		return std::any_of(server.battleLogLines.begin(), server.battleLogLines.end(),
			[&text](const std::string & line) { return line.find(text) != std::string::npos; });
	}

	void becomeForm(CStack * stack, const std::string & creature)
	{
		auto state = stack->acquireState();
		state->beginBattleForm(creatureByName(creature), 2);
		BattleUnitsChanged change;
		change.battleID = battle()->getBattle()->getBattleID();
		change.changedStacks.emplace_back(stack->unitId(), UnitChanges::EOperation::UPDATE);
		change.changedStacks.back().data = state->save();
		gameHandler->sendAndApply(change);
	}
};
}

TEST_F(NewHorizonsCannibalismTest, TheGnollsDevourAnAdjacentFriendlyCorpseWhichCannotBeResurrectedAfterwards)
{
	ASSERT_NO_FATAL_FAILURE(arena(1));
	auto * gnolls = place(BattleSide::ATTACKER, "core:gnoll", BattleHex(5, 5), 30, 100);
	// A friendly corpse: the Gnolls eat their allies too, and the hero could resurrect it.
	auto * foes = place(BattleSide::ATTACKER, "core:pikeman", BattleHex(6, 5), 10, 80);
	auto * others = place(BattleSide::DEFENDER, "core:pikeman", BattleHex(14, 9), 10, 70);
	ASSERT_TRUE(gnolls && foes && others);
	ASSERT_TRUE(beastAbility::has(*gnolls, beastAbility::Ability::CANNIBALISM));
	ASSERT_NE(devour(), SpellID::NONE);
	ASSERT_NO_FATAL_FAILURE(beginCombat());
	ASSERT_NO_FATAL_FAILURE(kill(gnolls, 10));
	ASSERT_NO_FATAL_FAILURE(kill(foes, 10));
	ASSERT_TRUE(foes->isDead());
	EXPECT_TRUE(hazardousBeasts::devourable(*battle(), *foes));
	EXPECT_TRUE(findable(foes)) << "an ordinary corpse can be found for resurrection";

	// 30% of ten Pikemen's Health brings back five Gnolls.
	const int64_t health = 10 * static_cast<int64_t>(foes->getMaxHealth()) * 300 / 1000;
	const auto gain = hazardousBeasts::devourGain(*gnolls, *foes);
	EXPECT_EQ(gain.health, health);
	EXPECT_EQ(gain.returned, health / gnolls->getMaxHealth());
	EXPECT_EQ(beastStatusPresentation::devourText(*gnolls, *foes),
		"Devour Pikemen: restores " + std::to_string(health) + " Health, " + std::to_string(gain.returned) + " Gnolls return");

	{
		// The battlefield cursor aims at the corpse's hex, not at the unit.
		const auto * spell = devour().toSpell();
		spells::BattleCast cast(battle(), gnolls, spells::Mode::CREATURE_ACTIVE, spell);
		EXPECT_TRUE(spell->battleMechanics(&cast)->canBeCastAt({battle::Destination(foes->getPosition())}));
	}
	ASSERT_TRUE(eat(gnolls, gnolls->getPosition(), foes));
	EXPECT_EQ(gnolls->getCount(), 20 + gain.returned);
	EXPECT_TRUE(foes->isGhost()) << "the corpse is consumed";
	EXPECT_FALSE(hazardousBeasts::devourable(*battle(), *foes));
	EXPECT_FALSE(findable(foes)) << "nor can it be found to resurrect or raise";
	EXPECT_TRUE(logged("Cannibalism: "));
	EXPECT_FALSE(logged("casts")) << "Devour is a silent cast: only the Cannibalism line is logged";
}

TEST_F(NewHorizonsCannibalismTest, TheGnollsWalkToACorpseInReachButNotToOneBeyondIt)
{
	ASSERT_NO_FATAL_FAILURE(arena(1));
	auto * gnolls = place(BattleSide::ATTACKER, "core:gnoll", BattleHex(3, 5), 30, 100);
	auto * near = place(BattleSide::DEFENDER, "core:pikeman", BattleHex(6, 5), 10, 80);
	auto * far = place(BattleSide::DEFENDER, "core:pikeman", BattleHex(15, 9), 10, 70);
	auto * living = place(BattleSide::DEFENDER, "core:pikeman", BattleHex(15, 1), 10, 60);
	ASSERT_TRUE(gnolls && near && far && living);
	ASSERT_NO_FATAL_FAILURE(beginCombat());
	ASSERT_NO_FATAL_FAILURE(kill(gnolls, 10));
	ASSERT_NO_FATAL_FAILURE(kill(near, 10));
	ASSERT_NO_FATAL_FAILURE(kill(far, 10));
	EXPECT_FALSE(eat(gnolls, BattleHex(14, 9), far)) << "too far to walk";
	EXPECT_FALSE(far->isGhost());
	EXPECT_FALSE(eat(gnolls, gnolls->getPosition(), living)) << "only corpses are devoured";
	ASSERT_TRUE(eat(gnolls, BattleHex(5, 5), near));
	EXPECT_EQ(gnolls->getPosition(), BattleHex(5, 5));
	EXPECT_TRUE(near->isGhost());
	EXPECT_GT(gnolls->getCount(), 20);
}

TEST_F(NewHorizonsCannibalismTest, TheCorpseThatCanBeEatenIsChosenWhenAnotherLiesOnTheSameHex)
{
	// Several stacks can die on one hex. The request used to be answered for the first stack found
	// there, here the bones nobody can eat, and the Gnolls lost their action.
	ASSERT_NO_FATAL_FAILURE(arena(1));
	auto * gnolls = place(BattleSide::ATTACKER, "core:gnoll", BattleHex(5, 5), 30, 100);
	auto * bones = place(BattleSide::DEFENDER, "core:skeleton", BattleHex(6, 5), 10, 80);
	auto * meat = place(BattleSide::DEFENDER, "core:pikeman", BattleHex(8, 5), 10, 70);
	auto * living = place(BattleSide::DEFENDER, "core:pikeman", BattleHex(15, 1), 10, 60);
	ASSERT_TRUE(gnolls && bones && meat && living);
	ASSERT_NO_FATAL_FAILURE(beginCombat());
	ASSERT_NO_FATAL_FAILURE(kill(gnolls, 10));
	ASSERT_NO_FATAL_FAILURE(kill(bones, 10));
	ASSERT_NO_FATAL_FAILURE(kill(meat, 10));
	meat->setPosition(bones->getPosition());
	ASSERT_EQ(battle()->battleGetStackByPos(bones->getPosition(), false), bones) << "the bones are found first on the shared hex";
	ASSERT_FALSE(hazardousBeasts::devourable(*battle(), *bones));
	ASSERT_TRUE(hazardousBeasts::devourable(*battle(), *meat));

	ASSERT_TRUE(eat(gnolls, gnolls->getPosition(), meat)) << "the request names the Pikemen";
	EXPECT_TRUE(meat->isGhost());
	EXPECT_FALSE(bones->isGhost());
}

TEST_F(NewHorizonsCannibalismTest, NeverAboveTheStartingNumberAndNotAtFullStrengthOrOnTheUndead)
{
	ASSERT_NO_FATAL_FAILURE(arena(1));
	auto * gnolls = place(BattleSide::ATTACKER, "core:gnoll", BattleHex(5, 5), 4, 100);
	auto * ogres = place(BattleSide::DEFENDER, "core:ogre", BattleHex(6, 5), 20, 80);
	auto * skeletons = place(BattleSide::DEFENDER, "core:skeleton", BattleHex(5, 6), 20, 70);
	auto * pikemen = place(BattleSide::DEFENDER, "core:pikeman", BattleHex(4, 4), 10, 60);
	ASSERT_TRUE(gnolls && ogres && skeletons && pikemen);
	ASSERT_NO_FATAL_FAILURE(beginCombat());
	ASSERT_NO_FATAL_FAILURE(kill(ogres, 20));
	ASSERT_NO_FATAL_FAILURE(kill(skeletons, 20));
	ASSERT_NO_FATAL_FAILURE(kill(pikemen, 10));
	EXPECT_EQ(hazardousBeasts::hunger(*gnolls), 0);
	EXPECT_EQ(hazardousBeasts::devourGain(*gnolls, *ogres).health, 0) << "nothing to regain at full strength";
	EXPECT_FALSE(eat(gnolls, gnolls->getPosition(), ogres));

	ASSERT_NO_FATAL_FAILURE(kill(gnolls, 2));
	EXPECT_FALSE(hazardousBeasts::devourable(*battle(), *skeletons)) << "the undead are not organic";
	EXPECT_FALSE(eat(gnolls, gnolls->getPosition(), skeletons));
	EXPECT_FALSE(skeletons->isGhost());
	ASSERT_GT(hazardousBeasts::devourHealth(*gnolls, *ogres), 2 * gnolls->getMaxHealth());
	ASSERT_TRUE(eat(gnolls, gnolls->getPosition(), ogres));
	EXPECT_EQ(gnolls->getCount(), 4) << "no more Gnolls than the battle began with";
	EXPECT_EQ(gnolls->getAvailableHealth(), 4 * gnolls->getMaxHealth());
}

TEST_F(NewHorizonsCannibalismTest, CannibalismNeedsTheSkillAndFrenziedAppetiteEatsHalfAgainAsMuch)
{
	ASSERT_NO_FATAL_FAILURE(arena(0));
	auto * gnolls = place(BattleSide::ATTACKER, "core:gnoll", BattleHex(5, 5), 30, 100);
	auto * foes = place(BattleSide::DEFENDER, "core:pikeman", BattleHex(6, 5), 10, 80);
	ASSERT_TRUE(gnolls && foes);
	EXPECT_FALSE(beastAbility::has(*gnolls, beastAbility::Ability::CANNIBALISM));
	EXPECT_FALSE(gnolls->hasBonusOfType(BonusType::ADJACENT_SPELLCASTER)) << "no action without the Skill";
	EXPECT_EQ(hazardousBeasts::devourHealth(*gnolls, *foes), 0);
	ASSERT_NO_FATAL_FAILURE(selectPerk(attackerSideHero, BEASTS, BEASTS + ".healthySpecimens", MasteryLevel::BASIC));
	EXPECT_TRUE(gnolls->hasBonusOfType(BonusType::ADJACENT_SPELLCASTER));
	EXPECT_EQ(hazardousBeasts::devourHealth(*gnolls, *foes), 10 * static_cast<int64_t>(foes->getMaxHealth()) * 300 / 1000);
	ASSERT_NO_FATAL_FAILURE(selectPerk(attackerSideHero, BEASTS, BEASTS + ".frenziedAppetite", MasteryLevel::ADVANCED));
	EXPECT_EQ(beastAbility::potency(*gnolls, beastAbility::Ability::CANNIBALISM), 150);
	EXPECT_EQ(hazardousBeasts::devourHealth(*gnolls, *foes), 10 * static_cast<int64_t>(foes->getMaxHealth()) * 450 / 1000);
}

TEST_F(NewHorizonsCannibalismTest, PolymorphedGnollsKeepTheActionOnlyInAGnollForm)
{
	ASSERT_NO_FATAL_FAILURE(arena(1));
	auto * gnolls = place(BattleSide::ATTACKER, "core:gnoll", BattleHex(5, 5), 30, 100);
	auto * foes = place(BattleSide::DEFENDER, "core:pikeman", BattleHex(6, 5), 10, 80);
	auto * more = place(BattleSide::DEFENDER, "core:pikeman", BattleHex(5, 6), 10, 70);
	ASSERT_TRUE(gnolls && foes && more);
	ASSERT_NO_FATAL_FAILURE(beginCombat());
	ASSERT_NO_FATAL_FAILURE(kill(gnolls, 10));
	ASSERT_NO_FATAL_FAILURE(kill(foes, 10));
	ASSERT_NO_FATAL_FAILURE(kill(more, 10));

	ASSERT_NO_FATAL_FAILURE(becomeForm(gnolls, "core:pikeman"));
	ASSERT_FALSE(beastAbility::has(*gnolls, beastAbility::Ability::CANNIBALISM));
	EXPECT_NO_THROW(EXPECT_FALSE(eat(gnolls, gnolls->getPosition(), foes))) << "a Pikeman form cannot devour";
	EXPECT_FALSE(foes->isGhost());

	ASSERT_NO_FATAL_FAILURE(becomeForm(gnolls, "core:gnollMarauder"));
	ASSERT_TRUE(beastAbility::has(*gnolls, beastAbility::Ability::CANNIBALISM));
	const auto before = gnolls->getAvailableHealth();
	EXPECT_NO_THROW(EXPECT_TRUE(eat(gnolls, gnolls->getPosition(), more)));
	EXPECT_TRUE(more->isGhost());
	EXPECT_GE(gnolls->getAvailableHealth(), before);
}

TEST_F(NewHorizonsCannibalismTest, EatenEnemiesStillCountAsCasualtiesButNotForNecromancy)
{
	ASSERT_NO_FATAL_FAILURE(arena(1));
	auto * gnolls = place(BattleSide::ATTACKER, "core:gnoll", BattleHex(5, 5), 30, 100);
	auto * eaten = place(BattleSide::DEFENDER, "core:pikeman", BattleHex(6, 5), 10, 80);
	auto * left = place(BattleSide::DEFENDER, "core:pikeman", BattleHex(14, 9), 6, 70);
	ASSERT_TRUE(gnolls && eaten && left);
	ASSERT_NO_FATAL_FAILURE(beginCombat());
	ASSERT_NO_FATAL_FAILURE(kill(gnolls, 10));
	ASSERT_NO_FATAL_FAILURE(kill(eaten, 10));
	ASSERT_NO_FATAL_FAILURE(kill(left, 6));
	ASSERT_NO_FATAL_FAILURE(devourNow(gnolls, eaten));
	ASSERT_TRUE(eaten->isGhost());
	EXPECT_EQ(eaten->getUnusableRemains(), 10) << "all its dead at the moment it was eaten";

	auto query = std::make_shared<CBattleQuery>(gameHandler.get(), battle());
	gameHandler->queries->addQuery(query);
	gameHandler->battles->cheatBattleVictory(PlayerColor(0));
	ASSERT_TRUE(query->result.has_value());
	const auto & result = *query->result;
	const auto pikeman = CreatureID(CreatureID::decode("core:pikeman"));
	// The field may hold other Pikemen of the defending army; the eaten ten are the difference.
	const int32_t fallen = result.casualties[BattleSide::DEFENDER].at(pikeman);
	EXPECT_GE(fallen, 16) << "the eaten are still casualties";
	ASSERT_TRUE(result.necromancyEligibilityCaptured);
	const auto & eligible = result.necromancyEligibleCasualties[BattleSide::DEFENDER];
	EXPECT_EQ(fallen - (eligible.contains(pikeman) ? eligible.at(pikeman) : 0), 10) << "only the uneaten can be raised";
}

TEST_F(NewHorizonsCannibalismTest, SurvivalOfTheFittestStillRestoresTheFortressDeadTheGnollsAte)
{
	ASSERT_NO_FATAL_FAILURE(specialist("core:wystan", 1, false));
	attackerSideHero->setSecSkillLevel(SecondarySkill(SecondarySkill::decode(BEASTS)), 3, ChangeValueMode::ABSOLUTE);
	attackerSideHero->addNewBonus(std::make_shared<Bonus>(BonusDuration::PERMANENT, BonusType::BEAST_ABILITY,
		BonusSource::SECONDARY_SKILL, 100, BonusSourceID(),
		beastAbility::subtypeFor(beastAbility::Ability::SURVIVAL_OF_THE_FITTEST)));
	attackerSideHero->clearSlots();
	ASSERT_TRUE(attackerSideHero->setCreature(SlotID(0), creatureByName("core:gnoll"), 30));
	ASSERT_TRUE(attackerSideHero->setCreature(SlotID(1), creatureByName("core:lizardman"), 10));
	ASSERT_NO_FATAL_FAILURE(startBattle());
	auto * gnolls = troop(BattleSide::ATTACKER, SlotID(0));
	auto * lizards = troop(BattleSide::ATTACKER, SlotID(1));
	ASSERT_TRUE(gnolls && lizards);
	ASSERT_NO_FATAL_FAILURE(kill(gnolls, 10));
	ASSERT_NO_FATAL_FAILURE(kill(lizards, 10));
	ASSERT_NO_FATAL_FAILURE(devourNow(gnolls, lizards));
	ASSERT_TRUE(lizards->isGhost());
	CasualtiesAfterBattle victory(*battle(), BattleSide::ATTACKER, true);
	int restored = -1;
	for(const auto & [location, amount] : victory.newStackCounts)
		if(location.slot == SlotID(1))
			restored = amount;
	EXPECT_EQ(restored, 2) << "a fifth of the ten eaten Lizardmen still return";
}
