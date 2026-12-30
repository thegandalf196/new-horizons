/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
// Parasitism, a Basic ability of Handling of Hazardous Beasts (Serpent Flies and Dragon Flies):
// a damaging melee hit infests an organic enemy for the battle; Cure removes it; each fly stack
// counts once, at most three. Infested dead feed a pool, 10% of their Health per infesting stack,
// that hatches whole flies into their side's brood at the next activation. Leeching Parasites:
// the infested bleed 1 Health per infesting fly at their activation, at most 10% of their Health.
#include "StdInc.h"
#include "CastleSpecialtyFixture.h"
#include "../../../lib/CStack.h"
#include "../../../lib/battle/BattleAttackInfo.h"
#include "../../../lib/battle/BeastAbility.h"
#include "../../../lib/battle/NewHorizonsBeasts.h"
#include "../../../lib/battle/UnitShieldState.h"
#include "../../../lib/battle/resistance/DamageClassification.h"
#include "../../../lib/networkPacks/SetStackEffect.h"
#include "../../../lib/spells/CurePhysicalAffliction.h"
#include "../../../server/battles/BattleActivationEffects.h"
#include "../../../client/windows/BeastStatusPresentation.h"

namespace newHorizonsParasitismTest
{

namespace
{
const std::string BEASTS = "new-horizons:bulwarkOfTheMire";

class NewHorizonsParasitismTest : public CastleSpecialtyTest
{
protected:
	void arena(int rank)
	{
		ASSERT_NO_FATAL_FAILURE(specialist("core:wystan", 1, false));
		ASSERT_NO_FATAL_FAILURE(emptyField());
		attackerSideHero->setSecSkillLevel(SecondarySkill(SecondarySkill::decode(BEASTS)), rank, ChangeValueMode::ABSOLUTE);
	}

	void activate(const CStack * unit)
	{
		battleActivationEffects::apply(gameHandler.get(), *battle(), unit, BattleUnitTurnReason::TURN_QUEUE);
	}

	/// Lands what a damaging melee hit of `flies` on `target` would leave, as the server sends it.
	void infest(const CStack * flies, const CStack * target)
	{
		BattleAttackInfo attack(flies, target, 0, false);
		const auto plan = hazardousBeasts::infestation(attack, 10);
		if(plan.add.empty())
			return;
		SetStackEffect sent;
		sent.battleID = battle()->getBattle()->getBattleID();
		if(!plan.remove.empty())
			sent.toRemove.push_back({plan.target, plan.remove});
		sent.toAdd.push_back({plan.target, plan.add});
		gameHandler->sendAndApply(sent);
	}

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

	bool logged(const std::string & text) const
	{
		return std::any_of(server.battleLogLines.begin(), server.battleLogLines.end(),
			[&text](const std::string & line) { return line.find(text) != std::string::npos; });
	}

