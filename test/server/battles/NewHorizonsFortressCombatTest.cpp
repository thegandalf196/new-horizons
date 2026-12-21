/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "../../../lib/battle/OrdinarySpecialtyDamage.h"
#include "../../../lib/battle/NewHorizonsSpecialtyEvents.h"
#include "CastleSpecialtyFixture.h"
#include "../../../lib/entities/hero/NewHorizonsFortressSpecialties.h"
#include "../../../lib/CRandomGenerator.h"
#include "../../../lib/CBonusTypeHandler.h"
#include "../../../lib/callback/GameRandomizer.h"
#include "../../../lib/combatScripts/ICombatEventScript.h"
#include "../../../server/battles/BattleProcessor.h"
#include "../../../server/battles/BattleActionProcessor.h"
#include <cmath>
#include "../../../lib/entities/hero/NewHorizonsRevisedSpecialties.h"
#include "../../../lib/entities/hero/NewHorizonsPassiveSpecialtyBonuses.h"
#include "../../../lib/battle/BattleAttackInfo.h"
#include "../../../lib/battle/engagement/Engagement.h"
#include "../../../lib/entities/hero/NewHorizonsOrdinaryCreatureSpecialties.h"
#include "../../../lib/spells/ISpellMechanics.h"
#include "../../../lib/spells/CSpell.h"
#include "../../../lib/spells/NewHorizonsTimedMagnitudes.h"
#include "../../../server/battles/BattleFortressSpecialties.h"
#include "../../../lib/battle/BeastAbility.h"
#include "../../../lib/battle/NewHorizonsBeasts.h"
#include "../../../lib/battle/NewHorizonsPetrifyingBlood.h"

