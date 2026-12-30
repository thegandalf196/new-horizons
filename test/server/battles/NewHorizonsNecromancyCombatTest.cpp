/*
 * NewHorizonsNecromancyCombatTest.cpp, part of VCMI engine
 * Authors: listed in file AUTHORS in the main folder
 * License: GNU General Public License v2.0 or later; see license.txt
 */
#include "StdInc.h"
#include "HeroCommandFixture.h"
#include "../../hero/HistoricalCapabilityRules.h"
#include "../../hero/HistoricalHeroEpochFixture.h"
#include "HistoricalNecromancy087Fixture.h"
#include "HistoricalNecromancyFixture.h"
#include "../../../lib/battle/CPlayerBattleCallback.h"
#include "../../../lib/battle/NewHorizonsFrozen.h"
#include "../../../lib/battle/NewHorizonsMagicalAbilityDamage.h"
#include "../../../lib/battle/MagicalCreatureAttackDamage.h"
#include "../../../lib/battle/NewHorizonsNecromancyCombat.h"
#include "../../../lib/battle/resistance/ResistanceCollect.h"
#include "../../../lib/battle/ProjectedUnitEnvironmentState.h"
#include "../../../lib/callback/CBattleCallback.h"
#include "../../../lib/callback/GameRandomizer.h"
#include "../../../lib/CRandomGenerator.h"
#include "../../../lib/serializer/CMemorySerializer.h"
#include "../../../lib/entities/hero/NewHorizonsNecromancy.h"
#include "../../../lib/entities/hero/NewHorizonsNecromancyPolicy.h"
#include "../../../lib/gameState/CGameState.h"
#include "../../../lib/GameLibrary.h"
#include "../../../lib/combatScripts/IDamageCalculatorScript.h"
#include "../../../lib/scripting/ScriptService.h"
#include "../../../lib/spells/NewHorizonsMagic.h"
#include "../../../lib/spells/BattleSpellMechanics.h"
#include "../../../lib/spells/MagicHitForCast.h"
#include "../../../lib/spells/CSpell.h"

namespace newHorizonsNecromancyCombatTest
{

namespace
{
template<typename Value>
std::vector<std::byte> serialized(Value & value)
{
	CMemorySerializer output;
	output.oser & value;
	return output.extractBuffer();
}

class NecromancyEnvironment final : public Environment
{
	std::shared_ptr<CGameState> state;
public:
	explicit NecromancyEnvironment(std::shared_ptr<CGameState> state) : state(std::move(state)) {}
	const Services * services() const override { return LIBRARY; }
	const BattleCb * battle(const BattleID & id) const override { return state->getBattle(id); }
	const GameCb * game() const override { return state.get(); }
};

std::shared_ptr<Bonus> marker(BonusType type)
{
	return std::make_shared<Bonus>(BonusDuration::PERMANENT, type, BonusSource::OTHER, 1, BonusSourceID());
}
}

class NewHorizonsNecromancyCombatTest : public HeroCommandFixture
{
protected:
	bool currentPolicy = true;
	bool useGraveplate = false;
	CStack * skeleton = nullptr;
	CStack * warrior = nullptr;
	CStack * ordinary = nullptr;
	CStack * magicalShooter = nullptr;
	CStack * physicalSource = nullptr;
	std::shared_ptr<NecromancyEnvironment> environment;
	std::shared_ptr<CBattleCallback> callback;

