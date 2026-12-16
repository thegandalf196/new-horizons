/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "HeroCommandFixture.h"
#include "../../../client/windows/CreatureDefensePresentation.h"
#include "../../../client/windows/CreatureStatLayout.h"
#include "../../../client/windows/CreatureSupplementalStats.h"
#include "../../../lib/battle/UnitMagicResistanceQuery.h"
#include "../../../lib/battle/resistance/ResistanceCollect.h"
#include "../../../lib/battle/ArcaneInspiration.h"
#include "../../../lib/battle/CommandArmyBonuses.h"
#include "../../../lib/battle/NewHorizonsCombatSkills.h"
#include "../../../lib/combatScripts/IDamageCalculatorScript.h"
#include "../../../lib/combatScripts/NativePhysicalProtection.h"
#include "../../../lib/battle/MagicalCreatureAttackDamage.h"
#include "../../../lib/battle/NewHorizonsMagicalAbilityDamage.h"
#include "../../../lib/battle/BattleAttackInfo.h"
#include "../../../lib/battle/CurrentFireBasis.h"
#include "../../../lib/battle/NewHorizonsCommandResources.h"
#include "../../../lib/spells/MagicalDamageReduction.h"
#include "../../../lib/spells/CSpell.h"
#include "../../../lib/callback/GameRandomizer.h"
#include "../../../lib/serializer/CMemorySerializer.h"
#include <limits>

namespace
{
class CreatureSupplementalStatsTest : public HeroCommandFixture
{
protected:
	CStack * subject = nullptr;
	CreatureSupplementalStatsTest() { useRevisedOrders = true; }
	void prepare(bool boneward = false, bool unbroken = false, const char * creature = "core:skeleton")
	{
		startGame();
		if(boneward)
		{
			attackerSideHero->setHeroType(HeroTypeID(HeroTypeID::decode("core:galthran")));
			const SecondarySkill skill(SecondarySkill::decode("new-horizons:necromancy"));
			attackerSideHero->setSecSkillLevel(skill, MasteryLevel::BASIC, ChangeValueMode::ABSOLUTE);
			attackerSideHero->applyPerkSelection({"new-horizons:necromancy", "new-horizons:necromancy.darkConversion"});
		}
		if(unbroken)
		{
			const SecondarySkill skill(SecondarySkill::decode("new-horizons:command"));
			attackerSideHero->setSecSkillLevel(skill, MasteryLevel::BASIC, ChangeValueMode::ABSOLUTE);
			attackerSideHero->applyPerkSelection({"new-horizons:command", "new-horizons:command.battlePlan"});
			attackerSideHero->setSecSkillLevel(skill, MasteryLevel::ADVANCED, ChangeValueMode::ABSOLUTE);
			attackerSideHero->applyPerkSelection({"new-horizons:command", "new-horizons:command.crisisCommand"});
		}
		ASSERT_TRUE(attackerSideHero->setCreature(SlotID(0), creatureByName(creature), 60));
		startBattle();
		for(const auto * unit : battle()->battleGetAllUnits(false))
			if(unit->unitSide() == BattleSide::ATTACKER && unit->unitSlot() == SlotID(0))
				subject = battle()->getStack(unit->unitId(), false);
		ASSERT_NE(subject, nullptr);
	}
	creatureSupplementalStats::Readout readout(bool inBattle = true)
	{
		return creatureSupplementalStats::query(*attackerSideHero->getStackPtr(SlotID(0)),
			inBattle ? subject : nullptr, attackerSideHero, attackerSideHero->getMagicRules());
	}
	static void addProtection(CStack & unit, BonusType type, int value, BonusSubtypeID subtype,
		BonusLimitEffect range, int artifact)
	{
		auto bonus = std::make_shared<Bonus>(BonusDuration::ONE_BATTLE, type, BonusSource::ARTIFACT,
			value, BonusSourceID(ArtifactID(artifact)), subtype, BonusValueType::ADDITIVE_VALUE);
		bonus->effectRange = range;
		unit.addNewBonus(bonus);
	}
};
}

