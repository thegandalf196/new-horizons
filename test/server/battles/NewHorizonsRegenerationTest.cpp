/*
 * NewHorizonsRegenerationTest.cpp, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#include "StdInc.h"
#include "BattleTestFixture.h"
#include "../../SpellPointTestUtils.h"
#include "../../../lib/GameConstants.h"
#include "../../../lib/battle/BattleAction.h"
#include "../../../lib/bonuses/Bonus.h"
#include "../../../lib/modding/CModHandler.h"
#include "../../../lib/networkPacks/PacksForClientBattle.h"
#include "../../../lib/spells/CSpell.h"
#include "../../../lib/spells/NewHorizonsMagic.h"
#include "../../../lib/spells/ISpellMechanics.h"
#include "../../../lib/entities/hero/NewHorizonsHerbalSurgeon.h"
#include "../../../lib/spells/Problem.h"
#include "../../../server/CGameHandler.h"
#include "../../../server/battles/BattleProcessor.h"

namespace
{
SpellID regenerationSpell()
{
	return SpellID(SpellID::decode(std::string(newHorizonsMagic::NATURE_REGENERATION_SPELL)));
}

// Supply reflection mode through the cast interface while copying its frozen context.
class ReflectedRegenerationCast final : public spells::BattleCast
{
public:
	explicit ReflectedRegenerationCast(const spells::BattleCast & original)
		: spells::BattleCast(original)
	{
	}

	spells::Mode getMode() const override { return spells::Mode::MAGIC_MIRROR; }
};

class NewHorizonsRegenerationBattleTest : public BattleTestFixture
{
protected:
	bool verdish = false;
	bool herbalPolicy = false;
	bool legacyMagic = false;
	CStack * target = nullptr;
	CStack * enemy = nullptr;

	void SetUp() override
	{
		BattleTestFixture::SetUp();
		if(!vstd::contains(LIBRARY->modh->getActiveMods(), GameConstants::NEW_HORIZONS_MOD_SCOPE))
			GTEST_SKIP() << "Requires the New Horizons content module";
	}

	void mapLoaded(CMap * map) override
	{
		BattleTestFixture::mapLoaded(map);
		auto rules = JsonNode(JsonPath::builtin("config/newHorizonsHeroes"));
		rules.setOverrideFlag(true);
		if(legacyMagic)
			rules["startingSkills"].Struct().erase("startingBookReplacements");
		if(herbalPolicy)
		{
			auto & table = rules["recoverySpecialties"];
			table["version"].Integer() = 1;
			for(const auto key : {"tentPercentPerLevel", "regenerationPercentPerLevel"})
				table["herbalSurgeon"][key].Integer() = 5;
			for(const auto key : {"tentMaximumPercent", "regenerationMaximumPercent"})
				table["herbalSurgeon"][key].Integer() = 100;
		}
		else if(rules["recoverySpecialties"].isStruct())
			rules["recoverySpecialties"].Struct().erase("herbalSurgeon");
		map->overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS, rules);
		map->overrideGameSetting(EGameSettings::MAGIC_NEW_HORIZONS,
			legacyMagic ? JsonNode() : JsonNode(JsonPath::builtin("config/newHorizonsMagic")));
		map->overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS_PERKS,
			JsonNode(JsonPath::builtin("config/newHorizonsPerks")));
	}

	void prepare(const int spellPower = 40, const int natureRank = MasteryLevel::BASIC,
		const bool herbalist = false, const bool armyTarget = false)
	{
		startGame();
		if(verdish)
		{
			attackerSideHero->setHeroType(HeroTypeID(HeroTypeID::decode("core:verdish")));
			attackerSideHero->level = 20;
		}
		const auto natureSkill = SecondarySkill::decode(std::string(newHorizonsMagic::NATURE_MAGIC_SKILL));
		ASSERT_GE(natureSkill, 0);
		attackerSideHero->setSecSkillLevel(SecondarySkill(natureSkill), natureRank, ChangeValueMode::ABSOLUTE);
		if(herbalist)
		{
			const auto skillId = std::string(newHorizonsMagic::NATURE_MAGIC_SKILL);
			const auto perkId = std::string(newHorizonsMagic::NATURE_HERBALIST);
			attackerSideHero->applyPerkSelection({skillId, perkId});
			ASSERT_TRUE(attackerSideHero->hasActivePerk(skillId, perkId));
		}
		giveArtifact(attackerSideHero, ArtifactID::SPELLBOOK, ArtifactPosition::SPELLBOOK);
		attackerSideHero->addSpellToSpellbook(regenerationSpell());
		attackerSideHero->setPrimarySkill(PrimarySkill::SPELL_POWER, spellPower, ChangeValueMode::ABSOLUTE);
		setTestSpellPointTotal(attackerSideHero, 100);
		// Stacks added during combat occupy the summoned slot, and Cure's rules
		// let a temporary stack heal only wounds. Casualty restoration needs an
		// original army stack, so that target is deployed from slot 0.
		if(armyTarget)
			ASSERT_TRUE(attackerSideHero->setCreature(SlotID(0), creatureByName("core:pikeman"), 100));
		startBattle();
		const CStack * kept = nullptr;
		for(const auto & stack : battle()->stacks)
			if(armyTarget && stack->unitSide() == BattleSide::ATTACKER && stack->unitSlot() == SlotID(0))
				kept = stack.get();
		removeDeployedUnits(kept);
		target = kept ? battle()->getStack(kept->unitId())
			: addStack(BattleSide::ATTACKER, creatureByName("core:pikeman"), BattleHex(leftHex), 100);
		enemy = addStack(BattleSide::DEFENDER, creatureByName("core:peasant"), BattleHex(rightHex), 1);
		ASSERT_NE(target, nullptr);
		ASSERT_NE(enemy, nullptr);
		beginCombat();
	}

	void removeDeployedUnits(const CStack * kept = nullptr)
	{
		BattleUnitsChanged remove;
		remove.battleID = BattleID(0);
		for(const auto * unit : battle()->battleGetAllUnits(false))
			if(!kept || unit->unitId() != kept->unitId())
				remove.changedStacks.emplace_back(unit->unitId(), UnitChanges::EOperation::REMOVE);
		gameHandler->sendAndApply(remove);
	}

	void injure(CStack * stack, int64_t amount)
	{
		auto state = stack->acquireState();
		state->damage(amount);
		UnitChanges update(stack->unitId(), UnitChanges::EOperation::UPDATE);
		update.data = state->save();
		update.healthDelta = -amount;
		BattleUnitsChanged changed;
		changed.battleID = BattleID(0);
		changed.changedStacks.push_back(std::move(update));
		gameHandler->sendAndApply(changed);
	}

	int64_t heal(CStack * stack, int64_t amount)
	{
		auto state = stack->acquireState();
		const int64_t requested = amount;
		const int64_t restored = state->heal(amount, EHealLevel::HEAL, EHealPower::PERMANENT).healedHealthPoints;
		UnitChanges update(stack->unitId(), UnitChanges::EOperation::UPDATE);
		update.data = state->save();
		update.healthDelta = restored;
		BattleUnitsChanged changed;
		changed.battleID = BattleID(0);
		changed.changedStacks.push_back(std::move(update));
		gameHandler->sendAndApply(changed);
		EXPECT_LE(restored, requested);
		return restored;
	}

	bool advanceUntilNextActivation(const CStack * stack)
	{
		for(int attempt = 0; attempt < 32; ++attempt)
		{
			const auto * active = battle()->battleActiveUnit();
			if(!active)
				return false;
			const auto player = battle()->sideToPlayer(active->unitSide());
			const auto action = BattleAction::makeDefend(active);
			if(!gameHandler->battles->makePlayerBattleAction(BattleID(0), player, action))
				return false;
			if(battle()->battleActiveUnit() == stack)
				return true;
		}
		return false;
	}

	bool castRegeneration(const CStack * stack)
	{
		return castOn(attackerSideHero, regenerationSpell(), stack);
	}

	void applyState(const CStack * stack, std::shared_ptr<battle::CUnitState> state, int64_t healthDelta = 0)
	{
		UnitChanges update(stack->unitId(), UnitChanges::EOperation::UPDATE);
		update.data = state->save();
		update.healthDelta = healthDelta;
		BattleUnitsChanged changed;
		changed.battleID = BattleID(0);
		changed.changedStacks.push_back(std::move(update));
		gameHandler->sendAndApply(changed);
	}
};
}

TEST_F(NewHorizonsRegenerationBattleTest, RealCastSnapshotsSavedSchoolRankAndHerbalistRate)
{
	prepare(40, MasteryLevel::BASIC, true);
	ASSERT_TRUE(castRegeneration(target));
	const SpellID spell = regenerationSpell();
	const auto markerSelector = Selector::source(BonusSource::SPELL_EFFECT, BonusSourceID(spell))
		.And(Selector::type()(BonusType::HP_REGENERATION));
	ASSERT_TRUE(target->hasBonus(markerSelector));
	EXPECT_EQ(target->valOfBonuses(BonusType::HP_REGENERATION), 0)
		<< "the legacy per-turn passive path must not heal in addition to the activation effect";
	EXPECT_EQ(target->regenerationRateMillionths, 419'000);
	EXPECT_EQ(target->regenerationPendingMicroHealth, 0);
}

TEST_F(NewHorizonsRegenerationBattleTest, BasicSchoolAndSpellcraftScaleOnlyTheSpellPowerRateTerm)
{
	prepare(40, MasteryLevel::BASIC, false);
	const SecondarySkill spellcraft(SecondarySkill::decode("new-horizons:spellcraft"));
	attackerSideHero->setSecSkillLevel(spellcraft, MasteryLevel::BASIC, ChangeValueMode::ABSOLUTE);
	ASSERT_TRUE(castRegeneration(target));

	EXPECT_EQ(newHorizonsMagic::spellPowerCoefficientBasisPoints(
		battle()->getMagicRules(), attackerSideHero, regenerationSpell()), 12650);
	EXPECT_EQ(target->regenerationRateMillionths, 325'900)
		<< "The 250,000 base rate remains fixed; only 15 × Spell Power uses 126.5%";
}

TEST_F(NewHorizonsRegenerationBattleTest, RecastRetainsMarksAndNextActivationHealsOnlyCurrentWounds)
{
	prepare(40, MasteryLevel::BASIC, true);
	ASSERT_TRUE(castRegeneration(target));
	// A hero receives only one ordinary spell action per round. Cross the round
	// boundary before testing a recast, with no pending marks yet, so the target
	// can take its intervening activation without consuming the marks under test.
	endRound();
	const int32_t livingCountBeforeDamage = target->getCount();
	for(int hit = 0; hit < 4; ++hit)
		injure(target, 1);
	EXPECT_EQ(target->regenerationPendingMicroHealth, INT64_C(1676000));
	EXPECT_EQ(target->regenerationProjectedHeal(), 1);

	ASSERT_TRUE(castRegeneration(target));
	EXPECT_EQ(target->regenerationPendingMicroHealth, INT64_C(1676000))
		<< "refreshing the duration must retain already-marked health without duplicating it";
	const auto markerSelector = Selector::source(BonusSource::SPELL_EFFECT,
		BonusSourceID(regenerationSpell())).And(Selector::type()(BonusType::HP_REGENERATION));
	EXPECT_EQ(target->getBonuses(markerSelector)->size(), 1u);

	EXPECT_EQ(heal(target, 3), 3);
	EXPECT_EQ(target->getFirstHPleft(), target->getMaxHealth() - 1);
	EXPECT_EQ(target->regenerationProjectedHeal(), 1)
		<< "pending marks larger than the remaining wound cannot over-heal the survivor";
	const int64_t availableBeforeActivation = target->getAvailableHealth();
	ASSERT_TRUE(advanceUntilNextActivation(target));
	EXPECT_EQ(target->getAvailableHealth(), availableBeforeActivation + 1);
	EXPECT_EQ(target->getCount(), livingCountBeforeDamage);
	EXPECT_EQ(target->regenerationPendingMicroHealth, 0);
	EXPECT_TRUE(std::ranges::any_of(server.battleLogLines, [](const std::string & line)
	{
		return line.find("Regeneration restores") != std::string::npos;
	}));
}

TEST_F(NewHorizonsRegenerationBattleTest, KillAndWoundInOneHitMarksBothAndRestoresWoundsThenCasualties)
{
	prepare(200, MasteryLevel::BASIC, false, true);
	ASSERT_TRUE(castRegeneration(target));
	ASSERT_EQ(target->regenerationRateMillionths, newHorizonsMagic::REGENERATION_MAX_RATE_MILLIONTHS);
	const int32_t initialCount = target->getCount();
	const int64_t maximumHealth = target->getMaxHealth();
	ASSERT_GE(maximumHealth, 5);

	// One hit kills three creatures and wounds the new top survivor by 4 HP.
	const int64_t lost = 3 * maximumHealth + 4;
	injure(target, lost);
	ASSERT_EQ(target->getCount(), initialCount - 3);
	ASSERT_EQ(target->getFirstHPleft(), maximumHealth - 4);
	EXPECT_EQ(target->regenerationPendingMicroHealth, lost * newHorizonsMagic::REGENERATION_MAX_RATE_MILLIONTHS)
		<< "HP lost with casualties is marked as well as the survivor's wound";
	const int64_t pool = lost / 2;
	EXPECT_EQ(target->regenerationProjectedHeal(), pool);

	const int64_t availableBefore = target->getAvailableHealth();
	ASSERT_TRUE(advanceUntilNextActivation(target));
	EXPECT_EQ(target->getAvailableHealth(), availableBefore + pool);
	EXPECT_EQ(target->getCount(), static_cast<int32_t>((availableBefore + pool + maximumHealth - 1) / maximumHealth));
	EXPECT_GT(target->getCount(), initialCount - 3) << "the pool left after the wound restores casualties";
	EXPECT_EQ(target->getHealth().getResurrected(), 0) << "restored casualties are permanent";
	EXPECT_EQ(target->regenerationPendingMicroHealth, 0);
	EXPECT_TRUE(std::ranges::any_of(server.battleLogLines, [](const std::string & line)
	{
		return line.find("Regeneration restores") != std::string::npos
			&& line.find("Creatures restored: ") != std::string::npos;
	}));
}

TEST_F(NewHorizonsRegenerationBattleTest, MarksSurviveTheMarkedCreaturesDeathAfterTheEffectExpires)
{
	prepare(40, MasteryLevel::BASIC, false, true);
	ASSERT_TRUE(castRegeneration(target));
	const int32_t initialCount = target->getCount();
	const int64_t maximumHealth = target->getMaxHealth();
	ASSERT_GE(maximumHealth, 3);

	// Mark the old top creature's wounds, then let the effect expire before a
	// later hit kills it and spills one point of damage onto the next creature.
	injure(target, maximumHealth - 2);
	const int64_t pending = target->regenerationPendingMicroHealth;
	ASSERT_EQ(pending, (maximumHealth - 2) * 319'000);
	const auto markerSelector = Selector::source(BonusSource::SPELL_EFFECT,
		BonusSourceID(regenerationSpell())).And(Selector::type()(BonusType::HP_REGENERATION));
	target->removeBonusesRecursive(markerSelector);
	ASSERT_FALSE(target->hasBonus(markerSelector));

	injure(target, 3);
	ASSERT_EQ(target->getCount(), initialCount - 1);
	EXPECT_EQ(target->getFirstHPleft(), maximumHealth - 1);
	EXPECT_EQ(target->regenerationPendingMicroHealth, pending)
		<< "the unmarked hit adds nothing, and the death keeps the marks it already earned";
	const int64_t pool = pending / newHorizonsMagic::REGENERATION_MARK_SCALE;
	EXPECT_EQ(target->regenerationProjectedHeal(), pool);

	const int64_t survivingHealth = target->getAvailableHealth();
	ASSERT_TRUE(advanceUntilNextActivation(target));
	EXPECT_EQ(target->getAvailableHealth(), survivingHealth + pool);
	EXPECT_EQ(target->getCount(), static_cast<int32_t>((survivingHealth + pool + maximumHealth - 1) / maximumHealth));
	EXPECT_EQ(target->regenerationPendingMicroHealth, 0);
}

TEST_F(NewHorizonsRegenerationBattleTest, BattleStartCountCapsCasualtyRestoration)
{
	prepare(200, MasteryLevel::BASIC, false, true);
	ASSERT_TRUE(castRegeneration(target));
	const int32_t initialCount = target->getCount();
	ASSERT_EQ(initialCount, target->unitBaseAmount());
	const int64_t maximumHealth = target->getMaxHealth();
	injure(target, 3 * maximumHealth);
	ASSERT_EQ(target->getCount(), initialCount - 3);
	ASSERT_EQ(target->regenerationPendingMicroHealth,
		3 * maximumHealth * newHorizonsMagic::REGENERATION_MAX_RATE_MILLIONTHS);

	// Another source restores two of the three casualties first.
	auto state = target->acquireState();
	int64_t restored = 2 * maximumHealth;
	ASSERT_EQ(state->heal(restored, EHealLevel::RESURRECT, EHealPower::PERMANENT).resurrectedCount, 2);
	applyState(target, state, restored);
	ASSERT_EQ(target->getCount(), initialCount - 1);
	EXPECT_EQ(target->regenerationProjectedHeal(), maximumHealth)
		<< "the pool of 1.5 creatures restores only the one remaining casualty";

	ASSERT_TRUE(advanceUntilNextActivation(target));
	EXPECT_EQ(target->getCount(), initialCount);
	EXPECT_EQ(target->getAvailableHealth(), initialCount * maximumHealth);
	EXPECT_EQ(target->regenerationPendingMicroHealth, 0)
		<< "health beyond the battle-start count is lost, not carried over";
}

TEST_F(NewHorizonsRegenerationBattleTest, SummonedStacksOnlyHealWounds)
{
	prepare(200);
	ASSERT_TRUE(castRegeneration(target));
	ASSERT_TRUE(target->isSummoned()) << "a stack added during combat is a temporary (summoned-slot) ally";
	const int32_t initialCount = target->getCount();
	const int64_t maximumHealth = target->getMaxHealth();
	ASSERT_GE(maximumHealth, 4);

	injure(target, 2 * maximumHealth + 3);
	ASSERT_EQ(target->getCount(), initialCount - 2);
	ASSERT_GT(target->regenerationPendingMicroHealth / newHorizonsMagic::REGENERATION_MARK_SCALE, 3);
	EXPECT_EQ(target->regenerationProjectedHeal(), 3)
		<< "Cure's rule: a temporary stack recovers wounds but never gains survivors";

	const int64_t availableBefore = target->getAvailableHealth();
	ASSERT_TRUE(advanceUntilNextActivation(target));
	EXPECT_EQ(target->getAvailableHealth(), availableBefore + 3);
	EXPECT_EQ(target->getCount(), initialCount - 2);
	EXPECT_EQ(target->regenerationPendingMicroHealth, 0);
}

TEST_F(NewHorizonsRegenerationBattleTest, OneBattleCreaturesStayTemporary)
{
	prepare(200, MasteryLevel::BASIC, false, true);
	const int32_t initialCount = target->getCount();
	const int64_t maximumHealth = target->getMaxHealth();
	ASSERT_GE(maximumHealth, 3);
	injure(target, 5 * maximumHealth);
	auto state = target->acquireState();
	int64_t raised = 3 * maximumHealth;
	ASSERT_EQ(state->heal(raised, EHealLevel::RESURRECT, EHealPower::ONE_BATTLE).resurrectedCount, 3);
	applyState(target, state, raised);
	ASSERT_EQ(target->getCount(), initialCount - 2);
	ASSERT_EQ(target->getHealth().getResurrected(), 3);

	ASSERT_TRUE(castRegeneration(target));
	// One-battle creatures fall first: one of the three dies, the next is wounded.
	injure(target, maximumHealth + 2);
	ASSERT_EQ(target->getCount(), initialCount - 3);
	ASSERT_EQ(target->getHealth().getResurrected(), 2);
	const int64_t pool = target->regenerationProjectedHeal();
	ASSERT_GT(pool, 2);

	const int64_t availableBefore = target->getAvailableHealth();
	ASSERT_TRUE(advanceUntilNextActivation(target));
	EXPECT_EQ(target->getAvailableHealth(), availableBefore + pool);
	EXPECT_EQ(target->getHealth().getResurrected(), 2)
		<< "permanent restoration neither converts nor adds one-battle creatures";
	EXPECT_EQ(target->regenerationPendingMicroHealth, 0);
}

TEST_F(NewHorizonsRegenerationBattleTest, DestroyedStackKeepsNothingAndOverkillMarksNothing)
{
	prepare(200, MasteryLevel::BASIC, false, true);
	auto * survivor = addStack(BattleSide::ATTACKER, creatureByName("core:pikeman"), BattleHex(4, 8), 1);
	ASSERT_NE(survivor, nullptr);
	ASSERT_TRUE(castRegeneration(target));
	injure(target, target->getMaxHealth() + 1);
	ASSERT_GT(target->regenerationPendingMicroHealth, 0);

	injure(target, target->getAvailableHealth() + 1000);
	EXPECT_FALSE(target->alive());
	EXPECT_EQ(target->regenerationPendingMicroHealth, 0)
		<< "a fully destroyed stack keeps no marks, and damage beyond its HP adds none";
	EXPECT_EQ(target->regenerationRateMillionths, 0);
	EXPECT_EQ(target->regenerationProjectedHeal(), 0);
}

TEST_F(NewHorizonsRegenerationBattleTest, RejectsEnemyAndUndeadStacks)
{
	prepare();
	auto * undead = addStack(BattleSide::ATTACKER, creatureByName("core:skeleton"), BattleHex(4, 4), 3);
	ASSERT_NE(undead, nullptr);
	EXPECT_FALSE(castRegeneration(enemy));
	EXPECT_FALSE(castRegeneration(undead));
}

TEST_F(NewHorizonsRegenerationBattleTest, StateRoundTripPreservesFixedPointAccumulator)
{
	prepare();
	ASSERT_TRUE(castRegeneration(target));
	injure(target, 3);
	const auto saved = target->save();
	auto restored = target->acquireState();
	restored->load(saved);
	EXPECT_EQ(restored->regenerationRateMillionths, 319'000);
	EXPECT_EQ(restored->regenerationPendingMicroHealth, INT64_C(957000));
	EXPECT_EQ(restored->regenerationProjectedHeal(), 0);
}

TEST_F(NewHorizonsRegenerationBattleTest, VerdishActualRegenerationScalesOnlyPowerRateAndKeepsHerbalistFlat)
{
	verdish = herbalPolicy = true;
	prepare(40, MasteryLevel::BASIC, true);
	ASSERT_TRUE(castRegeneration(target));
	EXPECT_EQ(target->regenerationRateMillionths, 488000); // 25% + 6.9%*2 + 10pp.
	EXPECT_EQ(target->regenerationPendingMicroHealth, 0);
	EXPECT_FALSE(attackerSideHero->hasActivePerk("new-horizons:natureMagic", "new-horizons:natureMagic.verdantCommunion"));
}
TEST_F(NewHorizonsRegenerationBattleTest, VerdishZeroPowerDoesNotIncreaseFixedRate)
{
	verdish = herbalPolicy = true;
	prepare(0, MasteryLevel::BASIC, false);
	ASSERT_TRUE(castRegeneration(target));
	EXPECT_EQ(target->regenerationRateMillionths, 250000);
}
TEST_F(NewHorizonsRegenerationBattleTest, VerdishRecastChangesFutureRateWithoutRescalingSavedMarksOrResurrecting)
{
	verdish = herbalPolicy = true;
	prepare(40, MasteryLevel::BASIC, true);
	ASSERT_TRUE(castRegeneration(target));
	endRound();
	injure(target, 3);
	ASSERT_EQ(target->regenerationPendingMicroHealth, INT64_C(1464000));
	attackerSideHero->level = 1;
	ASSERT_TRUE(castRegeneration(target));
	EXPECT_EQ(target->regenerationRateMillionths, 422450);
	EXPECT_EQ(target->regenerationPendingMicroHealth, INT64_C(1464000));
	auto loaded = target->acquireState();
	loaded->load(target->save());
	EXPECT_EQ(loaded->regenerationRateMillionths, 422450);
	EXPECT_EQ(loaded->regenerationPendingMicroHealth, INT64_C(1464000));
	const auto count = target->getCount();
	const auto health = target->getAvailableHealth();
	ASSERT_TRUE(advanceUntilNextActivation(target));
	EXPECT_EQ(target->getAvailableHealth(), health + 1);
	EXPECT_EQ(target->getCount(), count);
	EXPECT_EQ(target->regenerationPendingMicroHealth, 0);
}
TEST_F(NewHorizonsRegenerationBattleTest, VerdishOriginalContextCopiesFrozenFactorAndExplicitZeroNeverRecaptures)
{
	verdish = herbalPolicy = true;
	prepare(40, MasteryLevel::BASIC, false);
	spells::BattleCast original(battle(), attackerSideHero, spells::Mode::HERO, regenerationSpell().toSpell());
	ASSERT_EQ(original.getHerbalSurgeonRegenerationPercent(), std::optional<int32_t>(100));
	attackerSideHero->level = 1;
	auto copy = original;
	EXPECT_EQ(copy.mechanicsForTarget({spells::Destination(target)})->getHerbalSurgeonRegenerationPercent(), 100);
	ReflectedRegenerationCast reflected(copy);
	auto reflectedMechanics = regenerationSpell().toSpell()->battleMechanics(&reflected);
	ASSERT_NE(reflectedMechanics, nullptr);
	EXPECT_TRUE(reflectedMechanics->isMagicMirror());
	EXPECT_EQ(reflectedMechanics->getHerbalSurgeonRegenerationPercent(), 100);
	spells::BattleCast mirror(battle(), attackerSideHero, spells::Mode::MAGIC_MIRROR, regenerationSpell().toSpell());
	EXPECT_EQ(mirror.mechanicsForTarget({spells::Destination(target)})->getHerbalSurgeonRegenerationPercent(), 0);
	spells::BattleCast passive(battle(), attackerSideHero, spells::Mode::PASSIVE, regenerationSpell().toSpell());
	EXPECT_EQ(passive.mechanicsForTarget({spells::Destination(target)})->getHerbalSurgeonRegenerationPercent(), 0);
	attackerSideHero->setHeroType(HeroTypeID(HeroTypeID::decode("core:christian")));
	spells::BattleCast empty(battle(), attackerSideHero, spells::Mode::HERO, regenerationSpell().toSpell());
	attackerSideHero->setHeroType(HeroTypeID(HeroTypeID::decode("core:verdish")));
	EXPECT_EQ(empty.mechanicsForTarget({spells::Destination(target)})->getHerbalSurgeonRegenerationPercent(), 0);
}
TEST_F(NewHorizonsRegenerationBattleTest, VerdishAbsentPolicyKeepsOrdinaryRateAndDeadTargetsStayIllegal)
{
	verdish = true;
	prepare(40, MasteryLevel::BASIC, false);
	ASSERT_TRUE(castRegeneration(target));
	EXPECT_EQ(target->regenerationRateMillionths, 319000);
	auto * survivor = addStack(BattleSide::ATTACKER, creatureByName("core:pikeman"), BattleHex(4, 8), 1);
	ASSERT_NE(survivor, nullptr);
	injure(target, target->getAvailableHealth());
	EXPECT_FALSE(target->alive());
	EXPECT_EQ(target->regenerationPendingMicroHealth, 0);
	EXPECT_FALSE(castRegeneration(target));
}

TEST_F(NewHorizonsRegenerationBattleTest, VerdishLegacyMagicCapturesNoRegenerationRider)
{
	verdish = herbalPolicy = legacyMagic = true;
	prepare(40, MasteryLevel::BASIC, false);
	spells::BattleCast original(battle(), attackerSideHero, spells::Mode::HERO, regenerationSpell().toSpell());
	EXPECT_EQ(original.getHerbalSurgeonRegenerationPercent(), std::optional<int32_t>(0));
	EXPECT_EQ(newHorizonsHeroes::herbalSurgeonRegenerationPercent(attackerSideHero), 100);
}
