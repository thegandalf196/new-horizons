/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "../../battle/ResistanceTestRules.h"

#include "BattleTestFixture.h"

#include "../../../lib/CStack.h"
#include "../../../lib/GameConstants.h"
#include "../../../AI/BattleAI/HypotheticBattle.h"
#include "../../../AI/BattleAI/StackWithBonuses.h"
#include "../../../lib/CSkillHandler.h"
#include "../../../lib/GameLibrary.h"
#include "../../../lib/IGameSettings.h"
#include "../../../lib/battle/BattleAction.h"
#include "../../../lib/battle/BattleAttackInfo.h"
#include "../../../lib/battle/BattleInfo.h"
#include "../../../lib/battle/CPlayerBattleCallback.h"
#include "../../../lib/battle/NewHorizonsBallistaPerks.h"
#include "../../../lib/battle/CBattleInfoCallback.h"
#include "../../../lib/battle/resistance/ResistanceAttack.h"
#include "../../../lib/battle/resistance/ResistanceSources.h"
#include "../../../lib/bonuses/Bonus.h"
#include "../../../lib/combatScripts/IDamageCalculatorScript.h"
#include "../../../lib/combatScripts/NativeDamageFactors.h"
#include "../../../lib/combatScripts/NativeDamageFacts.h"
#include "../../../lib/combatScripts/NativeHellfireBatteryDamage.h"
#include "../../../lib/mapObjects/CGHeroInstance.h"
#include "../../../lib/serializer/CMemorySerializer.h"
#include "../../../server/CGameHandler.h"
#include "../../../server/battles/BattleProcessor.h"
#include <vcmi/Environment.h>
#include "../../../lib/json/JsonNode.h"
#include "../../../lib/networkPacks/ArtifactLocation.h"
#include "../../../lib/entities/artifact/CArtifact.h"
#include "../../../lib/spells/CSpellHandler.h"
#include "../../../lib/spells/NewHorizonsMagic.h"

// Ordinary physical damage under the Resistance rules, which a battle uses when
// its captured magic rules carry a `resistance` block, and the same attacks in
// a battle whose rules do not. Expectations are taken from the unprotected
// damage of the same attack, so they hold whatever the creatures' numbers are.

namespace
{
JsonNode resistanceTestRules(bool optIn)
{
	JsonNode rules(JsonPath::builtin("config/newHorizonsMagic"));
	rules["physicalDamageReductionCapPercent"].Integer() = 80;
	if(optIn)
	{
		resistanceRulesForTests::optIn(rules);
	}
	return rules;
}
}

class ResistancePhysicalDamageTest : public BattleTestFixture
{
protected:
	CStack * from = nullptr;
	CStack * to = nullptr;

	virtual bool optIn() const { return true; }

	void mapLoaded(CMap * loaded) override
	{
		TinyMapGameTest::mapLoaded(loaded);
		loaded->overrideGameSetting(EGameSettings::MAGIC_NEW_HORIZONS, resistanceTestRules(optIn()));
	}

	void SetUp() override
	{
		BattleTestFixture::SetUp();
		startGame();
		startBattle();
	}

	void stacks(const std::string & creature, int32_t count = 100)
	{
		from = addStack(BattleSide::ATTACKER, creatureByName(creature), BattleHex(leftHex), count);
		to = addStack(BattleSide::DEFENDER, creatureByName(creature), BattleHex(rightHex), count);
		ASSERT_NE(from, nullptr);
		ASSERT_NE(to, nullptr);
	}

	DamageEstimation estimate(bool shooting = false) const
	{
		return battle()->calculateDmgRange(BattleAttackInfo(from, to, 0, shooting));
	}

	/// The same attack with one bonus taken off the defender for the moment.
	int64_t estimateWithout(const std::shared_ptr<Bonus> & bonus, bool shooting)
	{
		to->removeBonus(bonus);
		const auto result = estimate(shooting).damage.min;
		to->addNewBonus(bonus);
		return result;
	}

	static void grant(CStack * stack, BonusType type, int32_t value, const BonusSubtypeID & subtype = BonusSubtypeID(),
		BonusSource source = BonusSource::OTHER, const BonusSourceID & id = BonusSourceID())
	{
		stack->addNewBonus(std::make_shared<Bonus>(BonusDuration::PERMANENT, type, source, value, id, subtype));
	}

	static void resist(CStack * stack, resistance::Kind kind, int32_t basisPoints)
	{
		grant(stack, BonusType::RESISTANCE, basisPoints, resistance::subtypeFor(kind));
	}