TEST(CreatureStatLayout, SupplementalRowsFollowInitiativeWithoutChangingLegacyRows)
{
	using namespace creatureStatLayout;
	EXPECT_EQ(row(Stat::INITIATIVE, true), 7u);
	EXPECT_EQ(row(Stat::RETALIATIONS, true), 8u);
	EXPECT_EQ(row(Stat::PHYSICAL_PROTECTION, true), 9u);
	EXPECT_EQ(row(Stat::MAGICAL_PROTECTION, true), 10u);
	EXPECT_EQ(row(Stat::MAGICAL_RESISTANCE, true), 11u);
	EXPECT_EQ(row(Stat::MANA, false), 7u);
	EXPECT_EQ(row(Stat::LEADERSHIP, false), 8u);
	EXPECT_EQ(row(Stat::RANK, false), 9u);
	// Five supplemental rows plus Leadership Efficiency below Leadership Cost
	// (canon game-design.md #efficiency-presentation); classic rows are unchanged.
	EXPECT_EQ(row(Stat::LEADERSHIP_EFFICIENCY, true), row(Stat::LEADERSHIP, true) + 1);
	EXPECT_EQ(row(Stat::RANK, true), row(Stat::LEADERSHIP_EFFICIENCY, true) + 1);
	EXPECT_EQ(panelHeight(true, true) - panelHeight(false, true), 6 * ROW_HEIGHT);
	EXPECT_EQ(panelHeight(true, true), 339);
	EXPECT_LT(iconY(Stat::RANK, true) + 20, panelHeight(true, true));
}

TEST(CreatureSupplementalStats, SharedMagicResistanceArithmeticRetainsFloorAndCapturedCap)
{
	EXPECT_EQ(battle::combinedMagicResistance(0, 50, 0, true), 50);
	EXPECT_EQ(battle::combinedMagicResistance(0, 50, 20, true), 60);
	EXPECT_EQ(battle::combinedMagicResistance(20, 50, 20, true), 75);
	EXPECT_EQ(battle::combinedMagicResistance(20, 50, 20, false), 76);
	EXPECT_EQ(battle::combinedMagicResistance(1, 0, 1, true), 1);
	EXPECT_EQ(battle::combinedMagicResistance(-20, 0, -10, true), 0);
	EXPECT_EQ(battle::combinedMagicResistance(std::numeric_limits<int>::max(), 50, 100, true), 75);
	EXPECT_EQ(battle::combinedMagicResistance(100, std::numeric_limits<int>::max(), 100, false), 100);
}

TEST(CreatureSupplementalStats, ReadableCounterAndPercentageFormatting)
{
	using namespace creatureSupplementalStats;
	EXPECT_EQ(retaliationText({1, 1, false}), "1");
	EXPECT_EQ(retaliationText({0, 1, false}), "0/1");
	EXPECT_EQ(retaliationText({1, 2, false}), "1/2");
	EXPECT_EQ(retaliationText({0, 0, false}), "0");
	EXPECT_EQ(retaliationText({0, 1, true}), "∞");
	EXPECT_EQ(percentageText(0), "0%");
	EXPECT_EQ(percentageText(50), "0.5%");
	EXPECT_EQ(percentageText(1250), "12.5%");
	EXPECT_EQ(percentageText(7354), "73.54%");
	EXPECT_EQ(percentageText(10000), "100%");
}

// Under the Resistance rules the window shows Melee, Ranged and Magic
// Resistance, each capped at 50; without the rules it shows none of them.
TEST_F(CreatureSupplementalStatsTest, ResistanceRulesShowCappedMeleeRangedAndMagicResistance)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	auto * army = attackerSideHero->getStackPtr(SlotID(0));
	ASSERT_NE(army, nullptr);
	const JsonNode rules(JsonPath::builtin("config/newHorizonsMagic"));
	EXPECT_FALSE(creatureSupplementalStats::query(*army, nullptr, attackerSideHero, JsonNode()).resistanceBasisPoints);
	const auto before = creatureSupplementalStats::query(*army, nullptr, attackerSideHero, rules).resistanceBasisPoints;
	ASSERT_TRUE(before);
	ASSERT_LE((*before)[1], 4000);
	ASSERT_LE((*before)[2], 3500);
	const auto grant = [army](resistance::Kind kind, int value)
	{
		army->addNewBonus(std::make_shared<Bonus>(BonusDuration::PERMANENT, BonusType::RESISTANCE, BonusSource::OTHER,
			value, BonusSourceID(), resistance::subtypeFor(kind)));
	};
	grant(resistance::Kind::MELEE, 6000);
	grant(resistance::Kind::RANGED, 1000);
	grant(resistance::Kind::MAGIC, 1500);
	const auto after = creatureSupplementalStats::query(*army, nullptr, attackerSideHero, rules).resistanceBasisPoints;
	ASSERT_TRUE(after);
	EXPECT_EQ((*after)[0], 5000);
	EXPECT_EQ((*after)[1], (*before)[1] + 1000);
	EXPECT_EQ((*after)[2], (*before)[2] + 1500);
}