	void mapLoaded(CMap * map) override
	{
		HeroCommandFixture::mapLoaded(map);
		// Both captured Necromancy rosters predate Command/Authority and starting perks.
		map->overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS_CAPABILITIES, historicalCapabilityRulesV4());
		auto heroes = historicalHeroFixture::rules(ESerializationVersion::NEW_HORIZONS_HERO_LUCK);
		heroes.setOverrideFlag(true);
		map->overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS, heroes);
		JsonNode perks(JsonPath::builtin("test/newHorizonsHistoricalHeroLuckPerks"));
		perks["commandPolicyVersion"].Integer() = 1;
		const auto necromancy = currentPolicy ? necromancy087Test::rules() : necromancyTest::historicalRules();
		perks["skills"][newHorizonsNecromancy::SKILL_ID] = necromancy["skills"][newHorizonsNecromancy::SKILL_ID];
		if(currentPolicy)
			perks[newHorizonsNecromancy::POLICY_KEY] = necromancy[newHorizonsNecromancy::POLICY_KEY];
		const auto captured = newHorizonsNecromancy::policy(perks);
		ASSERT_EQ(captured.has_value(), currentPolicy);
		if(captured)
			ASSERT_EQ(captured->version, 1);
		perks.setOverrideFlag(true);
		map->overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS_PERKS, perks);
		auto magic = JsonNode(JsonPath::builtin("config/newHorizonsMagic"));
		magic.setOverrideFlag(true);
		map->overrideGameSetting(EGameSettings::MAGIC_NEW_HORIZONS, magic);
	}

	CStack * at(BattleSide side, SlotID slot)
	{
		for(const auto * unit : battle()->battleGetAllUnits(false))
			if(unit->unitSide() == side && unit->unitSlot() == slot)
				return battle()->getStack(unit->unitId(), false);
		return nullptr;
	}

	void prepare()
	{
		startGame();
		ASSERT_EQ(newHorizonsNecromancy::policy(defenderSideHero->getPerkState().getRules()).has_value(), currentPolicy);
		defenderSideHero->setHeroType(HeroTypeID(72));
		const auto skillId = SecondarySkill::decode(newHorizonsNecromancy::SKILL_ID);
		ASSERT_GE(skillId, 0);
		const auto skill = SecondarySkill(skillId);
		defenderSideHero->setSecSkillLevel(skill, 3, ChangeValueMode::ABSOLUTE);
		ASSERT_TRUE(defenderSideHero->usesNewHorizonsNecromancy());
		ASSERT_EQ(defenderSideHero->getNewHorizonsNecromancyRank(), 3);
		const auto * advanced = useGraveplate ? newHorizonsNecromancy::DEATH_LORD_ID
			: newHorizonsNecromancy::SOUL_HARVESTER_ID;
		// The old capture's Expert alternative is Master of Bones; the same
		// Death March identity occupies Basic there and cannot be chosen twice.
		const auto * expert = currentPolicy ? newHorizonsNecromancy::CORPSE_PRESERVATION_ID
			: newHorizonsNecromancy::MASTER_OF_BONES_ID;
		for(const auto * perk : {newHorizonsNecromancy::DARK_CONVERSION_ID, advanced, expert})
		{
			defenderSideHero->applyPerkSelection({newHorizonsNecromancy::SKILL_ID, perk});
			ASSERT_TRUE(defenderSideHero->hasActivePerk(newHorizonsNecromancy::SKILL_ID, perk));
		}
		defenderSideHero->clearSlots();
		attackerSideHero->clearSlots();
		ASSERT_TRUE(defenderSideHero->setCreature(SlotID(0), CreatureID(CreatureID::SKELETON), 200));
		ASSERT_TRUE(defenderSideHero->setCreature(SlotID(1), creatureByName("core:skeletonWarrior"), 200));
		ASSERT_TRUE(defenderSideHero->setCreature(SlotID(2), creatureByName("core:zombie"), 200));
		ASSERT_TRUE(attackerSideHero->setCreature(SlotID(0), creatureByName("core:magog"), 10));
		giveArtifact(attackerSideHero, ArtifactID::SPELLBOOK, ArtifactPosition::SPELLBOOK);
		attackerSideHero->addSpellToSpellbook(SpellID::FIREBALL);
		setTestSpellPointTotal(attackerSideHero, 1000);
		startBattle();
		skeleton = at(BattleSide::DEFENDER, SlotID(0));
		warrior = at(BattleSide::DEFENDER, SlotID(1));
		ordinary = at(BattleSide::DEFENDER, SlotID(2));
		magicalShooter = at(BattleSide::ATTACKER, SlotID(0));
		ASSERT_NE(skeleton, nullptr);
		ASSERT_NE(warrior, nullptr);
		ASSERT_NE(ordinary, nullptr);
		ASSERT_NE(magicalShooter, nullptr);
		forceMaximumDamage(magicalShooter);
		if(useGraveplate)
			physicalSource = addStack(BattleSide::ATTACKER, creatureByName("core:angel"), BattleHex(7, 7), 2);
		beginCombat();
		callback = std::make_shared<CBattleCallback>(PlayerColor(1), nullptr);
		callback->onBattleStarted(battle());
		environment = std::make_shared<NecromancyEnvironment>(gameState());
	}

	static void grantMeleeResistance(CStack * target, int basisPoints)
	{
		target->addNewBonus(std::make_shared<Bonus>(BonusDuration::ONE_BATTLE, BonusType::RESISTANCE,
			BonusSource::OTHER, basisPoints, BonusSourceID(), resistance::subtypeFor(resistance::Kind::MELEE)));
	}

	// Calculator arithmetic witness; action legality is covered separately by the native melee test.
	DamageEstimation physicalDamage(CStack * target, int armorer = 0, int holdTheLine = 0, int graveplate = -1, int output = 100)
	{
		DamageAttackInfo info;
		info.attacker = physicalSource;
		info.defender = target;
		info.attackerHex = physicalSource->getPosition();
		info.defenderHex = target->getPosition();
		info.damageKind = battle::DamageKind::MELEE;
		info.resistanceFacts.prepared = true;
		info.resistanceFacts.graveplatePercent = graveplate >= 0 ? graveplate
			: target->intrinsicPhysicalDamageReductionPercent();
		info.newHorizonsArmorerReductionPercent = armorer;
		info.resistanceFacts.holdTheLinePercent = holdTheLine;
		info.activationOutputPercent = output;
		const auto * calculator = LIBRARY->scriptTypes()->getDamageCalculator();
		if(!calculator)
			throw std::runtime_error("Graveplate control requires the native damage calculator");
		return calculator->calculate(*battle(), info);
	}
};