	DamageAttackInfo attack(bool shooting = false) const
	{
		DamageAttackInfo result;
		result.attacker = from;
		result.defender = to;
		result.shooting = shooting;
		result.physicalDamage = true;
		result.damageKind = shooting ? battle::DamageKind::RANGED : battle::DamageKind::MELEE;
		result.resistanceFacts.prepared = true;
		result.resistanceFacts.defenderDefending = true;
		return result;
	}
};

class ResistanceTestEnvironment final : public Environment
{
	std::shared_ptr<CGameState> state;
public:
	explicit ResistanceTestEnvironment(std::shared_ptr<CGameState> value) : state(std::move(value)) {}
	const Services * services() const override { return LIBRARY; }
	const BattleCb * battle(const BattleID & id) const override { return state->getBattle(id); }
	const GameCb * game() const override { return state.get(); }
};

/// A game started from the rules the installation ships, with no override.
class InstalledRulesResistanceTest : public BattleTestFixture
{
};

class OlderPhysicalProtectionTest : public ResistancePhysicalDamageTest
{
protected:
	bool optIn() const override { return false; }
};

TEST(ResistanceRulesTest, TheInstalledRulesDoNotOptIn)
{
	const JsonNode installed(JsonPath::builtin("config/newHorizonsMagic"));
	EXPECT_FALSE(installed.Struct().contains("resistance"));
	EXPECT_FALSE(resistance::rulesActive(installed));
	EXPECT_FALSE(resistance::rulesActive(JsonNode()));
	EXPECT_TRUE(resistance::rulesActive(resistanceTestRules(true)));
	EXPECT_EQ(resistance::Rules::fromCapturedRules(resistanceTestRules(true)).penetrationCapBasisPoints, 2500);
}

TEST_F(InstalledRulesResistanceTest, AGameStartedFromTheInstalledAndTheModRulesDoesNotOptIn)
{
	// With the New Horizons mod active the setting is the copy in the mod's mod.json.
	const auto & setting = LIBRARY->engineSettings()->getValue(EGameSettings::MAGIC_NEW_HORIZONS);
	EXPECT_FALSE(setting.isStruct() && setting.Struct().contains("resistance"));
	EXPECT_FALSE(resistance::rulesActive(setting));
	startGame();
	startBattle();
	EXPECT_FALSE(gameState()->getMagicRules().isStruct() && gameState()->getMagicRules().Struct().contains("resistance"));
	EXPECT_FALSE(resistance::rulesActive(battle()->getMagicRules()));
}

TEST(ResistanceRulesTest, TheBlockBelongsToTheCurrentMagicRulesetOnly)
{
	for(const int older : {1, 2})
	{
		auto rules = resistanceTestRules(true);
		rules["rulesetVersion"].Integer() = older;
		EXPECT_FALSE(resistance::rulesActive(rules)) << older;
		try
		{
			resistance::validateRules(rules);
			ADD_FAILURE() << "accepted under ruleset " << older;
		}
		catch(const std::runtime_error & error)
		{
			EXPECT_STREQ(error.what(), "Unsupported New Horizons magic rules: Resistance requires magic rules v3");
		}
		// The same older rules without the block stay valid: no existing save carries it.
		rules.Struct().erase("resistance");
		EXPECT_NO_THROW(resistance::validateRules(rules)) << older;
	}
	auto nullBlock = resistanceTestRules(false);
	nullBlock["resistance"].clear();
	EXPECT_ANY_THROW(resistance::validateRules(nullBlock));
	auto fraction = resistanceTestRules(true);
	fraction["resistance"]["penetrationCapBasisPoints"].Float() = 2500.5;
	EXPECT_ANY_THROW(resistance::validateRules(fraction));
	auto negative = resistanceTestRules(true);
	negative["resistance"]["penetrationCapBasisPoints"].Integer() = -1;
	EXPECT_ANY_THROW(resistance::validateRules(negative));
}

TEST(ResistanceRulesTest, AMalformedBlockIsRefusedAndAWellFormedOneAccepted)
{
	EXPECT_NO_THROW(resistance::validateRules(resistanceTestRules(false)));
	EXPECT_NO_THROW(resistance::validateRules(resistanceTestRules(true)));
	auto wrongVersion = resistanceTestRules(true);
	wrongVersion["resistance"]["rulesetVersion"].Integer() = 2;
	EXPECT_ANY_THROW(resistance::validateRules(wrongVersion));
	EXPECT_FALSE(resistance::rulesActive(wrongVersion));
	auto wideCap = resistanceTestRules(true);
	wideCap["resistance"]["penetrationCapBasisPoints"].Integer() = 5001;
	EXPECT_ANY_THROW(resistance::validateRules(wideCap));
	auto noCap = resistanceTestRules(true);
	noCap["resistance"].Struct().erase("penetrationCapBasisPoints");
	EXPECT_ANY_THROW(resistance::validateRules(noCap));
	auto unknown = resistanceTestRules(true);
	unknown["resistance"]["floorPercent"].Integer() = 1;
	EXPECT_ANY_THROW(resistance::validateRules(unknown));
	auto notAnObject = resistanceTestRules(false);
	notAnObject["resistance"].Integer() = 1;
	EXPECT_ANY_THROW(resistance::validateRules(notAnObject));
}