namespace
{
const std::string BEASTS_SKILL = "new-horizons:bulwarkOfTheMire";

class FortressCombatTest : public CastleSpecialtyTest
{
protected:
	/// Basilisks whose petrify always lands, so the Living Stone that follows it can be measured.
	void certainGaze(const CStack * basilisks)
	{
		effect(basilisks, Bonus(BonusDuration::ONE_BATTLE, BonusType::SPELL_AFTER_ATTACK, BonusSource::OTHER, 100,
			BonusSourceID(), BonusSubtypeID(SpellID(SpellID::STONE_GAZE))));
	}
	void arena(const char * hero, int level = 1)
	{
		ASSERT_NO_FATAL_FAILURE(specialist(hero, level, false));
		ASSERT_NO_FATAL_FAILURE(emptyField());
	}
};
}
TEST_F(FortressCombatTest, HoldoutGivesFlatResistanceGrowingWithLevelUpToTen)
{
	ASSERT_NO_FATAL_FAILURE(arena("core:tazar"));
	EXPECT_EQ(newHorizonsHeroes::holdoutResistanceBasisPoints(attackerSideHero), 500);
	attackerSideHero->level = 11;
	EXPECT_EQ(newHorizonsHeroes::holdoutResistanceBasisPoints(attackerSideHero), 700);
	attackerSideHero->level = 20;
	EXPECT_EQ(newHorizonsHeroes::holdoutResistanceBasisPoints(attackerSideHero), 1000);
	attackerSideHero->level = 40;
	EXPECT_EQ(newHorizonsHeroes::holdoutResistanceBasisPoints(attackerSideHero), 1000);
	EXPECT_EQ(newHorizonsHeroes::holdoutResistanceBasisPoints(defenderSideHero), 0);
}
TEST_F(FortressCombatTest, StoneGazeRetainsHalfPercentagePoints)
{
	ASSERT_NO_FATAL_FAILURE(arena("core:alkin", 2));
	EXPECT_EQ(newHorizonsHeroes::stoneGazeBonusBasisPoints(attackerSideHero), 550);
	attackerSideHero->level = 50;
	EXPECT_EQ(newHorizonsHeroes::stoneGazeBonusBasisPoints(attackerSideHero), 1500);
	EXPECT_EQ(newHorizonsHeroes::stoneGazeBonusBasisPoints(defenderSideHero), 0);
}
TEST_F(FortressCombatTest, MarshSharpshooterDamageRequiresLizardFamilyAndRangedHit)
{
	ASSERT_NO_FATAL_FAILURE(arena("core:wystan", 1));
	auto * lizard = place(BattleSide::ATTACKER, "core:lizardman", BattleHex(1, 5), 10, 100);
	auto * enemy = place(BattleSide::DEFENDER, "core:pikeman", BattleHex(12, 5), 100, 10);
	ASSERT_TRUE(lizard && enemy);
	BattleAttackInfo attack(lizard, enemy, 0, true);
	attack.shooting = true;
	attack.physicalDamage = true;
	EXPECT_EQ(newHorizonsHeroes::ordinaryCreatureDamageMultiplier(*battle(), attack), 110);
	attack.shooting = false;
	EXPECT_EQ(newHorizonsHeroes::ordinaryCreatureDamageMultiplier(*battle(), attack), 100);
}
TEST_F(FortressCombatTest, HydraKeeperRestoresHeadsWithinOriginalCapacity)
{
	ASSERT_NO_FATAL_FAILURE(arena("core:merist", 1));
	auto * hydra = place(BattleSide::ATTACKER, "core:hydra", BattleHex(1, 5), 10, 100);
	auto * friendUnit = place(BattleSide::ATTACKER, "core:pikeman", BattleHex(3, 5), 10, 80);
	auto * enemy = place(BattleSide::DEFENDER, "core:pikeman", BattleHex(12, 5), 100, 10);
	ASSERT_TRUE(hydra && friendUnit && enemy);
	auto state = hydra->acquire();
	int64_t damage = hydra->getMaxHealth();
	state->damage(damage);
	BattleUnitsChanged changes;
	changes.battleID = battle()->getBattle()->getBattleID();
	UnitChanges change(hydra->unitId(), UnitChanges::EOperation::UPDATE);
	change.data = state->save();
	changes.changedStacks.push_back(std::move(change));
	gameHandler->sendAndApply(changes);
	const auto before = hydra->getAvailableHealth();
	const auto requested = hydra->getTotalHealth() * 500 / 10000;
	battleFortressSpecialties::healHydras(*gameHandler, *battle());
	EXPECT_EQ(hydra->getAvailableHealth(), before + requested);
	for(int round = 0; round < 30; ++round)
		battleFortressSpecialties::healHydras(*gameHandler, *battle());
	EXPECT_EQ(hydra->getAvailableHealth(), hydra->getTotalHealth());
	EXPECT_EQ(hydra->getCount(), 10);
}
TEST_F(FortressCombatTest, MeristsHydrasHaveImmortalFleshAtAdvancedAndHydraKeeperHealsOnlyTheFallen)
{
	ASSERT_NO_FATAL_FAILURE(arena("core:merist", 1));
	// The fixture swaps the hero type in place; hero initialisation installs this in a game.
	newHorizonsHeroes::installFortressSpecialtyBonuses(*attackerSideHero);
	newHorizonsHeroes::installFortressSpecialtyBonuses(*defenderSideHero);
	const SecondarySkill beasts(SecondarySkill::decode("new-horizons:bulwarkOfTheMire"));
	attackerSideHero->setSecSkillLevel(beasts, 2, ChangeValueMode::ABSOLUTE);
	defenderSideHero->setSecSkillLevel(beasts, 2, ChangeValueMode::ABSOLUTE);
	auto * hydra = place(BattleSide::ATTACKER, "core:hydra", BattleHex(1, 5), 10, 100);
	auto * otherHydra = place(BattleSide::DEFENDER, "core:hydra", BattleHex(14, 5), 10, 100);
	auto * wyverns = place(BattleSide::ATTACKER, "core:wyvern", BattleHex(1, 7), 10, 100);
	ASSERT_TRUE(hydra && otherHydra && wyverns);
	EXPECT_TRUE(beastAbility::has(*hydra, beastAbility::Ability::IMMORTAL_FLESH));
	EXPECT_FALSE(beastAbility::has(*otherHydra, beastAbility::Ability::IMMORTAL_FLESH));
	EXPECT_FALSE(beastAbility::has(*wyverns, beastAbility::Ability::IMMORTAL_FLESH));
	attackerSideHero->setSecSkillLevel(beasts, 1, ChangeValueMode::ABSOLUTE);
	EXPECT_FALSE(beastAbility::has(*hydra, beastAbility::Ability::IMMORTAL_FLESH));
	attackerSideHero->setSecSkillLevel(beasts, 2, ChangeValueMode::ABSOLUTE);
	ASSERT_TRUE(beastAbility::has(*hydra, beastAbility::Ability::IMMORTAL_FLESH));

	// 400 damage on 10 Hydras of 175: two fall, the third is whole again.
	ASSERT_EQ(hydra->getMaxHealth(), 175u);
	auto state = hydra->acquire();
	int64_t damage = 400;
	state->damage(damage);
	BattleUnitsChanged changes;
	changes.battleID = battle()->getBattle()->getBattleID();
	UnitChanges change(hydra->unitId(), UnitChanges::EOperation::UPDATE);
	change.data = state->save();
	changes.changedStacks.push_back(std::move(change));
	gameHandler->sendAndApply(changes);
	ASSERT_EQ(hydra->getCount(), 8);
	ASSERT_EQ(hydra->getAvailableHealth(), 1400);
	// Hydra Keeper at level 1: 5% of 1750 = 87 Health, all of it into a fallen Hydra.
	battleFortressSpecialties::healHydras(*gameHandler, *battle());
	EXPECT_EQ(hydra->getAvailableHealth(), 1487);
	EXPECT_EQ(hydra->getCount(), 9);
	EXPECT_EQ(hydra->getFirstHPleft(), 87);
	// A hit that kills none is undone, but Immortal Flesh never gives back more than a hit took:
	// the raised Hydra keeps the 87 Health the heal was worth.
	auto hit = hydra->acquire();
	int64_t scratch = 10;
	hit->damage(scratch);
	EXPECT_EQ(hit->getCount(), 9);
	EXPECT_EQ(hit->getAvailableHealth(), 1487);
}
TEST_F(FortressCombatTest, LivingStoneKillsByBasiliskCountUpToAFifthOfTheTarget)
{
	ASSERT_NO_FATAL_FAILURE(arena("core:wystan", 1));
	attackerSideHero->setSecSkillLevel(SecondarySkill(SecondarySkill::decode(BEASTS_SKILL)), 2, ChangeValueMode::ABSOLUTE);
	auto * few = place(BattleSide::ATTACKER, "core:basilisk", BattleHex(3, 3), 10, 100);
	auto * many = place(BattleSide::ATTACKER, "core:basilisk", BattleHex(3, 7), 500, 100);
	auto * pikemen = place(BattleSide::DEFENDER, "core:pikeman", BattleHex(12, 3), 100, 10);
	auto * skeletons = place(BattleSide::DEFENDER, "core:skeleton", BattleHex(12, 7), 100, 10);
	ASSERT_TRUE(few && many && pikemen && skeletons);
	const int64_t health = pikemen->getMaxHealth();
	EXPECT_EQ(hazardousBeasts::livingStoneKills(*few, *pikemen), 10 * 8 / health);
	EXPECT_EQ(hazardousBeasts::livingStoneKills(*many, *pikemen), 20) << "a fifth of the target, rounded up";
	EXPECT_EQ(hazardousBeasts::livingStoneKills(*many, *skeletons), 0) << "the undead are not flesh";
	attackerSideHero->setSecSkillLevel(SecondarySkill(SecondarySkill::decode(BEASTS_SKILL)), 1, ChangeValueMode::ABSOLUTE);
	EXPECT_EQ(hazardousBeasts::livingStoneKills(*many, *pikemen), 0) << "Living Stone needs Advanced";
}