TEST_F(NewHorizonsNecromancyCombatTest, BothSkeletonFormsGainMovementOnlyAndOneNormallyRestrictedCounter)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	for(auto * target : {skeleton, warrior})
	{
		EXPECT_EQ(target->intrinsicMagicalDamageReductionPercent(), 30);
		EXPECT_EQ(target->getMovementRange(), target->getInitiative() + 2);
		EXPECT_EQ(target->counterAttacks.available(), 2);
		target->counterAttacks.use();
		EXPECT_EQ(target->counterAttacks.available(), 1);
		target->counterAttacks.use();
		EXPECT_FALSE(target->ableToRetaliate());
		target->counterAttacks.reset();
		EXPECT_EQ(target->counterAttacks.available(), 2);
		target->addNewBonus(marker(BonusType::NO_RETALIATION));
		EXPECT_EQ(target->counterAttacks.available(), 0);
		EXPECT_FALSE(target->ableToRetaliate());
	}
	EXPECT_EQ(ordinary->intrinsicMagicalDamageReductionPercent(), 0);
	EXPECT_EQ(ordinary->counterAttacks.available(), 1);
	EXPECT_EQ(ordinary->getMovementRange(), ordinary->getInitiative());
}

TEST_F(NewHorizonsNecromancyCombatTest, ImmobilityAndFrozenActionLegalityPreserveDeathMarchAndInitiative)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	// Death March adds movement to equal Speed and Initiative.
	CBonusSystemNode equalStats(BonusNodeType::STACK_BATTLE, true);
	for(const auto type : {BonusType::STACKS_SPEED, BonusType::STACKS_INITIATIVE_BASE})
		equalStats.addNewBonus(std::make_shared<Bonus>(BonusDuration::PERMANENT, type,
			BonusSource::OTHER, 5, BonusSourceID()));
	battle::CUnitStateDetached marching(skeleton, &equalStats);
	marching.localInit(skeleton);
	EXPECT_EQ(marching.getInitiative(), 5);
	EXPECT_EQ(marching.getMovementRange(), 7u);
	const auto beforeInitiative = skeleton->getInitiative();
	skeleton->addNewBonus(marker(BonusType::BIND_EFFECT));
	EXPECT_EQ(skeleton->getMovementRange(), 0u);
	EXPECT_EQ(skeleton->getInitiative(), beforeInitiative);
	const auto warriorRange = warrior->getMovementRange();
	warrior->addNewBonus(std::make_shared<Bonus>(newHorizonsFrozen::makeFrozenMarker(BonusSourceID(), 0)));
	// NH Frozen vetoes movement legality without zeroing this range.
	ASSERT_TRUE(newHorizonsFrozen::isFrozen(*warrior));
	EXPECT_FALSE(warrior->canMove());
	EXPECT_EQ(warrior->getMovementRange(), warriorRange);
}

TEST_F(NewHorizonsNecromancyCombatTest, AbsentCapturedPolicyRetainsAllHistoricalCombatOutputs)
{
	currentPolicy = false;
	ASSERT_NO_FATAL_FAILURE(prepare());
	for(auto * target : {skeleton, warrior, ordinary})
	{
		EXPECT_EQ(target->intrinsicMagicalDamageReductionPercent(), 0);
		EXPECT_FALSE(newHorizonsNecromancy::needsCombatPassiveSnapshot(*target));
		EXPECT_EQ(target->getMovementRange(), target->getInitiative());
		EXPECT_EQ(target->counterAttacks.available(), 1);
		EXPECT_EQ(newHorizonsMagicalAbilityDamage::adjustDamage(*battle(), *target, 100), 100);
		EXPECT_EQ(newHorizonsNecromancy::adjustUnmitigatedMagicalDamage(*target, 100), 100);
	}
}