TEST_F(OlderPhysicalProtectionTest, ABattleWithoutTheBlockKeepsItsProtectionAndIgnoresResistance)
{
	stacks("core:angel");
	ASSERT_FALSE(resistance::rulesActive(battle()->getBattle()->getMagicRules()));
	const auto base = estimate().damage.min;
	ASSERT_GT(base, 100);
	resist(to, resistance::Kind::MELEE, 3000);
	EXPECT_EQ(estimate().damage.min, base);
	grant(to, BonusType::GENERAL_DAMAGE_REDUCTION, 20, BonusSubtypeID(BonusCustomSubtype::damageTypeMelee),
		BonusSource::SPELL_EFFECT, BonusSourceID(SpellID(SpellID::SHIELD)));
	grant(to, BonusType::GENERAL_DAMAGE_REDUCTION, 30, BonusSubtypeID(BonusCustomSubtype::damageTypeMelee),
		BonusSource::SPELL_EFFECT, BonusSourceID(SpellID(SpellID::AIR_SHIELD)));
	// two independent sources multiply: 0.8 * 0.7
	EXPECT_NEAR(static_cast<double>(estimate().damage.min), base * 0.56, 1.0);
}

TEST_F(ResistancePhysicalDamageTest, MeleeResistanceReducesABlowAndRangedResistanceDoesNot)
{
	stacks("core:angel");
	ASSERT_TRUE(resistance::rulesActive(battle()->getBattle()->getMagicRules()));
	// the whole captured rule set, block included, passes the game's own validation
	EXPECT_NO_THROW(newHorizonsMagic::validateRules(battle()->getBattle()->getMagicRules()));
	auto unknown = battle()->getBattle()->getMagicRules();
	unknown["resistance"]["floorPercent"].Integer() = 1;
	EXPECT_ANY_THROW(newHorizonsMagic::validateRules(unknown));
	const auto base = estimate();
	ASSERT_GT(base.damage.min, 100);
	resist(to, resistance::Kind::RANGED, 4000);
	resist(to, resistance::Kind::MAGIC, 4000);
	EXPECT_EQ(estimate().damage.min, base.damage.min);
	resist(to, resistance::Kind::MELEE, 3000);
	const auto result = estimate();
	EXPECT_EQ(result.damage.min, resistance::applyToDamage(base.damage.min, 3000));
	EXPECT_EQ(result.damage.max, resistance::applyToDamage(base.damage.max, 3000));
	EXPECT_LT(result.damage.min, base.damage.min);
	// The casualties follow the resisted number, not the damage before Resistance.
	EXPECT_EQ(result.kills.min, result.damage.min / to->getMaxHealth());
	EXPECT_LT(result.kills.min, base.kills.min);
	EXPECT_EQ(result.damageBeforeDefense.min, base.damageBeforeDefense.min);
}

TEST_F(ResistancePhysicalDamageTest, RangedResistanceReducesAShot)
{
	stacks("core:titan");
	const auto meleeBefore = estimate().damage;
	const auto shotBefore = estimate(true).damage;
	resist(to, resistance::Kind::RANGED, 2500);
	EXPECT_EQ(estimate().damage.min, meleeBefore.min);
	EXPECT_EQ(estimate(true).damage.min, resistance::applyToDamage(shotBefore.min, 2500));
	EXPECT_EQ(estimate(true).damage.max, resistance::applyToDamage(shotBefore.max, 2500));
	EXPECT_LT(estimate(true).damage.max, shotBefore.max);
}

TEST_F(ResistancePhysicalDamageTest, SourcesAddAndTheSumIsCappedAtHalf)
{
	stacks("core:angel");
	const auto base = estimate().damage.min;
	resist(to, resistance::Kind::MELEE, 2000);
	resist(to, resistance::Kind::MELEE, 1500);
	EXPECT_EQ(estimate().damage.min, resistance::applyToDamage(base, 3500));
	resist(to, resistance::Kind::MELEE, 6000);
	EXPECT_EQ(estimate().damage.min, resistance::applyToDamage(base, 5000));
}