// Beta 23: the older protection and chance readout; under the Resistance rules the window shows the three Resistance rows.
TEST_F(CreatureSupplementalStatsTest, DISABLED_BonewardChanceMatchesBattleAndAdventureWithoutBecomingDamageReduction)
{
	ASSERT_NO_FATAL_FAILURE(prepare(true));
	EXPECT_EQ(readout(false).magicResistancePercent, 50);
	EXPECT_EQ(readout().magicResistancePercent, 50);
	EXPECT_EQ(readout().magicResistancePercent, subject->magicResistance());
	subject->addNewBonus(std::make_shared<Bonus>(BonusDuration::ONE_BATTLE, BonusType::PHYSICAL_DEFENSE,
		BonusSource::OTHER, 6, BonusSourceID()));
	ASSERT_TRUE(readout().physicalReductionBasisPoints);
	EXPECT_EQ(*readout().physicalReductionBasisPoints, 0);
	EXPECT_EQ(creatureDefensePresentation::query(*subject, false).physical, 10);
	auto frenzy = std::make_shared<Bonus>(BonusDuration::ONE_BATTLE, BonusType::IN_FRENZY,
		BonusSource::SPELL_EFFECT, 0, BonusSourceID(SpellID(SpellID::FRENZY)));
	subject->addNewBonus(frenzy);
	const auto defense = creatureDefensePresentation::query(*subject, false);
	EXPECT_EQ(defense.general, 0);
	EXPECT_EQ(defense.physical, 0);
}

TEST_F(CreatureSupplementalStatsTest, RetaliationsFollowSpentCounterAdditionalAllowanceAndRestrictions)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	EXPECT_EQ(creatureSupplementalStats::retaliationText(readout().retaliations), "1");
	subject->counterAttacks.use();
	EXPECT_EQ(creatureSupplementalStats::retaliationText(readout().retaliations), "0/1");
	subject->addNewBonus(std::make_shared<Bonus>(BonusDuration::ONE_BATTLE, BonusType::ADDITIONAL_RETALIATION,
		BonusSource::OTHER, 1, BonusSourceID()));
	EXPECT_EQ(creatureSupplementalStats::retaliationText(readout().retaliations), "1/2");
	EXPECT_EQ(creatureSupplementalStats::retaliationText(readout().retaliations), "1/2");
	subject->addNewBonus(std::make_shared<Bonus>(BonusDuration::ONE_BATTLE, BonusType::UNLIMITED_RETALIATIONS,
		BonusSource::OTHER, 1, BonusSourceID()));
	EXPECT_TRUE(readout().retaliations.unlimited);
	subject->addNewBonus(std::make_shared<Bonus>(BonusDuration::ONE_BATTLE, BonusType::NO_RETALIATION,
		BonusSource::OTHER, 1, BonusSourceID()));
	EXPECT_FALSE(readout().retaliations.unlimited);
	EXPECT_EQ(creatureSupplementalStats::retaliationText(readout().retaliations), "0");
	EXPECT_EQ(creatureSupplementalStats::retaliationText(readout(false).retaliations), "1");
}