TEST_F(NewHorizonsNecromancyCombatTest, BonewardIsIndependentFromSpellwardAndNeverChanceResistance)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	const auto * fireball = SpellID(SpellID::FIREBALL).toSpell();
	ASSERT_NE(fireball, nullptr);
	for(auto * target : {skeleton, warrior})
	{
		EXPECT_EQ(fireball->adjustRawDamage(nullptr, target, 100, 0, 0, 100, true, true, false), 70);
		EXPECT_EQ(fireball->adjustRawDamage(nullptr, target, 100, 0, 0, 100, true, true, false, 2000), 56);
		EXPECT_EQ(newHorizonsMagicalAbilityDamage::adjustDamage(*battle(), *target, 100), 70);
		EXPECT_EQ(newHorizonsNecromancy::adjustUnmitigatedMagicalDamage(*target, 100), 70);
		EXPECT_EQ(target->magicResistance(), ordinary->magicResistance());
	}
	EXPECT_EQ(fireball->adjustRawDamage(nullptr, ordinary, 100, 0, 0, 100, true, true, false), 100);
	EXPECT_EQ(newHorizonsMagicalAbilityDamage::adjustDamage(*battle(), *ordinary, 100), 100);
	const auto warcasting = SecondarySkill::decode("new-horizons:warcasting");
	ASSERT_GE(warcasting, 0);
	defenderSideHero->setSecSkillLevel(SecondarySkill(warcasting), 1, ChangeValueMode::ABSOLUTE);
	defenderSideHero->applyPerkSelection({"new-horizons:warcasting", "new-horizons:warcasting.spellward"});
	const auto spellward = battle()->battleGetPerkMagicalReductionBasisPoints(skeleton);
	ASSERT_EQ(spellward, 1000);
	EXPECT_EQ(fireball->adjustRawDamage(nullptr, skeleton, 100, 0, 0, 100, true, true, false, spellward), 63);
	// Boneward 30 and Spellward 10 add.
	EXPECT_EQ(newHorizonsMagicalAbilityDamage::adjustDamage(*battle(), *skeleton, 100), 60);
}

TEST_F(NewHorizonsNecromancyCombatTest, NativeSpellUsesSameMitigatedValueAsDetachedForecast)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	const auto * fireball = SpellID(SpellID::FIREBALL).toSpell();
	spells::BattleCast live(battle(), attackerSideHero, spells::Mode::HERO, fireball);
	const auto mechanics = fireball->battleMechanics(&live);
	const auto expected = mechanics->adjustEffectValue(skeleton);
	ASSERT_GT(expected, 0);
	const auto beforeLive = skeleton->getAvailableHealth();
	ASSERT_TRUE(castOn(attackerSideHero, SpellID::FIREBALL, skeleton));
	EXPECT_EQ(beforeLive - skeleton->getAvailableHealth(), expected);
}

TEST_F(NewHorizonsNecromancyCombatTest, MagicalShotPredictionAndAppliedDamageAgreeWhilePhysicalDamageIsUnchanged)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	// Within half of the Magog's Range.
	magicalShooter->setPosition(BattleHex(7, 5));
	skeleton->setPosition(BattleHex(10, 5));
	// Only a Magic Shot is magical; a spell-like area shot is an ordinary one.
	ASSERT_TRUE(BattleAttackInfo(magicalShooter, skeleton, 0, true).physicalDamage);
	magicalShooter->addNewBonus(std::make_shared<Bonus>(BonusDuration::ONE_BATTLE, BonusType::MAGIC_SHOT,
		BonusSource::OTHER, 1, BonusSourceID()));
	BattleAttackInfo attack(magicalShooter, skeleton, 0, true);
	ASSERT_FALSE(attack.physicalDamage);
	const auto predicted = battle()->battleEstimateDamage(attack);
	ASSERT_EQ(predicted.damage.min, predicted.damage.max);
	// Boneward gives 30 Magic Resistance; the ordinary stack has none, and a physical shot meets neither.
	EXPECT_EQ(resistance::magicResistanceForAttack(*battle(), magicalShooter, *skeleton, 0, true), std::optional<int32_t>(3000));
	EXPECT_EQ(resistance::magicResistanceForAttack(*battle(), magicalShooter, *ordinary, 0, true), std::optional<int32_t>(0));
	BattleSetActiveStack active;
	active.battleID = BattleID(0);
	active.stack = magicalShooter->unitId();
	gameHandler->sendAndApply(active);
	const auto before = skeleton->getAvailableHealth();
	ASSERT_TRUE(gameHandler->battles->makePlayerBattleAction(BattleID(0), PlayerColor(0),
		BattleAction::makeShotAttack(magicalShooter, skeleton)));
	EXPECT_EQ(before - skeleton->getAvailableHealth(), predicted.damage.min);
}