TEST_F(ResistancePhysicalDamageTest, TheOlderStageAndItsCapAreNotConsultedAndItsBonusesAreSourcesInsideTheCap)
{
	stacks("core:angel");
	const auto base = estimate().damage.min;
	// Two shields of 80% each: the older stage would leave 20% under its cap of 80.
	grant(to, BonusType::GENERAL_DAMAGE_REDUCTION, 80, BonusSubtypeID(BonusCustomSubtype::damageTypeMelee),
		BonusSource::SPELL_EFFECT, BonusSourceID(SpellID(SpellID::SHIELD)));
	grant(to, BonusType::GENERAL_DAMAGE_REDUCTION, 80, BonusSubtypeID(BonusCustomSubtype::damageTypeMelee),
		BonusSource::SPELL_EFFECT, BonusSourceID(SpellID(SpellID::AIR_SHIELD)));
	EXPECT_EQ(estimate().damage.min, resistance::applyToDamage(base, 5000));
	// A melee shield does nothing against a shot.
	const auto shot = estimate(true).damage.min;
	grant(to, BonusType::GENERAL_DAMAGE_REDUCTION, 20, BonusSubtypeID(BonusCustomSubtype::damageTypeRanged),
		BonusSource::SPELL_EFFECT, BonusSourceID(SpellID(SpellID::AIR_SHIELD)));
	EXPECT_EQ(estimate(true).damage.min, resistance::applyToDamage(shot, 2000));
}

TEST_F(ResistancePhysicalDamageTest, PenetrationIsCappedByTheCapturedRuleAndTakenAfterTheCap)
{
	stacks("core:angel");
	const auto base = estimate().damage.min;
	resist(to, resistance::Kind::MELEE, 9000);
	grant(from, BonusType::RESISTANCE_PENETRATION, 1000, resistance::subtypeFor(resistance::Kind::MELEE));
	EXPECT_EQ(estimate().damage.min, resistance::applyToDamage(base, 5000 - 1000));
	grant(from, BonusType::RESISTANCE_PENETRATION, 4000, resistance::subtypeFor(resistance::Kind::MELEE));
	EXPECT_EQ(estimate().damage.min, resistance::applyToDamage(base, 5000 - 2500));
}

TEST_F(ResistancePhysicalDamageTest, TheReductionIsWholeNumberArithmeticWithAMinimumOfOne)
{
	stacks("core:angel", 7);
	const auto base = estimate().damage.min;
	resist(to, resistance::Kind::MELEE, 4300);
	EXPECT_EQ(estimate().damage.min, resistance::applyToDamage(base, 4300));
	from = addStack(BattleSide::ATTACKER, creatureByName("core:pikeman"), BattleHex(leftHex + GameConstants::BFIELD_WIDTH), 1);
	resist(to, resistance::Kind::MELEE, 700);
	ASSERT_LE(estimate().damageBeforeDefense.min, 3);
	EXPECT_EQ(estimate().damage.min, 1);
}

TEST_F(ResistancePhysicalDamageTest, ACreatureAbilityOfTheOlderProtectionTypeCountsAsResistance)
{
	// Living Armor's ability: 75% of physical damage, which the cap on Resistance holds at 50%.
	stacks("core:angel");
	const auto base = estimate().damage.min;
	grant(to, BonusType::PHYSICAL_DAMAGE_REDUCTION_BASIS_POINTS, 7500, BonusSubtypeID(), BonusSource::CREATURE_ABILITY,
		BonusSourceID(to->creatureId()));
	EXPECT_EQ(estimate().damage.min, resistance::applyToDamage(base, 5000));
	const auto breakdown = resistance::forAttack(attack(), resistance::Rules{});
	ASSERT_TRUE(breakdown.has_value());
	ASSERT_EQ(breakdown->sources.size(), 1u);
	EXPECT_TRUE(breakdown->sources.front().situational);
	EXPECT_EQ(breakdown->sources.front().basisPoints, 5000);
	EXPECT_EQ(breakdown->sources.front().sourceType, BonusSource::CREATURE_ABILITY);
	EXPECT_EQ(breakdown->rawBasisPoints, 5000);
	EXPECT_EQ(breakdown->effectiveBasisPoints, 5000);
	EXPECT_FALSE(breakdown->capped());
}