TEST_F(CreatureSupplementalStatsTest, UniversalPhysicalCaptureCannotPoisonWarmedCombatQueries)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	for(const bool baselineFirst : {false, true})
	{
		auto * unit = addStack(BattleSide::ATTACKER, creatureByName("core:skeleton"), BattleHex(6, baselineFirst ? 4 : 5), 60);
		ASSERT_NE(unit, nullptr);
		const BonusSubtypeID all(BonusCustomSubtype::damageTypeAll);
		addProtection(*unit, BonusType::GENERAL_DAMAGE_REDUCTION, 20, all, BonusLimitEffect::NO_LIMIT, 0);
		addProtection(*unit, BonusType::GENERAL_DAMAGE_REDUCTION, 10, all, BonusLimitEffect::NO_LIMIT, 0);
		addProtection(*unit, BonusType::GENERAL_DAMAGE_REDUCTION, 50, all, BonusLimitEffect::ONLY_MELEE_FIGHT, 1);
		addProtection(*unit, BonusType::GENERAL_DAMAGE_REDUCTION, 40, all, BonusLimitEffect::ONLY_DISTANCE_FIGHT, 1);
		addProtection(*unit, BonusType::PHYSICAL_DAMAGE_REDUCTION_BASIS_POINTS, 1000, {}, BonusLimitEffect::NO_LIMIT, 0);
		addProtection(*unit, BonusType::PHYSICAL_DAMAGE_REDUCTION_BASIS_POINTS, 2000, {}, BonusLimitEffect::ONLY_MELEE_FIGHT, 1);
		addProtection(*unit, BonusType::PHYSICAL_DAMAGE_REDUCTION_BASIS_POINTS, 3000, {}, BonusLimitEffect::ONLY_DISTANCE_FIGHT, 1);
		unit->addNewBonus(std::make_shared<Bonus>(BonusDuration::ONE_BATTLE, BonusType::GENERAL_DAMAGE_REDUCTION,
			BonusSource::SPELL_EFFECT, 90, BonusSourceID(SpellID(SpellID::SHIELD)), all, BonusValueType::ADDITIVE_VALUE));
		DamageAttackInfo melee;
		melee.defender = unit;
		melee.physicalDamageReductionCapPercent = 80;
		auto ranged = melee;
		ranged.shooting = true;
		if(baselineFirst)
			static_cast<void>(nativeDamage::captureUniversalPhysicalProtection(*unit));
		const auto beforeMelee = nativeDamage::capturePhysicalProtection(melee, true, true);
		const auto beforeRanged = nativeDamage::capturePhysicalProtection(ranged, true, true);
		const auto base = nativeDamage::captureUniversalPhysicalProtection(*unit);
		EXPECT_EQ(base.allDamageSourceValues, std::vector<double>{30});
		EXPECT_EQ(base.physicalBasisSourceValues, std::vector<double>{1000});
		EXPECT_TRUE(base.subtypeSourceValues.empty());
		EXPECT_NEAR(nativeDamage::physicalDamageReductionFactor(melee, base), 0.63, 1e-12);
		const auto afterMelee = nativeDamage::capturePhysicalProtection(melee, true, true);
		const auto afterRanged = nativeDamage::capturePhysicalProtection(ranged, true, true);
		EXPECT_EQ(afterMelee.allDamageSourceValues, beforeMelee.allDamageSourceValues);
		EXPECT_EQ(afterMelee.physicalBasisSourceValues, beforeMelee.physicalBasisSourceValues);
		EXPECT_EQ(afterRanged.allDamageSourceValues, beforeRanged.allDamageSourceValues);
		EXPECT_EQ(afterRanged.physicalBasisSourceValues, beforeRanged.physicalBasisSourceValues);
		EXPECT_NEAR(nativeDamage::physicalDamageReductionFactor(melee, afterMelee), 0.252, 1e-12);
		EXPECT_NEAR(nativeDamage::physicalDamageReductionFactor(ranged, afterRanged), 0.2646, 1e-12);
	}
}