TEST_F(FortressCombatTest, LivingStoneTurnsPartOfAPetrifiedStackToStoneForGood)
{
	ASSERT_NO_FATAL_FAILURE(arena("core:wystan", 1));
	auto * basilisks = place(BattleSide::ATTACKER, "core:basilisk", BattleHex(3, 5), 10, 100);
	auto * enemy = place(BattleSide::DEFENDER, "core:pikeman", BattleHex(8, 5), 200, 10);
	ASSERT_TRUE(basilisks && enemy);
	attackerSideHero->setSecSkillLevel(SecondarySkill(SecondarySkill::decode(BEASTS_SKILL)), 2, ChangeValueMode::ABSOLUTE);
	certainGaze(basilisks);
	const int64_t expected = 10 * 8 / static_cast<int64_t>(enemy->getMaxHealth());
	ASSERT_GT(expected, 0);
	ASSERT_NO_FATAL_FAILURE(beginCombat());
	ASSERT_TRUE(submit(BattleAction::makeMeleeAttack(basilisks, enemy, BattleHex(7, 5))));
	ASSERT_TRUE(newHorizonsPetrifyingBlood::isPetrified(*enemy));
	const auto line = std::find_if(server.battleLogLines.begin(), server.battleLogLines.end(), [](const std::string & text)
		{ return text.find("Living Stone: ") != std::string::npos; });
	ASSERT_NE(line, server.battleLogLines.end());
	EXPECT_NE(line->find("Living Stone: " + std::to_string(expected) + " "), std::string::npos) << *line;
	EXPECT_GE(enemy->getUnusableRemains(), expected) << "the stone dead leave no remains";
}