TEST_F(ResistancePhysicalDamageTest, ArmorerAndPaviseAreSourcesOfTheAttackAndTheValueAgreesWithTheBreakdown)
{
	stacks("core:titan");
	resist(to, resistance::Kind::MELEE, 500);
	resist(to, resistance::Kind::RANGED, 700);
	grant(from, BonusType::RESISTANCE_PENETRATION, 300, resistance::subtypeFor(resistance::Kind::RANGED));
	const resistance::Rules rules{2500};
	for(const bool shooting : {false, true})
	{
		auto payload = attack(shooting);
		payload.newHorizonsArmorerReductionPercent = 15;
		payload.paviseDamageReductionPercent = 25;
		const auto breakdown = resistance::forAttack(payload, rules);
		ASSERT_TRUE(breakdown.has_value());
		EXPECT_EQ(breakdown->kind, shooting ? resistance::Kind::RANGED : resistance::Kind::MELEE);
		// bonus, Armorer rank, and Pavise against the shot only
		ASSERT_EQ(breakdown->sources.size(), shooting ? 3u : 2u);
		EXPECT_FALSE(breakdown->sources[0].situational);
		EXPECT_TRUE(breakdown->sources[1].situational);
		EXPECT_EQ(breakdown->sources[1].basisPoints, 1500);
		EXPECT_EQ(breakdown->sources[1].sourceType, BonusSource::SECONDARY_SKILL);
		EXPECT_FALSE(breakdown->sources[1].label.empty());
		EXPECT_EQ(breakdown->rawBasisPoints, shooting ? 700 + 1500 + 1500 : 500 + 1500);
		EXPECT_EQ(breakdown->usedBasisPoints, shooting ? 3700 - 300 : 2000);
		if(shooting)
		{
			// Pavise is a source of its own: 15, named, and told apart from the Armorer rank.
			EXPECT_EQ(breakdown->sources[2].basisPoints, 1500);
			EXPECT_EQ(breakdown->sources[2].label, "Pavise");
			EXPECT_EQ(breakdown->sources[2].sourceId, resistance::sourceIdOf(resistance::PhysicalSource::PAVISE));
			EXPECT_NE(breakdown->sources[2].sourceId, breakdown->sources[1].sourceId);
		}
		EXPECT_EQ(resistance::usedForAttack(payload, rules), breakdown->usedBasisPoints);
		EXPECT_EQ(resistance::attackBasisPoints(payload, breakdown->kind), shooting ? 3000 : 1500);
	}
	auto magical = attack();
	magical.physicalDamage = false;
	EXPECT_FALSE(resistance::forAttack(magical, rules).has_value());
	EXPECT_EQ(resistance::usedForAttack(magical, rules), -1);
}

TEST_F(ResistancePhysicalDamageTest, ResistanceOfAHeroAndOfAnArtifactReachesDamageThroughTheGate)
{
	stacks("core:pikeman");
	const auto base = estimate().damage.min;
	// Nothing on the stack itself: both bonuses arrive through the hero's node.
	defenderSideHero->addNewBonus(std::make_shared<Bonus>(BonusDuration::PERMANENT, BonusType::RESISTANCE,
		BonusSource::SECONDARY_SKILL, 1500, BonusSourceID(SecondarySkill(SecondarySkill::ARMORER)),
		resistance::subtypeFor(resistance::Kind::MELEE)));
	ASSERT_TRUE(to->mayHaveBonusType(BonusType::RESISTANCE));
	EXPECT_EQ(estimate().damage.min, resistance::applyToDamage(base, 1500));
	// An artifact whose type grants Resistance, put on the ordinary way while the stack is on the field.
	const ArtifactID spyglass(ArtifactID::decode("core:spyglass"));
	auto * type = const_cast<CArtifact *>(spyglass.toArtifact());
	ASSERT_NE(type, nullptr);
	const auto granted = std::make_shared<Bonus>(BonusDuration::PERMANENT, BonusType::RESISTANCE, BonusSource::ARTIFACT,
		1000, BonusSourceID(spyglass), resistance::subtypeFor(resistance::Kind::MELEE));
	type->addNewBonus(granted);
	const std::shared_ptr<void> restoreType(nullptr, [&](void *) { type->removeBonus(granted); });
	ASSERT_EQ(defenderSideHero->getArt(ArtifactPosition::MISC1), nullptr);
	EXPECT_EQ(estimate().damage.min, resistance::applyToDamage(base, 1500));
	giveArtifact(defenderSideHero, spyglass, ArtifactPosition::MISC1);
	ASSERT_NE(defenderSideHero->getArt(ArtifactPosition::MISC1), nullptr);
	auto * present = to;
	EXPECT_EQ(estimate().damage.min, resistance::applyToDamage(base, 2500));
	// A stack that joins afterwards has it as well.
	auto * joined = addStack(BattleSide::DEFENDER, creatureByName("core:pikeman"), BattleHex(rightHex + GameConstants::BFIELD_WIDTH), 100);
	ASSERT_NE(joined, nullptr);
	to = joined;
	EXPECT_EQ(estimate().damage.min, resistance::applyToDamage(base, 2500));
	// Taken off, both lose it; put on again, both have it.
	gameHandler->removeArtifact(ArtifactLocation(defenderSideHero->id, ArtifactPosition::MISC1));
	ASSERT_EQ(defenderSideHero->getArt(ArtifactPosition::MISC1), nullptr);
	for(auto * stack : {present, joined})
	{
		to = stack;
		EXPECT_EQ(estimate().damage.min, resistance::applyToDamage(base, 1500));
	}
	giveArtifact(defenderSideHero, spyglass, ArtifactPosition::MISC1);
	for(auto * stack : {present, joined})
	{
		to = stack;
		EXPECT_EQ(estimate().damage.min, resistance::applyToDamage(base, 2500));
	}
	// The attacker's hero pierces through the same gate.
	attackerSideHero->addNewBonus(std::make_shared<Bonus>(BonusDuration::PERMANENT, BonusType::RESISTANCE_PENETRATION,
		BonusSource::HERO_SPECIAL, 1000, BonusSourceID(), resistance::subtypeFor(resistance::Kind::MELEE)));
	EXPECT_EQ(estimate().damage.min, resistance::applyToDamage(base, 1500));
}