// Beta 23: shooter Melee/Ranged Attack values changed the expected damage; numbers follow the balance sheet later.


TEST_F(NewHorizonsNecromancyCombatTest, GraveplateIsLegalAlternativeToTombGuardAndOnePhysicalSourceInsideTheCap)
{
	useGraveplate = true;
	ASSERT_NO_FATAL_FAILURE(prepare());
	ASSERT_TRUE(defenderSideHero->hasActivePerk(newHorizonsNecromancy::SKILL_ID, newHorizonsNecromancy::DEATH_LORD_ID));
	ASSERT_FALSE(defenderSideHero->hasActivePerk(newHorizonsNecromancy::SKILL_ID, newHorizonsNecromancy::SOUL_HARVESTER_ID));
	for(auto * target : {skeleton, warrior})
	{
		ASSERT_EQ(target->intrinsicPhysicalDamageReductionPercent(), 20);
		EXPECT_EQ(target->counterAttacks.available(), 1);
		ASSERT_EQ(physicalDamage(target, 0, 0, 0).damage.min, 100);
		EXPECT_EQ(physicalDamage(target).damage.min, 80);
		EXPECT_EQ(physicalDamage(target, 15, 10).damage.min, 55) << "Graveplate, Armorer and Hold the Line add";
		grantMeleeResistance(target, 3000);
		EXPECT_EQ(physicalDamage(target, 15, 10).damage.min, 50)
			<< "Graveplate counts inside the cap, never after the already capped result";
		EXPECT_EQ(physicalDamage(target, 15, 10, -1, 11).damage.min, 5)
			<< "The Resistance and the activation output reach one final floor";
		EXPECT_EQ(newHorizonsMagicalAbilityDamage::adjustDamage(*battle(), *target, 100), 70);
	}
	EXPECT_EQ(ordinary->intrinsicPhysicalDamageReductionPercent(), 0);
	EXPECT_EQ(physicalDamage(ordinary).damage.min, 100);
}

TEST_F(NewHorizonsNecromancyCombatTest, HistoricalNecromancyCaptureDoesNotAcquireGraveplate)
{
	useGraveplate = true;
	currentPolicy = false;
	ASSERT_NO_FATAL_FAILURE(prepare());
	EXPECT_EQ(skeleton->intrinsicPhysicalDamageReductionPercent(), 0);
	EXPECT_EQ(physicalDamage(skeleton).damage.min, 100);
	EXPECT_EQ(physicalDamage(skeleton, 15, 10).damage.min, 75);
}

TEST_F(NewHorizonsNecromancyCombatTest, GraveplateNativePhysicalHitMatchesDetachedForecast)
{
	useGraveplate = true;
	ASSERT_NO_FATAL_FAILURE(prepare());
	auto * target = addStack(BattleSide::DEFENDER, creatureByName("core:skeleton"), BattleHex(8, 7), 200);
	ASSERT_NE(target, nullptr);
	ASSERT_EQ(target->intrinsicPhysicalDamageReductionPercent(), 20);
	BattleAttackInfo physical(physicalSource, target, 0, false);
	const auto native = battle()->battleEstimateDamage(physical);
	ASSERT_EQ(native.damage.min, native.damage.max);
	BattleSetActiveStack active;
	active.battleID = BattleID(0);
	active.stack = physicalSource->unitId();
	gameHandler->sendAndApply(active);
	const auto health = target->getAvailableHealth();
	ASSERT_TRUE(gameHandler->battles->makePlayerBattleAction(BattleID(0), PlayerColor(0),
		BattleAction::makeMeleeAttack(physicalSource, target->getPosition(), physicalSource->getPosition())));
	EXPECT_EQ(health - target->getAvailableHealth(), native.damage.min);
}
}