	const battle::Unit * brood(BattleSide side) const
	{
		for(const auto * unit : battle()->battleGetAllUnits(false))
			if(const auto key = hazardousBeasts::broodKey(*unit, beastAbility::Ability::PARASITISM_BROOD);
				key && *key == static_cast<uint32_t>(side) && unit->alive())
				return unit;
		return nullptr;
	}
};
}

TEST_F(NewHorizonsParasitismTest, AMeleeHitOfTheFliesInfestsAnOrganicEnemy)
{
	ASSERT_NO_FATAL_FAILURE(arena(1));
	auto * flies = place(BattleSide::ATTACKER, "core:fireDragonFly", BattleHex(3, 5), 12, 100);
	auto * enemy = place(BattleSide::DEFENDER, "core:pikeman", BattleHex(8, 5), 100, 10);
	ASSERT_TRUE(flies && enemy);
	ASSERT_TRUE(beastAbility::has(*flies, beastAbility::Ability::PARASITISM));
	ASSERT_NO_FATAL_FAILURE(beginCombat());
	ASSERT_TRUE(submit(BattleAction::makeMeleeAttack(flies, enemy, BattleHex(7, 5))));
	ASSERT_EQ(hazardousBeasts::infestingStacks(*enemy), 1);
	EXPECT_EQ(hazardousBeasts::broodType(*enemy), flies->creatureId());
	EXPECT_EQ(hazardousBeasts::leechingDamage(*enemy), 0) << "no bleeding without Leeching Parasites";
	ASSERT_NO_FATAL_FAILURE(infest(flies, enemy));
	EXPECT_EQ(hazardousBeasts::infestingStacks(*enemy), 1) << "each fly stack counts once";
}

TEST_F(NewHorizonsParasitismTest, AtMostThreeStacksInfestAndNeitherTheUndeadNorTheBroodTakePart)
{
	ASSERT_NO_FATAL_FAILURE(arena(1));
	std::vector<CStack *> swarms;
	for(int row : {1, 3, 5, 7})
		swarms.push_back(place(BattleSide::ATTACKER, "core:serpentFly", BattleHex(3, row), 10, 100));
	auto * enemy = place(BattleSide::DEFENDER, "core:pikeman", BattleHex(8, 5), 100, 10);
	auto * skeletons = place(BattleSide::DEFENDER, "core:skeleton", BattleHex(8, 9), 100, 10);
	ASSERT_TRUE(enemy && skeletons && std::ranges::all_of(swarms, [](const CStack * s) { return s != nullptr; }));
	ASSERT_NO_FATAL_FAILURE(beginCombat());
	for(const auto * swarm : swarms)
		ASSERT_NO_FATAL_FAILURE(infest(swarm, enemy));
	EXPECT_EQ(hazardousBeasts::infestingStacks(*enemy), 3);
	ASSERT_NO_FATAL_FAILURE(infest(swarms.front(), skeletons));
	EXPECT_EQ(hazardousBeasts::infestingStacks(*skeletons), 0) << "the undead are not organic";

	// Cure takes the parasites away.
	const auto kinds = spells::curePhysical::eligibleKinds(battle()->getBattle()->getMagicRules(), enemy);
	ASSERT_NE(std::ranges::find(kinds, std::string("parasites")), kinds.end());
	spells::curePhysical::applyRemoval(*gameHandler->spellcastEnvironment(), *battle(), *enemy, "parasites");
	EXPECT_EQ(hazardousBeasts::infestingStacks(*enemy), 0);
}

TEST_F(NewHorizonsParasitismTest, InfestedDeadHatchFliesIntoOneBroodAtTheNextActivation)
{
	ASSERT_NO_FATAL_FAILURE(arena(1));
	auto * serpents = place(BattleSide::ATTACKER, "core:serpentFly", BattleHex(3, 3), 10, 100);
	auto * dragons = place(BattleSide::ATTACKER, "core:fireDragonFly", BattleHex(3, 7), 10, 90);
	auto * ogres = place(BattleSide::DEFENDER, "core:ogre", BattleHex(10, 5), 100, 10);
	ASSERT_TRUE(serpents && dragons && ogres);
	ASSERT_NO_FATAL_FAILURE(beginCombat());
	ASSERT_NO_FATAL_FAILURE(infest(serpents, ogres));
	ASSERT_NO_FATAL_FAILURE(infest(dragons, ogres));
	ASSERT_EQ(hazardousBeasts::infestingStacks(*ogres), 2);
	const int64_t ogreHealth = ogres->getMaxHealth();
	ASSERT_NO_FATAL_FAILURE(kill(ogres, 10));
	EXPECT_EQ(hazardousBeasts::parasitePool(*ogres), 10 * ogreHealth * 300 * 2) << "30% per infesting stack";
	EXPECT_EQ(brood(BattleSide::ATTACKER), nullptr) << "nothing hatches before the next activation";

	ASSERT_NO_FATAL_FAILURE(activate(serpents));
	const auto * hatched = brood(BattleSide::ATTACKER);
	ASSERT_NE(hatched, nullptr);
	EXPECT_EQ(hatched->creatureId(), dragons->creatureId()) << "the best infesting type";
	const int64_t flyHealth = dragons->creatureId().toCreature()->getMaxHealth();
	EXPECT_EQ(hatched->getCount(), 10 * ogreHealth * 2 * 3 / 10 / flyHealth);
	EXPECT_TRUE(hatched->acquireState()->summoned);
	EXPECT_EQ(hazardousBeasts::parasitePool(*ogres), 0);
	BattleAttackInfo broodHit(hatched, ogres, 0, false);
	EXPECT_TRUE(hazardousBeasts::infestation(broodHit, 10).add.empty()) << "brood flies do not infest";

	const auto first = hatched->getCount();
	ASSERT_NO_FATAL_FAILURE(kill(ogres, 10));
	ASSERT_NO_FATAL_FAILURE(activate(serpents));
	EXPECT_EQ(brood(BattleSide::ATTACKER), hatched) << "one brood stack per side";
	EXPECT_EQ(hatched->getCount(), 2 * first);
}

TEST_F(NewHorizonsParasitismTest, ABerserkStackChoosesItsAttackAfterTheFliesHatched)
{
	ASSERT_NO_FATAL_FAILURE(arena(1));
	auto * flies = place(BattleSide::ATTACKER, "core:fireDragonFly", BattleHex(1, 9), 10, 100);
	auto * ogres = place(BattleSide::DEFENDER, "core:ogre", BattleHex(10, 5), 100, 10);
	auto * berserker = place(BattleSide::DEFENDER, "core:pikeman", BattleHex(10, 3), 100, 90);
	ASSERT_TRUE(flies && ogres && berserker);
	berserker->addNewBonus(std::make_shared<Bonus>(BonusDuration::UNTIL_OWN_ATTACK, BonusType::ATTACKS_NEAREST_CREATURE,
		BonusSource::SPELL_EFFECT, 0, BonusSourceID(SpellID(SpellID::BERSERK))));
	ASSERT_NO_FATAL_FAILURE(beginCombat());
	ASSERT_EQ(battle()->battleActiveUnit(), flies);
	ASSERT_NO_FATAL_FAILURE(infest(flies, ogres));
	ASSERT_NO_FATAL_FAILURE(kill(ogres, 10));
	const auto before = battle()->getBerserkForcedActions(berserker);
	ASSERT_EQ(before.size(), 1u);
	ASSERT_EQ(before.front().target, ogres);

	// The berserk stack is next. Its activation hatches the flies on the very hex it would have attacked from.
	server.attacks.clear();
	ASSERT_TRUE(submit(BattleAction::makeDefend(flies)));
	const auto * hatched = brood(BattleSide::ATTACKER);
	ASSERT_NE(hatched, nullptr);
	ASSERT_EQ(hatched->getPosition(), before.front().position);
	const auto blow = std::ranges::find(server.attacks, berserker->unitId(), &BattleAttack::stackAttacking);
	ASSERT_NE(blow, server.attacks.end()) << "the attack was refused and the activation lost";
	ASSERT_FALSE(blow->bsa.empty());
	EXPECT_EQ(blow->bsa.front().stackAttacked, hatched->unitId()) << "the flies are the nearest creatures now";
	EXPECT_FALSE(berserker->hasBonusOfType(BonusType::ATTACKS_NEAREST_CREATURE));
}

TEST_F(NewHorizonsParasitismTest, LeechingParasitesBleedOnePerFlyUpToATenthOfTheHealth)
{
	ASSERT_NO_FATAL_FAILURE(arena(2));
	ASSERT_NO_FATAL_FAILURE(selectPerk(attackerSideHero, BEASTS, BEASTS + ".healthySpecimens", MasteryLevel::BASIC));
	ASSERT_NO_FATAL_FAILURE(selectPerk(attackerSideHero, BEASTS, BEASTS + ".leechingParasites", MasteryLevel::ADVANCED));
	auto * flies = place(BattleSide::ATTACKER, "core:serpentFly", BattleHex(3, 3), 30, 100);
	auto * ogres = place(BattleSide::DEFENDER, "core:ogre", BattleHex(10, 5), 20, 10);
	auto * pikeman = place(BattleSide::DEFENDER, "core:pikeman", BattleHex(10, 9), 1, 10);
	ASSERT_TRUE(flies && ogres && pikeman);
	ASSERT_NO_FATAL_FAILURE(beginCombat());
	ASSERT_NO_FATAL_FAILURE(infest(flies, ogres));
	ASSERT_NO_FATAL_FAILURE(infest(flies, pikeman));
	EXPECT_EQ(hazardousBeasts::leechingDamage(*ogres), 30) << "one per infesting fly";
	const auto before = ogres->getAvailableHealth();
	ASSERT_NO_FATAL_FAILURE(activate(ogres));
	EXPECT_EQ(before - ogres->getAvailableHealth(), 30);
	EXPECT_EQ(hazardousBeasts::leechingDamage(*pikeman), pikeman->getAvailableHealth() / 10) << "at most a tenth";
}

TEST_F(NewHorizonsParasitismTest, TwoEqualFlyStacksRefreshingKeepEachOthersInfestation)
{
	ASSERT_NO_FATAL_FAILURE(arena(1));
	auto * first = place(BattleSide::ATTACKER, "core:serpentFly", BattleHex(3, 3), 10, 100);
	auto * second = place(BattleSide::ATTACKER, "core:serpentFly", BattleHex(3, 7), 10, 100);
	auto * enemy = place(BattleSide::DEFENDER, "core:pikeman", BattleHex(8, 5), 100, 10);
	ASSERT_TRUE(first && second && enemy);
	ASSERT_NO_FATAL_FAILURE(beginCombat());
	ASSERT_NO_FATAL_FAILURE(infest(first, enemy));
	ASSERT_NO_FATAL_FAILURE(infest(second, enemy));
	ASSERT_EQ(hazardousBeasts::infestingStacks(*enemy), 2);
	// Same type and count, so the two records differ only in which stack infested.
	ASSERT_NO_FATAL_FAILURE(infest(first, enemy));
	EXPECT_EQ(hazardousBeasts::infestingStacks(*enemy), 2) << "refreshing one infestation keeps the other";
	EXPECT_EQ(hazardousBeasts::infestationRecords(*enemy).size(), 2u);
}

TEST_F(NewHorizonsParasitismTest, TheInfestingHitsOwnKillsFeedTheBroodAndTheLogSaysSo)
{
	ASSERT_NO_FATAL_FAILURE(arena(1));
	auto * flies = place(BattleSide::ATTACKER, "core:serpentFly", BattleHex(3, 5), 40, 100);
	auto * gnolls = place(BattleSide::DEFENDER, "core:gnoll", BattleHex(8, 5), 60, 10);
	ASSERT_TRUE(flies && gnolls);
	ASSERT_NO_FATAL_FAILURE(beginCombat());
	ASSERT_TRUE(submit(BattleAction::makeMeleeAttack(flies, gnolls, BattleHex(7, 5))));
	ASSERT_EQ(hazardousBeasts::infestingStacks(*gnolls), 1);
	const int64_t killed = 60 - gnolls->getCount();
	ASSERT_GT(killed, 0);
	// The creatures the infesting hit killed count; the next activation (the Gnolls') may
	// already have hatched them.
	const int64_t share = killed * gnolls->getMaxHealth() * 300;
	const int64_t flyHealth = flies->getMaxHealth();
	if(share / 1000 >= flyHealth)
	{
		const auto * hatched = brood(BattleSide::ATTACKER);
		ASSERT_NE(hatched, nullptr);
		EXPECT_EQ(hatched->getCount(), share / 1000 / flyHealth);
		EXPECT_TRUE(logged("bursts from the infested dead") || logged("burst from the infested dead"));
	}
	else
		EXPECT_EQ(hazardousBeasts::parasitePool(*gnolls), share);
	EXPECT_TRUE(logged("Parasitism: ")) << "the log says the hit infested";
	EXPECT_TRUE(logged(" infest "));
}

TEST_F(NewHorizonsParasitismTest, AFourthStackIsRefusedAndTheLogSaysSo)
{
	ASSERT_NO_FATAL_FAILURE(arena(1));
	std::vector<CStack *> swarms;
	for(int row : {1, 3, 5, 9})
		swarms.push_back(place(BattleSide::ATTACKER, "core:serpentFly", BattleHex(3, row), 10, 100));
	auto * ogres = place(BattleSide::DEFENDER, "core:ogre", BattleHex(8, 5), 100, 10);
	ASSERT_TRUE(ogres && std::ranges::all_of(swarms, [](const CStack * s) { return s != nullptr; }));
	ASSERT_NO_FATAL_FAILURE(beginCombat());
	for(size_t i = 0; i < 3; ++i)
		ASSERT_NO_FATAL_FAILURE(infest(swarms[i], ogres));
	EXPECT_EQ(hazardousBeasts::infestationOutcome(*swarms[3], *ogres, false, 10), hazardousBeasts::Infestation::REFUSED);
	EXPECT_EQ(hazardousBeasts::infestationOutcome(*swarms[0], *ogres, false, 10), hazardousBeasts::Infestation::REFRESHED);
	ASSERT_TRUE(submit(BattleAction::makeMeleeAttack(swarms[3], ogres, BattleHex(7, 5))));
	EXPECT_EQ(hazardousBeasts::infestingStacks(*ogres), 3);
	EXPECT_TRUE(logged("cannot infest"));
}

TEST_F(NewHorizonsParasitismTest, TheInfestedCardShowsTheStacksTheBroodAndTheBleed)
{
	ASSERT_NO_FATAL_FAILURE(arena(2));
	ASSERT_NO_FATAL_FAILURE(selectPerk(attackerSideHero, BEASTS, BEASTS + ".healthySpecimens", MasteryLevel::BASIC));
	ASSERT_NO_FATAL_FAILURE(selectPerk(attackerSideHero, BEASTS, BEASTS + ".leechingParasites", MasteryLevel::ADVANCED));
	auto * flies = place(BattleSide::ATTACKER, "core:serpentFly", BattleHex(3, 3), 10, 100);
	auto * ogres = place(BattleSide::DEFENDER, "core:ogre", BattleHex(10, 5), 50, 10);
	ASSERT_TRUE(flies && ogres);
	ASSERT_NO_FATAL_FAILURE(beginCombat());
	EXPECT_TRUE(beastStatusPresentation::rows(*ogres).empty());
	ASSERT_NO_FATAL_FAILURE(infest(flies, ogres));
	auto rows = beastStatusPresentation::rows(*ogres);
	ASSERT_EQ(rows.size(), 1u) << "one visible status; the records stay hidden";
	EXPECT_EQ(rows.front().text.rfind("{Infested}\n1 of 3 fly stacks", 0), 0u) << rows.front().text;
	EXPECT_NE(rows.front().text.find("bleeds 10"), std::string::npos) << rows.front().text;
	EXPECT_NE(rows.front().help.find("Cure removes"), std::string::npos);
	EXPECT_NE(rows.front().help.find("Serpent Flies"), std::string::npos) << rows.front().help;
	EXPECT_EQ(rows.front().image, "NH_ability_parasitism.png");
	ASSERT_NO_FATAL_FAILURE(kill(ogres, 2));
	rows = beastStatusPresentation::rows(*ogres);
	ASSERT_EQ(rows.size(), 1u);
	EXPECT_NE(rows.front().text.find(" hatch"), std::string::npos) << rows.front().text;
}

TEST_F(NewHorizonsParasitismTest, DevouringAnInfestedCorpseKeepsItsBrood)
{
	// The brood belongs to the flies, not to the corpse: Gnolls eating the infested dead before
	// the next activation do not take the unhatched flies with it.
	ASSERT_NO_FATAL_FAILURE(arena(1));
	auto * serpents = place(BattleSide::ATTACKER, "core:serpentFly", BattleHex(3, 3), 10, 100);
	auto * gnolls = place(BattleSide::ATTACKER, "core:gnoll", BattleHex(9, 5), 30, 90);
	auto * ogres = place(BattleSide::DEFENDER, "core:ogre", BattleHex(10, 5), 10, 10);
	ASSERT_TRUE(serpents && gnolls && ogres);
	ASSERT_NO_FATAL_FAILURE(beginCombat());
	ASSERT_NO_FATAL_FAILURE(infest(serpents, ogres));
	// The flies end their turn, so the Gnolls are active before anything dies.
	ASSERT_TRUE(submit(BattleAction::makeDefend(serpents)));
	ASSERT_NO_FATAL_FAILURE(kill(gnolls, 10));
	ASSERT_NO_FATAL_FAILURE(kill(ogres, 10));
	ASSERT_TRUE(ogres->isDead());
	const int64_t pool = hazardousBeasts::parasitePool(*ogres);
	ASSERT_GT(pool, 0);
	const int64_t expected = pool / 1000 / serpents->getMaxHealth();
	ASSERT_GT(expected, 0);

	const SpellID devour(SpellID::decode(hazardousBeasts::DEVOUR_SPELL));
	ASSERT_TRUE(submit(BattleAction::makeWalkAndCast(gnolls, gnolls->getPosition(), ogres, devour)));
	ASSERT_TRUE(ogres->isGhost()) << "the corpse is consumed";
	EXPECT_EQ(brood(BattleSide::ATTACKER), nullptr) << "nothing hatches before the next activation";

	ASSERT_NO_FATAL_FAILURE(activate(serpents));
	const auto * hatched = brood(BattleSide::ATTACKER);
	ASSERT_NE(hatched, nullptr) << "the flies still burst where the corpse lay";
	EXPECT_EQ(hatched->getCount(), expected);
	EXPECT_TRUE(ogres->coversPos(hatched->getPosition()) || BattleHex::getDistance(ogres->getPosition(), hatched->getPosition()) == 1);
}
}