TEST_F(ResistancePhysicalDamageTest, OlderProtectionBonusesAreBridgedIntoTheCapAndAStatueNoLongerMultiplies)
{
	stacks("core:angel");
	const auto base = estimate().damage.min;
	// Shield of Chaos at Spell Power 50: "largest only" 57.5% today, 42.5 under the rules.
	// The formula belongs to the spell: the same bonus from any other source would be read as 50.
	SpellID chaosSpell = SpellID::NONE;
	for(const auto & spell : LIBRARY->spellh->objects)
		if(spell && spell->getJsonKey() == "new-horizons:shieldOfChaos")
			chaosSpell = spell->getId();
	ASSERT_NE(chaosSpell, SpellID(SpellID::NONE));
	const auto chaos = std::make_shared<Bonus>(BonusDuration::PERMANENT, BonusType::PHYSICAL_DAMAGE_REDUCTION_BASIS_POINTS,
		BonusSource::SPELL_EFFECT, 5750, BonusSourceID(chaosSpell));
	chaos->valType = BonusValueType::INDEPENDENT_MAX;
	to->addNewBonus(chaos);
	EXPECT_EQ(estimate().damage.min, resistance::applyToDamage(base, 4250));
	EXPECT_EQ(estimate(true).damage.min, resistance::applyToDamage(estimateWithout(chaos, true), 4250));
	to->removeBonus(chaos);
	// Petrified: 50, inside the cap, so Armorer's 15 adds nothing on top.
	grant(to, BonusType::GENERAL_DAMAGE_REDUCTION, 50, BonusSubtypeID(), BonusSource::SPELL_EFFECT, BonusSourceID(SpellID(SpellID::STONE_GAZE)));
	EXPECT_EQ(estimate().damage.min, resistance::applyToDamage(base, 5000));
	resist(to, resistance::Kind::MELEE, 1500);
	EXPECT_EQ(estimate().damage.min, resistance::applyToDamage(base, 5000));
}

TEST_F(ResistancePhysicalDamageTest, AnAttackThroughTheBattleIsPreparedAndAHandBuiltOneIsRefused)
{
	stacks("core:pikeman");
	EXPECT_NO_THROW(estimate());
	auto unprepared = attack();
	unprepared.resistanceFacts = resistance::AttackFacts{};
	EXPECT_THROW(resistance::usedForAttack(unprepared, battle()->getBattle()->getMagicRules()), std::logic_error);
}

TEST_F(ResistancePhysicalDamageTest, ADealtBlowTheForecastAndTheProjectionOfTheAIAgree)
{
	stacks("core:angel");
	const auto unresisted = estimate().damage;
	resist(to, resistance::Kind::MELEE, 3000);
	grant(from, BonusType::RESISTANCE_PENETRATION, 500, resistance::subtypeFor(resistance::Kind::MELEE));
	const auto forecast = estimate();
	EXPECT_EQ(forecast.damage.min, resistance::applyToDamage(unresisted.min, 2500));
	EXPECT_EQ(forecast.damage.max, resistance::applyToDamage(unresisted.max, 2500));

	// The AI weighs the attack on its own copy of the battle and of both units.
	ResistanceTestEnvironment environment(gameState());
	auto callback = std::make_shared<CPlayerBattleCallback>(battle(), PlayerColor(0));
	auto projection = std::make_shared<HypotheticBattle>(&environment, callback);
	const BattleAttackInfo projected(projection->getForUpdate(from->unitId()).get(),
		projection->getForUpdate(to->unitId()).get(), 0, false);
	const auto estimateOfTheAI = projection->calculateDmgRange(projected);
	EXPECT_EQ(estimateOfTheAI.damage.min, forecast.damage.min);
	EXPECT_EQ(estimateOfTheAI.damage.max, forecast.damage.max);
	EXPECT_EQ(estimateOfTheAI.kills.min, forecast.kills.min);

	beginCombat();
	const auto health = to->getAvailableHealth();
	ASSERT_TRUE(BattleTestFixture::attack(from, to->getPosition()));
	const auto dealt = health - to->getAvailableHealth();
	EXPECT_GE(dealt, forecast.damage.min);
	EXPECT_LE(dealt, forecast.damage.max);
	EXPECT_LT(dealt, unresisted.min);
}