TEST_F(FortressCombatTest, LethalSecretionsMakesLivingStoneKillAQuarterMore)
{
	ASSERT_NO_FATAL_FAILURE(arena("core:wystan", 1));
	ASSERT_NO_FATAL_FAILURE(selectPerk(attackerSideHero, BEASTS_SKILL, BEASTS_SKILL + ".healthySpecimens", MasteryLevel::BASIC));
	ASSERT_NO_FATAL_FAILURE(selectPerk(attackerSideHero, BEASTS_SKILL, BEASTS_SKILL + ".lethalSecretions", MasteryLevel::ADVANCED));
	auto * basilisks = place(BattleSide::ATTACKER, "core:basilisk", BattleHex(3, 5), 40, 100);
	auto * enemy = place(BattleSide::DEFENDER, "core:pikeman", BattleHex(12, 5), 1000, 10);
	ASSERT_TRUE(basilisks && enemy);
	EXPECT_EQ(beastAbility::potency(*basilisks, beastAbility::Ability::LIVING_STONE), 125);
	const int64_t health = enemy->getMaxHealth();
	EXPECT_EQ(hazardousBeasts::livingStoneKills(*basilisks, *enemy), 40 * 8 * 125 / (100 * health));
	auto * gorgons = place(BattleSide::ATTACKER, "core:gorgon", BattleHex(3, 7), 40, 100);
	ASSERT_TRUE(gorgons);
	EXPECT_EQ(hazardousBeasts::livingStoneKills(*gorgons, *enemy), 0) << "the perk alone grants no Living Stone";
}

TEST_F(FortressCombatTest, DeathIncarnateGrowsTwoPercentPerStareKillUpToFortyForTheBattle)
{
	ASSERT_NO_FATAL_FAILURE(arena("core:alkin", 2));
	const SecondarySkill beasts(SecondarySkill::decode("new-horizons:bulwarkOfTheMire"));
	attackerSideHero->setSecSkillLevel(beasts, 2, ChangeValueMode::ABSOLUTE);
	auto * actor = place(BattleSide::ATTACKER, "core:mightyGorgon", BattleHex(3, 5), 100, 100);
	auto * target = place(BattleSide::DEFENDER, "core:pikeman", BattleHex(12, 5), 100000, 10);
	ASSERT_TRUE(actor && target);
	ASSERT_TRUE(beastAbility::has(*actor, beastAbility::Ability::DEATH_INCARNATE));
	ASSERT_NO_FATAL_FAILURE(beginCombat());
	BattleActionProcessor events(gameHandler->battles.get(), gameHandler.get());
	int64_t slain = 0;
	for(int stare = 0; stare < 40 && hazardousBeasts::deathIncarnatePermille(*actor) < hazardousBeasts::DEATH_INCARNATE_CAP_PERMILLE; ++stare)
	{
		const auto before = target->getCount();
		events.processBattleEventTriggers(*battle(), CombatEventType::AFTER_ATTACK, actor, target);
		slain += before - target->getCount();
		EXPECT_EQ(hazardousBeasts::deathIncarnatePermille(*actor),
			std::min<int64_t>(hazardousBeasts::DEATH_INCARNATE_CAP_PERMILLE, slain * hazardousBeasts::DEATH_INCARNATE_PERMILLE_PER_KILL));
	}
	ASSERT_GT(slain, 20);
	EXPECT_EQ(hazardousBeasts::deathIncarnatePermille(*actor), hazardousBeasts::DEATH_INCARNATE_CAP_PERMILLE);
	EXPECT_EQ(actor->valOfBonuses(BonusType::GENERAL_DAMAGE_PREMY_PERMILLE), hazardousBeasts::DEATH_INCARNATE_CAP_PERMILLE);
	const auto gains = actor->getBonusesOfType(BonusType::GENERAL_DAMAGE_PREMY_PERMILLE);
	for(const auto & gain : *gains)
		EXPECT_EQ(gain->duration, BonusDuration::ONE_BATTLE) << "lasts for the rest of the battle";
	EXPECT_NE(std::find_if(server.battleLogLines.begin(), server.battleLogLines.end(), [](const std::string & line)
		{ return line.find("Death Incarnate") != std::string::npos; }), server.battleLogLines.end());
}