TEST_F(CreatureSupplementalStatsTest, UnbrokenProtectionUsesCurrentBenefitOnceAfterPhysicalCap)
{
	ASSERT_NO_FATAL_FAILURE(prepare(false, true));
	addProtection(*subject, BonusType::GENERAL_DAMAGE_REDUCTION, 100,
		BonusSubtypeID(BonusCustomSubtype::damageTypeAll), BonusLimitEffect::NO_LIMIT, 0);
	EXPECT_EQ(readout().physicalReductionBasisPoints, 8000);
	beginCombat();
	// This fixture replaces the attacker's token with slower Skeletons. Select
	// their ordinary turn explicitly instead of assuming they win initiative.
	BattleSetActiveStack activation;
	activation.battleID = BattleID(0);
	activation.stack = subject->unitId();
	activation.reason = BattleUnitTurnReason::TURN_QUEUE;
	gameHandler->sendAndApply(activation);
	ASSERT_EQ(battle()->battleGetOwner(battle()->battleActiveUnit()), PlayerColor(0));
	ASSERT_TRUE(issue(HeroCommand::CHARGE));
	EXPECT_EQ(readout().physicalReductionBasisPoints, 8400);
	auto spent = *battle()->getHeroOrderState(BattleSide::ATTACKER, HeroCommand::CHARGE);
	spent.consumedUnitIds = {subject->unitId()};
	battle()->setHeroOrderState(BattleSide::ATTACKER, spent);
	EXPECT_EQ(readout().physicalReductionBasisPoints, 8000);
}

TEST_F(CreatureSupplementalStatsTest, ArcaneBulwarkAndArmorerFollowCurrentController)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	const SecondarySkill armorer(SecondarySkill::decode(std::string(newHorizonsCombatSkills::ARMORER_SKILL_ID)));
	attackerSideHero->setSecSkillLevel(armorer, MasteryLevel::EXPERT, ChangeValueMode::ABSOLUTE);
	ASSERT_EQ(newHorizonsCombatSkills::armorerRank(attackerSideHero), MasteryLevel::EXPERT);
	const auto owner = battle()->battleGetOwner(subject);
	const auto other = battle()->otherPlayer(owner);
	subject->addNewBonus(std::make_shared<Bonus>(arcaneInspiration::activeMarker(
		{10, arcaneInspiration::BULWARK, false}, owner, battle()->getRound())));
	const int armorerPercent = newHorizonsCombatSkills::armorerReductionPercent(attackerSideHero);
	ASSERT_GT(armorerPercent, 0);
	EXPECT_EQ(readout().physicalReductionBasisPoints, 10000 - (100 - armorerPercent) * 90);
	subject->addNewBonus(std::make_shared<Bonus>(BonusDuration::ONE_BATTLE, BonusType::HYPNOTIZED,
		BonusSource::OTHER, 1, BonusSourceID()));
	ASSERT_EQ(battle()->battleGetOwner(subject), other);
	ASSERT_EQ(battle()->battleGetOwnerHero(subject), defenderSideHero);
	EXPECT_EQ(readout().physicalReductionBasisPoints, 0)
		<< "Original army hero and original-owner inspiration must not leak through control changes";
	subject->addNewBonus(std::make_shared<Bonus>(arcaneInspiration::activeMarker(
		{10, arcaneInspiration::BULWARK, false}, other, battle()->getRound())));
	EXPECT_EQ(readout().physicalReductionBasisPoints, 1000);
}