TEST_F(ResistancePhysicalDamageTest, ADealtMagicalShotTheForecastAndTheProjectionOfTheAIAgree)
{
	from = addStack(BattleSide::ATTACKER, creatureByName("core:lich"), BattleHex(leftHex - 5), 20);
	to = addStack(BattleSide::DEFENDER, creatureByName("core:angel"), BattleHex(rightHex), 100);
	ASSERT_NE(from, nullptr);
	ASSERT_NE(to, nullptr);
	const BattleAttackInfo shot(from, to, 0, true);
	ASSERT_FALSE(shot.physicalDamage);
	const auto open = battle()->calculateDmgRange(shot).damage;
	resist(to, resistance::Kind::MAGIC, 5000);
	const auto forecast = battle()->calculateDmgRange(shot);
	EXPECT_EQ(forecast.damage.min, resistance::applyToDamage(open.min, 5000));
	EXPECT_EQ(forecast.damage.max, resistance::applyToDamage(open.max, 5000));

	ResistanceTestEnvironment environment(gameState());
	auto callback = std::make_shared<CPlayerBattleCallback>(battle(), PlayerColor(0));
	auto projection = std::make_shared<HypotheticBattle>(&environment, callback);
	const BattleAttackInfo projected(projection->getForUpdate(from->unitId()).get(),
		projection->getForUpdate(to->unitId()).get(), 0, true);
	const auto estimateOfTheAI = projection->calculateDmgRange(projected);
	EXPECT_EQ(estimateOfTheAI.damage.min, forecast.damage.min);
	EXPECT_EQ(estimateOfTheAI.damage.max, forecast.damage.max);

	beginCombat();
	const auto health = to->getAvailableHealth();
	battle()->activeStack = from->unitId();
	ASSERT_TRUE(gameHandler->battles->makePlayerBattleAction(BattleID(0), battle()->sideToPlayer(from->unitSide()),
		BattleAction::makeShotAttack(from, to)));
	const auto dealt = health - to->getAvailableHealth();
	EXPECT_GE(dealt, forecast.damage.min);
	EXPECT_LE(dealt, forecast.damage.max);
	EXPECT_LT(dealt, open.min);
}

TEST_F(ResistancePhysicalDamageTest, ABattleSavedInProgressKeepsTheBlock)
{
	stacks("core:angel");
	resist(to, resistance::Kind::MELEE, 3000);
	const auto before = estimate().damage;
	CMemorySerializer stream;
	stream.oser & *battle();
	BattleInfo restored(gameState().get());
	stream.iser & restored;
	ASSERT_TRUE(resistance::rulesActive(restored.getMagicRules()));
	EXPECT_EQ(resistance::Rules::fromCapturedRules(restored.getMagicRules()).penetrationCapBasisPoints, 2500);
	EXPECT_EQ(restored.getMagicRules(), battle()->getMagicRules());
	EXPECT_EQ(estimate().damage.min, before.min);
}

TEST_F(ResistancePhysicalDamageTest, OnlyThePhysicalPartOfAHellfireBatteryShotMeetsRangedResistance)
{
	stacks("core:angel");
	auto shot = attack(true);
	nativeDamage::Facts facts;
	facts.attacker.count = 1;
	facts.attacker.minDamage = facts.attacker.maxDamage = 1000;
	facts.attacker.bonuses.set(static_cast<size_t>(BonusType::SIEGE_WEAPON));
	facts.defender.count = to->getCount();
	facts.defender.firstHealth = to->getFirstHPleft();
	facts.defender.maxHealth = to->getMaxHealth();
	shot.machineBaseDamage = 1000;
	const double common = nativeDamage::commonDamageFactor(nativeDamage::finalDamageFactors(shot, facts),
		nativeDamage::foldDamageModifiers(shot, facts, true));
	const auto split = [&](int share, int resisted)
	{
		return nativeDamage::hellfireBattery::calculate(*battle(), shot, facts, 1, 1, share, common, resisted).damage.min;
	};
	const auto allPhysical = split(0, 0);
	const auto allFire = split(1000, 0);
	ASSERT_GT(allPhysical, 100);
	EXPECT_EQ(split(0, 4000), resistance::applyToDamage(allPhysical, 4000));
	EXPECT_EQ(split(1000, 4000), allFire);
	const auto half = split(500, 0);
	const auto halfResisted = split(500, 4000);
	EXPECT_LT(halfResisted, half);
	EXPECT_GT(halfResisted, resistance::applyToDamage(half, 4000));
	// The Fire part answers to Magic Resistance, and the shot part does not.
	resist(to, resistance::Kind::MAGIC, 3000);
	EXPECT_EQ(split(1000, 4000), resistance::applyToDamage(allFire, 3000));
	EXPECT_EQ(split(0, 4000), resistance::applyToDamage(allPhysical, 4000));
}