TEST_F(FortressCombatTest, DeathIncarnateNeedsAdvancedHandlingOfHazardousBeasts)
{
	ASSERT_NO_FATAL_FAILURE(arena("core:alkin", 2));
	attackerSideHero->setSecSkillLevel(SecondarySkill(SecondarySkill::decode("new-horizons:bulwarkOfTheMire")), 1,
		ChangeValueMode::ABSOLUTE);
	auto * actor = place(BattleSide::ATTACKER, "core:mightyGorgon", BattleHex(3, 5), 100, 100);
	auto * target = place(BattleSide::DEFENDER, "core:pikeman", BattleHex(12, 5), 100000, 10);
	ASSERT_TRUE(actor && target);
	ASSERT_NO_FATAL_FAILURE(beginCombat());
	BattleActionProcessor events(gameHandler->battles.get(), gameHandler.get());
	const auto before = target->getCount();
	for(int stare = 0; stare < 10; ++stare)
		events.processBattleEventTriggers(*battle(), CombatEventType::AFTER_ATTACK, actor, target);
	ASSERT_LT(target->getCount(), before);
	EXPECT_EQ(hazardousBeasts::deathIncarnatePermille(*actor), 0);
}
TEST_F(FortressCombatTest, WitheringHexExpandsOnceAndHalvesAdjacentMagnitude)
{
	ASSERT_NO_FATAL_FAILURE(arena("core:mirlanda", 10));
	const auto frailty = SpellID(SpellID::decode("new-horizons:frailty"));
	giveArtifact(attackerSideHero, ArtifactID::SPELLBOOK, ArtifactPosition::SPELLBOOK);
	attackerSideHero->addSpellToSpellbook(frailty);
	attackerSideHero->setPrimarySkill(PrimarySkill::SPELL_POWER, 100, ChangeValueMode::ABSOLUTE);
	auto * primary = place(BattleSide::DEFENDER, "core:angel", BattleHex(9, 5), 100, 20);
	auto * adjacent = place(BattleSide::DEFENDER, "core:angel", BattleHex(10, 5), 100, 10);
	auto * friendly = place(BattleSide::ATTACKER, "core:angel", BattleHex(8, 5), 100, 100);
	auto * isolated = place(BattleSide::DEFENDER, "core:angel", BattleHex(9, 8), 100, 10);
	ASSERT_TRUE(primary && adjacent && friendly && isolated);
	spells::BattleCast cast(battle(), attackerSideHero, spells::Mode::HERO, frailty.toSpell());
	auto mechanics = frailty.toSpell()->battleMechanics(&cast);
	spells::Target aim;
	aim.emplace_back(primary);
	const auto recipients = mechanics->getAffectedStacks(aim);
	EXPECT_EQ(recipients.size(), 2);
	EXPECT_NE(std::ranges::find(recipients, primary), recipients.end());
	EXPECT_NE(std::ranges::find(recipients, adjacent), recipients.end());
	EXPECT_EQ(std::ranges::find(recipients, friendly), recipients.end());
	EXPECT_EQ(std::ranges::find(recipients, isolated), recipients.end());
	EXPECT_EQ(mechanics->getFrailtyRecipientMultiplierBasisPoints(primary), 10000);
	EXPECT_EQ(mechanics->getFrailtyRecipientMultiplierBasisPoints(adjacent), 5000);
	const auto full = mechanics->getRecipientFrailtyPlan(primary);
	const auto half = mechanics->getRecipientFrailtyPlan(adjacent);
	EXPECT_EQ(half.totalBasisPoints, full.totalBasisPoints / 2);
}