// Beta 23: the older protection and chance readout; under the Resistance rules the window shows the three Resistance rows.
TEST_F(CreatureSupplementalStatsTest, DISABLED_CommonMagicalProtectionExcludesSpellOnlySourcesAndResistanceChance)
{
	ASSERT_NO_FATAL_FAILURE(prepare(true));
	const auto randomizerState = [this]()
	{
		CMemorySerializer bytes;
		bytes.oser & *gameHandler->randomizer;
		return bytes.extractBuffer();
	};
	const auto randomBefore = randomizerState();
	const auto attackerAllowance = battle()->getSide(BattleSide::ATTACKER).heroActionAllowances;
	const auto defenderAllowance = battle()->getSide(BattleSide::DEFENDER).heroActionAllowances;
	const auto before = subject->save();
	EXPECT_EQ(readout().magicalReductionBasisPoints, 0);
	EXPECT_EQ(readout(false).magicalReductionBasisPoints, 0);
	EXPECT_EQ(readout().magicResistancePercent, 50);
	// The first allowance query latches the ordinary one-retaliation cap for
	// this round. Only this serialized cache field may change; used charges,
	// health and all other unit state must remain identical.
	auto expectedFirst = before;
	expectedFirst["state"]["counterAttacks"]["totalCache"].Integer() = 1;
	const auto afterFirst = subject->save();
	EXPECT_EQ(afterFirst, expectedFirst)
		<< "Before: " << before.toString() << "\nAfter: " << afterFirst.toString();
	const auto warmState = subject->save();
	static_cast<void>(readout());
	EXPECT_EQ(subject->save(), warmState);
	EXPECT_EQ(battle()->getSide(BattleSide::ATTACKER).heroActionAllowances, attackerAllowance);
	EXPECT_EQ(battle()->getSide(BattleSide::DEFENDER).heroActionAllowances, defenderAllowance);
	EXPECT_EQ(randomizerState(), randomBefore);
	for(const auto school : {SpellSchool::ANY, SpellSchool::FIRE})
		subject->addNewBonus(std::make_shared<Bonus>(BonusDuration::ONE_BATTLE,
			BonusType::SPELL_DAMAGE_REDUCTION, BonusSource::OTHER, 50, BonusSourceID(), BonusSubtypeID(school)));
	subject->addNewBonus(std::make_shared<Bonus>(BonusDuration::ONE_BATTLE,
		BonusType::SPELL_DAMAGE_REDUCTION_BASIS_POINTS, BonusSource::OTHER, 5000,
		BonusSourceID(), BonusSubtypeID(SpellSchool::ANY)));
	EXPECT_EQ(readout().magicalReductionBasisPoints, 0);
	// The spell value folds both ANY-school sources (50% and 50%), never Fire.
	EXPECT_EQ(readout().spellMagicalReductionBasisPoints, 7500);
	EXPECT_EQ(creatureSupplementalStats::magicalProtectionText(readout()), "75%*");
	EXPECT_EQ(readout(false).spellMagicalReductionBasisPoints, 0);
	EXPECT_EQ(creatureSupplementalStats::magicalProtectionText(readout(false)), "0%");
	const auto * spell = SpellID(SpellID::FIREBALL).toSpell();
	ASSERT_NE(spell, nullptr);
	EXPECT_FALSE(spells::collectMagicalDamageReductionSources(*spell, subject, 0, 0, true).empty());
	const auto afterAddingSources = subject->save();
	static_cast<void>(readout());
	EXPECT_EQ(subject->save(), afterAddingSources);
	EXPECT_FALSE(spells::commonMagicalProtectionBasisPoints(
		*attackerSideHero->getStackPtr(SlotID(0)), attackerSideHero, JsonNode()));
}

// Beta 23: the older protection and chance readout; under the Resistance rules the window shows the three Resistance rows.
TEST_F(CreatureSupplementalStatsTest, DISABLED_WispProtectionReducesSpellsAndAbilitiesButNotMagicalCreatureAttacks)
{
	ASSERT_NO_FATAL_FAILURE(prepare(false, false, "new-horizons:wisp"));
	// Row and card agree: the common baseline stays 0%, the spell value is 95%.
	for(const bool inBattle : {true, false})
	{
		EXPECT_EQ(readout(inBattle).magicalReductionBasisPoints, 0);
		EXPECT_EQ(readout(inBattle).spellMagicalReductionBasisPoints, 9500);
		EXPECT_EQ(creatureSupplementalStats::magicalProtectionText(readout(inBattle)), "95%*");
	}
	const auto * arrow = SpellID(SpellID::MAGIC_ARROW).toSpell();
	ASSERT_NE(arrow, nullptr);
	EXPECT_EQ(arrow->adjustRawDamage(nullptr, subject, 10000, 0, 0, 100, true, true, false), 500);
	EXPECT_EQ(newHorizonsMagicalAbilityDamage::adjustDamage(*battle(), *subject, 10000), 500);
	auto * lich = addStack(BattleSide::DEFENDER, creatureByName("core:lich"), BattleHex(10, 5), 10);
	ASSERT_NE(lich, nullptr);
	BattleAttackInfo shot(lich, subject, 0, true);
	ASSERT_FALSE(shot.physicalDamage) << "A Lich cloud is an ordinary magical creature attack";
	DamageEstimation damage;
	damage.damage.min = damage.damage.max = 10000;
	battle::applyMagicalAttackReduction(*battle(), shot, damage);
	EXPECT_EQ(damage.damage.min, 10000);
	const auto unreduced = battle()->calculateDmgRange(shot).damage;
	ASSERT_GT(unreduced.min, 0);
	// A second ANY-school source changes nothing: the attack never reads that channel.
	subject->addNewBonus(std::make_shared<Bonus>(BonusDuration::ONE_BATTLE,
		BonusType::SPELL_DAMAGE_REDUCTION_BASIS_POINTS, BonusSource::OTHER, 5000,
		BonusSourceID(), BonusSubtypeID(SpellSchool::ANY)));
	const auto again = battle()->calculateDmgRange(shot).damage;
	EXPECT_EQ(again.min, unreduced.min);
	EXPECT_EQ(again.max, unreduced.max);
	EXPECT_EQ(readout().spellMagicalReductionBasisPoints, 9500) << "The shared 95% cap still applies";
}