TEST_F(ResistancePhysicalDamageTest, TheHalvesOfASplitShotAnswerToTheirOwnResistance)
{
	// Runic Bolts resolves its halves as two calculations of this shape: the
	// physical half is a shot, the other half is magical and meets none here.
	stacks("core:titan");
	BattleAttackInfo physicalHalf(from, to, 0, true);
	physicalHalf.runicBoltsPart = newHorizonsBallistaPerks::RUNIC_PHYSICAL_HALF;
	auto magicalHalf = physicalHalf;
	magicalHalf.runicBoltsPart = newHorizonsBallistaPerks::RUNIC_MAGICAL_HALF;
	magicalHalf.physicalDamage = false;
	const auto physicalBefore = battle()->calculateDmgRange(physicalHalf).damage.min;
	const auto magicalBefore = battle()->calculateDmgRange(magicalHalf).damage.min;
	const auto physicalBeforeMax = battle()->calculateDmgRange(physicalHalf).damage.max;
	const auto magicalBeforeMax = battle()->calculateDmgRange(magicalHalf).damage.max;
	resist(to, resistance::Kind::RANGED, 4000);
	resist(to, resistance::Kind::MELEE, 1000);
	EXPECT_EQ(battle()->calculateDmgRange(physicalHalf).damage.min, resistance::applyToDamage(physicalBefore, 4000));
	EXPECT_EQ(battle()->calculateDmgRange(magicalHalf).damage.min, magicalBefore);
	// The magical half answers to Magic Resistance, and only that half.
	resist(to, resistance::Kind::MAGIC, 2000);
	EXPECT_EQ(battle()->calculateDmgRange(physicalHalf).damage.min, resistance::applyToDamage(physicalBefore, 4000));
	EXPECT_EQ(battle()->calculateDmgRange(magicalHalf).damage.min, resistance::applyToDamage(magicalBefore, 2000));
	EXPECT_EQ(battle()->calculateDmgRange(physicalHalf).damage.max, resistance::applyToDamage(physicalBeforeMax, 4000));
	EXPECT_EQ(battle()->calculateDmgRange(magicalHalf).damage.max, resistance::applyToDamage(magicalBeforeMax, 2000));
}

TEST_F(ResistancePhysicalDamageTest, AMagicalCreatureAttackMeetsMagicResistanceOnceAndNoOther)
{
	stacks("core:titan");
	BattleAttackInfo cloud(from, to, 0, true);
	cloud.physicalDamage = false;
	const auto open = battle()->calculateDmgRange(cloud).damage;
	ASSERT_GT(open.min, 100);
	resist(to, resistance::Kind::RANGED, 4000);
	resist(to, resistance::Kind::MELEE, 4000);
	EXPECT_EQ(battle()->calculateDmgRange(cloud).damage.min, open.min);
	resist(to, resistance::Kind::MAGIC, 3000);
	EXPECT_EQ(battle()->calculateDmgRange(cloud).damage.min, resistance::applyToDamage(open.min, 3000));
	EXPECT_EQ(battle()->calculateDmgRange(cloud).damage.max, resistance::applyToDamage(open.max, 3000));
	// An older protection against every school is one more source of the same
	// statistic, not a second reduction: 30 and 20 make 50.
	grant(to, BonusType::SPELL_DAMAGE_REDUCTION, 20, BonusSubtypeID(SpellSchool::ANY));
	EXPECT_EQ(battle()->calculateDmgRange(cloud).damage.min, resistance::applyToDamage(open.min, 5000));
	// The attacker's own penetration counts.
	grant(from, BonusType::RESISTANCE_PENETRATION, 1000, resistance::subtypeFor(resistance::Kind::MAGIC));
	EXPECT_EQ(battle()->calculateDmgRange(cloud).damage.min, resistance::applyToDamage(open.min, 4000));
}

TEST_F(ResistancePhysicalDamageTest, AnAttackThatNamesItsKindKeepsIt)
{
	stacks("core:titan");
	resist(to, resistance::Kind::RANGED, 4000);
	BattleAttackInfo blow(from, to, 0, false);
	const auto asMelee = battle()->calculateDmgRange(blow).damage.min;
	// A shooter's strike on an adjacent unit that its producer names a shot.
	blow.damageKind = battle::DamageKind::RANGED;
	EXPECT_EQ(battle()->calculateDmgRange(blow).damage.min, resistance::applyToDamage(asMelee, 4000));
}