TEST_F(FortressCombatTest, MarshSharpshooterPreservesFractionalDamageInNativePayload)
{
	ASSERT_NO_FATAL_FAILURE(arena("core:wystan", 2));
	auto * lizard = place(BattleSide::ATTACKER, "core:lizardman", BattleHex(1, 5), 10, 100);
	auto * enemy = place(BattleSide::DEFENDER, "core:pikeman", BattleHex(12, 5), 100, 10);
	ASSERT_TRUE(lizard && enemy);
	EXPECT_EQ(newHorizonsHeroes::marshSharpshooterDamageBasisPoints(attackerSideHero), 1030);
	EXPECT_DOUBLE_EQ(newHorizonsPassiveSpecialties::ordinarySpecialtyDamagePercent(*battle(),
		BattleAttackInfo(lizard, enemy, 0, true)), 110.3);
}

TEST_F(FortressCombatTest, EvasiveFlightPreservesFractionalPerHexProtection)
{
	ASSERT_NO_FATAL_FAILURE(arena("core:korbac", 2));
	auto * fly = place(BattleSide::ATTACKER, "core:serpentFly", BattleHex(7, 5), 10, 100);
	auto * enemy = place(BattleSide::DEFENDER, "core:pikeman", BattleHex(8, 5), 100, 10);
	ASSERT_TRUE(fly && enemy);
	BattleAttackInfo counter(enemy, fly, 0, false);
	counter.retaliation = true;
	counter.defenderVoluntaryTravelDistance = 3;
	EXPECT_DOUBLE_EQ(newHorizonsSpecialtyEvents::retaliationReduction(*battle(), counter), 9.27);
}


namespace
{
class FortressStoneGazeEventTest : public FortressCombatTest,
	public ::testing::WithParamInterface<std::tuple<bool, bool>>
{};
}
TEST_P(FortressStoneGazeEventTest, NativeAfterAttackEventUsesOneCapturedGorgonChance)
{
	const auto [upgraded, captured] = GetParam();
	if(!captured)
		stripped.push_back("stoneGaze");
	ASSERT_NO_FATAL_FAILURE(arena("core:alkin", 2));
	// Switching the fixture hero type does not run initHero's passive installation.
	newHorizonsHeroes::refreshLevelScaledSpecialtyBonus(*attackerSideHero);
	newHorizonsHeroes::restoreMissingPassiveCreatureSpecialtyBonuses(*attackerSideHero);
	auto * actor = place(BattleSide::ATTACKER, upgraded ? "core:mightyGorgon" : "core:gorgon",
		BattleHex(3, 5), 1000, 100);
	auto * target = place(BattleSide::DEFENDER, "core:pikeman", BattleHex(12, 5), 100000, 10);
	ASSERT_TRUE(actor && target);
	const auto deathStare = BonusSubtypeID(ScriptID(ScriptID::decode("core:deathStare")));
	EXPECT_EQ(actor->getBonusesOfType(BonusType::COMBAT_EVENT_TRIGGER, deathStare)->size(),
		upgraded || captured ? 1u : 0u);
	const auto eventBonuses = actor->getBonusesOfType(BonusType::COMBAT_EVENT_TRIGGER, deathStare);
	if(!eventBonuses->empty())
	{
		const int chance = (upgraded ? 1000 : 0) + (captured ? 550 : 0);
		EXPECT_EQ(newHorizonsHeroes::deathStareChanceBasisPoints(*actor, attackerSideHero, upgraded ? 10 : 0), chance);
		const auto text = LIBRARY->bth->bonusToString(eventBonuses->front(), actor);
		const auto expectedPercent = captured ? (upgraded ? "15.5%" : "5.5%") : "10%";
		EXPECT_NE(text.find(expectedPercent), std::string::npos);
		EXPECT_EQ(text.find("%%"), std::string::npos);
	}
	ASSERT_NO_FATAL_FAILURE(beginCombat());
	const double probability = (upgraded ? 0.10 : 0.0) + (captured ? 0.055 : 0.0);
	constexpr int seed = 1337;
	CRandomGenerator expected(seed);
	const int cap = static_cast<int>(std::ceil(actor->getCount() * probability));
	const int killed = std::min(expected.nextBinomialInt(actor->getCount(), probability), cap);
	const auto before = target->getCount();
	gameHandler->randomizer->setSeed(seed);
	// Exercise the same public authoritative event runner as the facade's
	// private forwarding helper, without adding melee-damage RNG to this probe.
	BattleActionProcessor events(gameHandler->battles.get(), gameHandler.get());
	events.processBattleEventTriggers(*battle(), CombatEventType::AFTER_ATTACK, actor, target);
	const auto casts = server.castsOf(SpellID::DEATH_STARE);
	if(killed == 0)
		EXPECT_TRUE(casts.empty());
	else
	{
		ASSERT_EQ(casts.size(), 1);
		EXPECT_EQ(casts.front().killed, static_cast<uint32_t>(killed));
	}
	EXPECT_EQ(target->getCount(), before - killed);
}
INSTANTIATE_TEST_SUITE_P(GorgonFormsAndCaptures, FortressStoneGazeEventTest,
	::testing::Combine(::testing::Bool(), ::testing::Bool()));