// Beta 23: the older protection and chance readout; under the Resistance rules the window shows the three Resistance rows.
TEST_F(CreatureSupplementalStatsTest, DISABLED_GolemProtectionShowsAsSpellOnlyInArmyAndBattle)
{
	// The inverted compatibility key core:stoneGolem is the 75% Iron Golem.
	ASSERT_NO_FATAL_FAILURE(prepare(false, false, "core:stoneGolem"));
	for(const bool inBattle : {true, false})
	{
		EXPECT_EQ(readout(inBattle).magicalReductionBasisPoints, 0);
		EXPECT_EQ(readout(inBattle).spellMagicalReductionBasisPoints, 7500);
		EXPECT_EQ(creatureSupplementalStats::magicalProtectionText(readout(inBattle)), "75%*");
	}
	const SecondarySkill warcasting(SecondarySkill::decode("new-horizons:warcasting"));
	attackerSideHero->setSecSkillLevel(warcasting, MasteryLevel::BASIC, ChangeValueMode::ABSOLUTE);
	attackerSideHero->applyPerkSelection({"new-horizons:warcasting", "new-horizons:warcasting.spellward"});
	const int spellward = newHorizonsMagicalAbilityDamage::spellwardReductionBasisPoints(attackerSideHero);
	ASSERT_GT(spellward, 0);
	// Common sources stay in both values; the spell value folds them independently.
	const int expected = 10000 - (10000 - spellward) * 2500 / 10000;
	for(const bool inBattle : {true, false})
	{
		EXPECT_EQ(readout(inBattle).magicalReductionBasisPoints, spellward);
		EXPECT_EQ(readout(inBattle).spellMagicalReductionBasisPoints, expected);
	}
}

// Beta 23: the older protection and chance readout; under the Resistance rules the window shows the three Resistance rows.
TEST_F(CreatureSupplementalStatsTest, DISABLED_CommonMagicalProtectionMatchesNativeAttackCapAndTargetPenetration)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	auto imitation = std::make_shared<Bonus>(BonusDuration::PERMANENT, BonusType::SPELL_DAMAGE_REDUCTION,
		BonusSource::OTHER, 100, BonusSourceID(), BonusSubtypeID(SpellSchool::ANY));
	imitation->stacking = "new-horizons:commandArmy.warding";
	subject->addNewBonus(imitation);
	EXPECT_EQ(readout().magicalReductionBasisPoints, 0) << "A matching key alone is not an admitted battle projection";
	// Do not let the stronger, same-key imitation suppress the real projection
	// in BonusList stacking before its duration is checked by the collector.
	subject->removeBonus(imitation);
	for(const auto * key : {"new-horizons:commandArmy.warding", "new-horizons:commandArmy.protectiveTraining"})
	{
		auto bonus = std::make_shared<Bonus>(BonusDuration::ONE_BATTLE, BonusType::SPELL_DAMAGE_REDUCTION,
			BonusSource::OTHER, 90, BonusSourceID(), BonusSubtypeID(SpellSchool::ANY));
		bonus->stacking = key;
		subject->addNewBonus(bonus);
	}
	ASSERT_EQ(commandArmyBonuses::magicalReductionBasisPoints(*subject), (std::vector<int>{9000, 9000}));
	EXPECT_EQ(readout().magicalReductionBasisPoints, 9500);
	auto * enemy = addStack(BattleSide::DEFENDER, creatureByName("core:peasant"), BattleHex(10, 5), 10);
	ASSERT_NE(enemy, nullptr);
	BattleAttackInfo attack(enemy, subject, 0, false);
	attack.physicalDamage = false;
	DamageEstimation damage;
	damage.damage.min = damage.damage.max = 10000;
	battle::applyMagicalAttackReduction(*battle(), attack, damage);
	EXPECT_EQ(damage.damage.min, 500);
	EXPECT_EQ(10000 - damage.damage.min, *readout().magicalReductionBasisPoints);
	subject->addNewBonus(std::make_shared<Bonus>(BonusDuration::ONE_BATTLE,
		BonusType::TARGET_MAGICAL_DAMAGE_REDUCTION_PENETRATION, BonusSource::OTHER, 20, BonusSourceID()));
	damage.damage.min = damage.damage.max = 10000;
	battle::applyMagicalAttackReduction(*battle(), attack, damage);
	EXPECT_EQ(damage.damage.min, 2400);
	EXPECT_EQ(readout().magicalReductionBasisPoints, 7600);
}