TEST_F(FortressCombatTest, StoneGazeCardsUseCurrentHeroLevelAndSharedEffectiveChance)
{
	ASSERT_NO_FATAL_FAILURE(arena("core:alkin", 10));
	newHorizonsHeroes::refreshLevelScaledSpecialtyBonus(*attackerSideHero);
	newHorizonsHeroes::restoreMissingPassiveCreatureSpecialtyBonuses(*attackerSideHero);
	const auto script = BonusSubtypeID(ScriptID(ScriptID::decode("core:deathStare")));
	for(const auto * name : {"core:gorgon", "core:mightyGorgon"})
	{
		auto * actor = place(BattleSide::ATTACKER, name, BattleHex(3, name == std::string("core:gorgon") ? 5 : 7), 10, 100);
		ASSERT_TRUE(actor);
		const auto events = actor->getBonusesOfType(BonusType::COMBAT_EVENT_TRIGGER, script);
		ASSERT_EQ(events->size(), 1u);
		const bool upgraded = name == std::string("core:mightyGorgon");
		EXPECT_EQ(newHorizonsHeroes::deathStareChanceBasisPoints(*actor, attackerSideHero, upgraded ? 10 : 0),
			upgraded ? 1950 : 950);
		const auto text = LIBRARY->bth->bonusToString(events->front(), actor);
		EXPECT_NE(text.find(upgraded ? "19.5%" : "9.5%"), std::string::npos);
		EXPECT_EQ(text.find("%%"), std::string::npos);
		actor->addNewBonus(std::make_shared<Bonus>(BonusDuration::ONE_BATTLE,
			BonusType::FAVORABLE_CREATURE_CHANCE_MULTIPLIER_BASIS_POINTS, BonusSource::OTHER, 5000, BonusSourceID()));
		EXPECT_EQ(newHorizonsHeroes::deathStareChanceBasisPoints(*actor, attackerSideHero, upgraded ? 10 : 0),
			upgraded ? 975 : 475);
		const auto reducedText = LIBRARY->bth->bonusToString(events->front(), actor);
		EXPECT_NE(reducedText.find(upgraded ? "9.75%" : "4.75%"), std::string::npos);
	}
}

TEST_F(FortressCombatTest, EvasiveFlightReachesTheMeleeForecastAndTheDealtRetaliation)
{
	ASSERT_NO_FATAL_FAILURE(arena("core:korbac", 2));
	auto * fly = place(BattleSide::ATTACKER, "core:serpentFly", BattleHex(3, 5), 10, 100);
	auto * enemy = place(BattleSide::DEFENDER, "core:pikeman", BattleHex(8, 5), 100, 10);
	ASSERT_TRUE(fly && enemy);
	for(auto * stack : {fly, enemy})
		effect(stack, Bonus(BonusDuration::ONE_BATTLE, BonusType::NO_LUCK, BonusSource::OTHER, 1, BonusSourceID()));
	beginCombat();
	ASSERT_EQ(battle()->battleActiveUnit(), fly);
	BattleAttackInfo still(fly, enemy, 0, false);
	still.attackerPos = BattleHex(7, 5);
	BattleAttackInfo flown = still;
	flown.chargeDistance = flown.voluntaryFlightDistance = 4;
	const auto stillCounter = battle::engagement::estimateMelee(*battle(), still).taken;
	const auto flownCounter = battle::engagement::estimateMelee(*battle(), flown).taken;
	EXPECT_LT(flownCounter.damage.max, stillCounter.damage.max) << "the counter shown is reduced by the flight";
	const auto health = fly->getAvailableHealth();
	ASSERT_TRUE(submit(BattleAction::makeMeleeAttack(fly, enemy, BattleHex(7, 5))));
	EXPECT_GE(health - fly->getAvailableHealth(), flownCounter.damage.min);
	EXPECT_LE(health - fly->getAvailableHealth(), flownCounter.damage.max);
}