// Beta 23: the older protection and chance readout; under the Resistance rules the window shows the three Resistance rows.
TEST_F(CreatureSupplementalStatsTest, DISABLED_CommonSpellwardProtectionMatchesArmyAndFollowsCurrentController)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	const SecondarySkill warcasting(SecondarySkill::decode("new-horizons:warcasting"));
	attackerSideHero->setSecSkillLevel(warcasting, MasteryLevel::BASIC, ChangeValueMode::ABSOLUTE);
	attackerSideHero->applyPerkSelection({"new-horizons:warcasting", "new-horizons:warcasting.spellward"});
	const int spellward = newHorizonsMagicalAbilityDamage::spellwardReductionBasisPoints(attackerSideHero);
	ASSERT_GT(spellward, 0);
	EXPECT_EQ(readout(false).magicalReductionBasisPoints, spellward);
	EXPECT_EQ(readout().magicalReductionBasisPoints, spellward);
	const auto * spell = SpellID(SpellID::MAGIC_ARROW).toSpell();
	ASSERT_NE(spell, nullptr);
	const auto sources = spells::collectMagicalDamageReductionSources(*spell, subject, 0,
		battle()->battleGetPerkMagicalReductionBasisPoints(subject), true);
	EXPECT_EQ(spells::calculateMagicalDamageReductionBasisPoints(10000, sources, 0).damageWithPenetration,
		10000 - spellward);
	subject->addNewBonus(std::make_shared<Bonus>(BonusDuration::ONE_BATTLE,
		BonusType::HYPNOTIZED, BonusSource::OTHER, 1, BonusSourceID()));
	ASSERT_EQ(battle()->battleGetOwnerHero(subject), defenderSideHero);
	EXPECT_EQ(readout().magicalReductionBasisPoints, 0);
	EXPECT_EQ(readout(false).magicalReductionBasisPoints, spellward);
}

// Beta 23: the older protection and chance readout; under the Resistance rules the window shows the three Resistance rows.
TEST_F(CreatureSupplementalStatsTest, DISABLED_CommonMagicalOrderProtectionIsAppliedOnceAndExpiresWithBenefit)
{
	ASSERT_NO_FATAL_FAILURE(prepare(false, true));
	EXPECT_EQ(readout().magicalReductionBasisPoints, 0);
	beginCombat();
	BattleSetActiveStack activation;
	activation.battleID = BattleID(0);
	activation.stack = subject->unitId();
	activation.reason = BattleUnitTurnReason::TURN_QUEUE;
	gameHandler->sendAndApply(activation);
	ASSERT_TRUE(issue(HeroCommand::CHARGE));
	ASSERT_TRUE(newHorizonsCommand::unbrokenRanks(*battle(), subject));
	EXPECT_EQ(readout().magicalReductionBasisPoints, 2000);
	EXPECT_EQ(readout(false).magicalReductionBasisPoints, 0);
	auto spent = *battle()->getHeroOrderState(BattleSide::ATTACKER, HeroCommand::CHARGE);
	spent.consumedUnitIds = {subject->unitId()};
	battle()->setHeroOrderState(BattleSide::ATTACKER, spent);
	EXPECT_EQ(readout().magicalReductionBasisPoints, 0);
}
