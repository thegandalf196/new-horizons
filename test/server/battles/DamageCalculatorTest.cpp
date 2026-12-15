/*
 * DamageCalculatorTest.cpp, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#include "StdInc.h"
#include "../../SpellPointTestUtils.h"
#include "../../hero/NewHorizonsHeroRulesFixture.h"

#include "BattleTestFixture.h"

#include "../../../lib/GameLibrary.h"
#include "../../../lib/GameConstants.h"
#include "../../../lib/GameSettings.h"
#include "../../../lib/LeadershipMode.h"
#include "../../../lib/StartInfo.h"
#include "../../../lib/battle/BattleAttackInfo.h"
#include "../../../lib/battle/CBattleInfoCallback.h"
#include "../../../lib/bonuses/Bonus.h"
#include "../../../lib/bonuses/BonusCustomTypes.h"
#include "../../../lib/mapObjects/CGHeroInstance.h"
#include "../../../lib/modding/CModHandler.h"
#include "../../../lib/modding/IdentifierStorage.h"
#include "../../../lib/modding/ModScope.h"
#include "../../../lib/spells/CSpellHandler.h"
#include "../../../lib/serializer/CMemorySerializer.h"
#include "../../../lib/bonuses/BonusParameters.h"
#include "../../../lib/spells/AbilityCaster.h"
#include "../../../lib/spells/ISpellMechanics.h"
#include "../../../lib/spells/NewHorizonsMagic.h"
#include "../../../server/CGameHandler.h"

namespace
{

/// Scenarios are built from the units that already carry the factor under test, so their stats
/// decide what the expectations look like. The pairings below are picked so the attacker and the
/// defender have the same attack and defense and cancel each other out, leaving the factor under
/// test as the only one at work.
///
///   angel      20/20, 200 health, a flat 50 damage - the melee workhorse
///   archangel  30/30, 250 health, a flat 50 damage, hates devils
///   titan      24/24, 300 health, 40..60 damage, shoots and ignores the melee penalty
///   champion   16/16, 100 health, 20..25 damage, jousting
///   monk       12/7,  30 health,  10..12 damage, shoots and does suffer the melee penalty
///   hornedDemon 10/10, 40 health, 7..9 damage, no abilities whatsoever
constexpr auto angel = "core:angel";
constexpr auto archangel = "core:archangel";
constexpr auto archDevil = "core:archDevil";
constexpr auto titan = "core:titan";
constexpr auto champion = "core:champion";
constexpr auto blackKnight = "core:blackKnight";
constexpr auto pikeman = "core:pikeman";
constexpr auto monk = "core:monk";
constexpr auto crusader = "core:crusader";
constexpr auto sharpshooter = "core:sharpshooter";
constexpr auto medusa = "core:medusa";
constexpr auto hornedDemon = "core:hornedDemon";
constexpr auto demon = "core:demon";
constexpr auto behemoth = "core:behemoth";
constexpr auto ancientBehemoth = "core:ancientBehemoth";
constexpr auto magicElemental = "core:magicElemental";
constexpr auto psychicElemental = "core:psychicElemental";
constexpr auto blackDragon = "core:blackDragon";
constexpr auto giant = "core:giant";
constexpr auto ballista = "core:ballista";

constexpr int32_t stackSize = 100;

constexpr int basic = 1;
constexpr int advanced = 2;
constexpr int expert = 3;

}

/// Damage estimation for one attack, with every input the scenario cares about set explicitly.
/// Nothing here casts a spell or resolves an attack: a bonus that a spell would grant is granted
/// directly, so that a failure points at the calculator rather than at whatever produced the bonus.
class DamageCalculatorTestBase : public BattleTestFixture
{
	LeadershipMode damageLeadership = leadershipModes::DEFAULT;

public:
	// two free hexes in the middle of the field, and the hex on the far side of the defender, for
	// the scenarios that need the attacker to stand behind its target
	static constexpr int attackerHex = leftHex;
	static constexpr int defenderHex = rightHex;
	static constexpr int behindHex = rightHex + 1;
	static constexpr int ordinaryShotHex = attackerHex + 3;

	// opposite edges of the same row, far enough apart for a shot to be penalised
	static constexpr int nearEdgeHex = 5 * GameConstants::BFIELD_WIDTH + 1;
	static constexpr int farEdgeHex = 5 * GameConstants::BFIELD_WIDTH + 15;

	void configureWorldInitialization(StartInfo & info, GameRandomizer &) const override
	{
		if(damageLeadership != leadershipModes::DEFAULT)
			info.extraOptionsInfo.leadershipMode = damageLeadership;
	}

	void startDamageBattle(LeadershipMode mode)
	{
		damageLeadership = mode;
		// Existing factor cases intentionally retain historical additive Luck.
		overrideSettingBeforeInit(EGameSettings::COMBAT_NEW_HORIZONS_FINAL_LUCK, finalLuckPolicy());
		ASSERT_NO_FATAL_FAILURE(startGame());
		ASSERT_EQ(gameState()->leadershipMode, mode);
		startBattle();
	}

	void SetUp() override
	{
		BattleTestFixture::SetUp();
		// The damage factors below assume every creature contributes its whole roll.
		startDamageBattle(LeadershipMode::NO);
	}

	void assertOrdinaryShot(const CStack * source, const CStack * target) const
	{
		ASSERT_FALSE(source->getSurroundingHexes().contains(target->getPosition()));
		ASSERT_FALSE(battle()->battleHasDistancePenalty(source, source->getPosition(), target->getPosition()));
	}

	void mapLoaded(CMap * loaded) override
	{
		TinyMapGameTest::mapLoaded(loaded);
		if(!vstd::contains(LIBRARY->modh->getActiveMods(), GameConstants::NEW_HORIZONS_MOD_SCOPE))
			return;
		JsonNode legacyPerks(JsonPath::builtin("config/newHorizonsPerks"));
		legacyPerks.Struct().erase("sylvanTacticsPolicy");
		legacyPerks.setOverrideFlag(true);
		loaded->overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS_PERKS, legacyPerks);
	}
	virtual bool finalLuckPolicy() const { return false; }

	CStack * attacker(const std::string & creature, int32_t count = stackSize, const BattleHex & hex = BattleHex(attackerHex))
	{
		return addStack(BattleSide::ATTACKER, creatureByName(creature), hex, count);
	}

	CStack * defender(const std::string & creature, int32_t count = stackSize, const BattleHex & hex = BattleHex(defenderHex))
	{
		return addStack(BattleSide::DEFENDER, creatureByName(creature), hex, count);
	}

	DamageEstimation estimate(const CStack * from, const CStack * to, int chargeDistance = 0, bool shooting = false) const
	{
		BattleAttackInfo info(from, to, chargeDistance, shooting);
		return battle()->calculateDmgRange(info);
	}

	static void grant(CStack * stack, BonusType type, int32_t value, const BonusSubtypeID & subtype = BonusSubtypeID(), BonusSource source = BonusSource::OTHER)
	{
		stack->addNewBonus(std::make_shared<Bonus>(BonusDuration::PERMANENT, type, source, value, BonusSourceID(), subtype));
	}

	/// Casts a spell for real, so that a scenario covers the spell and its configuration as well as
	/// the factor it feeds. The caster is equipped on the spot and taught every school to the given
	/// mastery, which is what decides how strong the effect comes out.
	void cast(CGHeroInstance * caster, SpellID spell, const CStack * target, int mastery = MasteryLevel::NONE)
	{
		if(!caster->hasSpellbook())
			giveArtifact(caster, ArtifactID::SPELLBOOK, ArtifactPosition::SPELLBOOK);

		caster->addSpellToSpellbook(spell);
		setTestSpellPointTotal(caster, 9999);

		for(const auto & school : {"airMagic", "fireMagic", "waterMagic", "earthMagic"})
			setSkill(caster, school, mastery);

		ASSERT_TRUE(castOn(caster, spell, target)) << "the game refused to cast spell " << spell.getNum();
	}

	static void setSkill(CGHeroInstance * hero, const std::string & skill, int level)
	{
		auto identifier = LIBRARY->identifiers()->getIdentifier(ModScope::scopeGame(), "secondarySkill", skill);
		ASSERT_TRUE(identifier.has_value()) << "unknown secondary skill " << skill;
		hero->setSecSkillLevel(SecondarySkill(*identifier), level, ChangeValueMode::ABSOLUTE);
	}
};

class DamageCalculatorTest : public DamageCalculatorTestBase
{
protected:
	void isolateIntrinsicCreatureStats(TerrainId terrain = TerrainId(ETerrainId::SAND))
	{
		// Each case chooses non-native terrain; retain the real terrain limiters.
		battle()->terrainType = terrain;
		battle()->nodeHasChanged();
		ASSERT_EQ(battle()->getTerrainType(), terrain);
	}
};

class NewHorizonsFinalLuckDamageTest : public DamageCalculatorTestBase
{
public:
	// Choose the world in each case. The old-writer and relative comparisons
	// retain the installed default, while fixed damage totals need full stacks.
	void SetUp() override { BattleTestFixture::SetUp(); }
	bool finalLuckPolicy() const override { return true; }
};

class NewHorizonsFinalLuckActualTest : public NewHorizonsFinalLuckDamageTest
{
protected:
	void mapLoaded(CMap * loaded) override
	{
		DamageCalculatorTestBase::mapLoaded(loaded);
		JsonNode chance;
		for(int index = 0; index < 10; ++index)
			chance.Vector().emplace_back(100);
		loaded->overrideGameSetting(EGameSettings::COMBAT_GOOD_LUCK_CHANCE, chance);
		loaded->overrideGameSetting(EGameSettings::COMBAT_LUCK_DICE_SIZE, JsonNode(100));
	}
};

TEST_F(NewHorizonsFinalLuckActualTest, AcceptedPhysicalAttackUsesFinalMultiplierWithoutChangingTarget)
{
	ASSERT_NO_FATAL_FAILURE(startDamageBattle(LeadershipMode::NO));
	auto * from = attacker(angel);
	auto * to = defender(angel, 1000);
	grant(from, BonusType::LUCK, 1);
	grant(from, BonusType::PERCENTAGE_DAMAGE_BOOST, 50,
		BonusSubtypeID(BonusCustomSubtype::damageTypeMelee));
	blockRetaliation(from);
	const auto before = to->getAvailableHealth();
	beginCombat();
	ASSERT_EQ(battle()->battleActiveUnit(), from);
	ASSERT_TRUE(attack(from, to->getPosition()));
	ASSERT_FALSE(server.attacks.empty());
	EXPECT_TRUE(server.attacks.front().lucky());
	EXPECT_FALSE(server.attacks.front().unlucky());
	EXPECT_EQ(before - to->getAvailableHealth(), 15000);
}

TEST_F(NewHorizonsFinalLuckDamageTest, PositiveLuckDoublesFinalRaisedPhysicalDamageAndExpectedValue)
{
	ASSERT_NO_FATAL_FAILURE(startDamageBattle(LeadershipMode::NO));
	auto * from = attacker(angel);
	auto * to = defender(angel);
	grant(from, BonusType::PERCENTAGE_DAMAGE_BOOST, 50,
		BonusSubtypeID(BonusCustomSubtype::damageTypeMelee));
	BattleAttackInfo info(from, to, 0, false);
	ASSERT_TRUE(battle()->getBattle()->getLuckRollRules().finalDirectPhysicalMultiplier);
	EXPECT_EQ(battle()->calculateDmgRange(info).damage.min, 7500);
	info.luckyStrike = true;
	EXPECT_EQ(battle()->calculateDmgRange(info).damage.min, 15000);
	info.luckyStrike = false;
	grant(from, BonusType::LUCK, 10);
	EXPECT_EQ(battle()->battleExpectedLuckDamage(info), 10500);
}

TEST_F(NewHorizonsFinalLuckDamageTest, SylvanFactorsMultiplyTheWholeRaisedDamage)
{
	ASSERT_NO_FATAL_FAILURE(startDamageBattle(LeadershipMode::NO));
	auto * from = attacker(angel);
	auto * to = defender(angel);
	grant(from, BonusType::PERCENTAGE_DAMAGE_BOOST, 50,
		BonusSubtypeID(BonusCustomSubtype::damageTypeMelee));
	BattleAttackInfo info(from, to, 0, false);
	info.luckyStrike = true;
	for(const auto & [rank, damage] : std::array<std::pair<int, int64_t>, 3>{{
		{basic, 16875}, {advanced, 19500}, {expert, 22500}}})
	{
		setSkill(attackerSideHero, "new-horizons:sylvanLuck", rank);
		EXPECT_EQ(battle()->calculateDmgRange(info).damage.min, damage);
	}
}

TEST_F(NewHorizonsFinalLuckDamageTest, NegativeLuckAndRetaliationKeepTheirAuthoritativePhysicalSemantics)
{
	ASSERT_NO_FATAL_FAILURE(startDamageBattle(LeadershipMode::NO));
	auto * from = attacker(angel);
	auto * to = defender(angel);
	grant(from, BonusType::PERCENTAGE_DAMAGE_BOOST, 50,
		BonusSubtypeID(BonusCustomSubtype::damageTypeMelee));
	BattleAttackInfo info(from, to, 0, false);
	info.unluckyStrike = true;
	EXPECT_EQ(battle()->calculateDmgRange(info).damage.min, 3750);
	info.unluckyStrike = false;
	info.luckyStrike = true;
	info.retaliation = true;
	EXPECT_EQ(battle()->calculateDmgRange(info).damage.min, 15000);
}

TEST_F(DamageCalculatorTest, HistoricalProfileKeepsAdditiveLuckyRaising)
{
	auto * from = attacker(angel);
	auto * to = defender(angel);
	grant(from, BonusType::PERCENTAGE_DAMAGE_BOOST, 50,
		BonusSubtypeID(BonusCustomSubtype::damageTypeMelee));
	BattleAttackInfo info(from, to, 0, false);
	ASSERT_FALSE(battle()->getBattle()->getLuckRollRules().finalDirectPhysicalMultiplier);
	info.luckyStrike = true;
	EXPECT_EQ(battle()->calculateDmgRange(info).damage.min, 12500);
}

TEST_F(NewHorizonsFinalLuckDamageTest, MagicalDamageAndWarMachinesDoNotGainLuck)
{
	ASSERT_NO_FATAL_FAILURE(startDamageBattle(leadershipModes::DEFAULT));
	auto * from = attacker(angel);
	auto * to = defender(angel);
	grant(from, BonusType::LUCK, 10);
	BattleAttackInfo magical(from, to, 0, false);
	magical.physicalDamage = false;
	const auto ordinaryMagical = battle()->calculateDmgRange(magical).damage;
	magical.luckyStrike = true;
	EXPECT_EQ(battle()->calculateDmgRange(magical).damage.min, ordinaryMagical.min);
	magical.luckyStrike = false;
	magical.unluckyStrike = true;
	EXPECT_EQ(battle()->calculateDmgRange(magical).damage.min, ordinaryMagical.min);
	grant(from, BonusType::SIEGE_WEAPON, 1);
	EXPECT_EQ(battle()->battleGetAttackLuck(from, to, false), 0);
	BattleAttackInfo machine(from, to, 0, false);
	const auto ordinaryMachine = battle()->calculateDmgRange(machine).damage;
	machine.luckyStrike = true;
	EXPECT_EQ(battle()->calculateDmgRange(machine).damage.min, ordinaryMachine.min);
}

TEST_F(NewHorizonsFinalLuckDamageTest, SavedPolicyRoundTripsAndOldWriterRejectsBeforePrefix)
{
	ASSERT_NO_FATAL_FAILURE(startDamageBattle(leadershipModes::DEFAULT));
	const auto previous = static_cast<ESerializationVersion>(
		static_cast<int>(ESerializationVersion::NEW_HORIZONS_FINAL_LUCK) - 1);
	const auto rules = battle()->getBattle()->getLuckRollRules();
	ASSERT_TRUE(rules.finalDirectPhysicalMultiplier);
	CMemorySerializer current;
	ASSERT_NO_THROW(current.oser & rules);
	LuckRollRules restored;
	ASSERT_NO_THROW(current.iser & restored);
	EXPECT_EQ(restored, rules);
	CMemorySerializer old;
	old.oser.version = previous;
	EXPECT_THROW(old.oser & rules, std::runtime_error);
	EXPECT_TRUE(old.extractBuffer().empty());
	CMemorySerializer oldBattle;
	oldBattle.oser.version = previous;
	EXPECT_THROW(oldBattle.oser & *battle(), std::runtime_error);
	EXPECT_TRUE(oldBattle.extractBuffer().empty());
	auto historical = rules;
	historical.finalDirectPhysicalMultiplier = false;
	CMemorySerializer compatible;
	compatible.oser.version = previous;
	compatible.iser.version = previous;
	ASSERT_NO_THROW(compatible.oser & historical);
	LuckRollRules restoredHistorical;
	restoredHistorical.finalDirectPhysicalMultiplier = true;
	ASSERT_NO_THROW(compatible.iser & restoredHistorical);
	EXPECT_EQ(restoredHistorical, historical);
}

class LegacyForgetfulnessDamageTest : public DamageCalculatorTestBase
{
protected:
	void mapLoaded(CMap * loaded) override
	{
		TinyMapGameTest::mapLoaded(loaded);
		loaded->overrideGameSetting(EGameSettings::MAGIC_NEW_HORIZONS, JsonNode());
		loaded->overrideGameSetting(EGameSettings::COMBAT_HERO_COMMANDS, JsonNode());
		loaded->overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS, JsonNode());
		captureLegacyPerkOfferPolicy(*loaded);
	}
};

// These cases exercise original spell effects through real casts. The settled
// Forgetfulness fixture supplies the same explicit spell/Orders/hero context.
class HistoricalSpellDamageTest : public LegacyForgetfulnessDamageTest
{
public:
	void SetUp() override
	{
		ASSERT_NO_FATAL_FAILURE(LegacyForgetfulnessDamageTest::SetUp());
		ASSERT_TRUE(gameState()->getMagicRules().isNull());
		ASSERT_TRUE(gameState()->getHeroCommandRules().isNull());
		ASSERT_TRUE(gameState()->getHeroDevelopmentRules().isNull());
		for(const auto * hero : {attackerSideHero, defenderSideHero})
		{
			ASSERT_TRUE(hero->getMagicRules().isNull());
			ASSERT_TRUE(hero->getPrimaryGrowthRules().isNull());
		}
		ASSERT_TRUE(battle()->getMagicRules().isNull());
		ASSERT_TRUE(battle()->getHeroCommandRules().isNull());
		// Castle, Academy and Stronghold are native to grass, sand and rough.
		// Dirt keeps their intrinsic A/D inputs in the historical goldens isolated.
		battle()->terrainType = TerrainId(ETerrainId::DIRT);
		battle()->nodeHasChanged();
		ASSERT_EQ(battle()->getTerrainType(), TerrainId(ETerrainId::DIRT));
	}
};

class HistoricalMachineDamageTest : public HistoricalSpellDamageTest
{
public:
	void SetUp() override
	{
		ASSERT_NO_FATAL_FAILURE(HistoricalSpellDamageTest::SetUp());
		ASSERT_TRUE(gameState()->getHeroCapabilityRules().isNull());
		for(const auto * hero : {attackerSideHero, defenderSideHero})
		{
			ASSERT_TRUE(hero->getCapabilityRules().isNull());
			ASSERT_FALSE(hero->getSiegeCapabilities().has_value());
		}
		ASSERT_EQ(attackerSideHero->getPrimSkillLevel(PrimarySkill::ATTACK), 0);
	}

protected:
	void mapLoaded(CMap * loaded) override
	{
		HistoricalSpellDamageTest::mapLoaded(loaded);
		loaded->overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS_CAPABILITIES, JsonNode());
	}
};

class NewHorizonsPhysicalReductionTest : public DamageCalculatorTestBase
{
protected:
	void mapLoaded(CMap * loaded) override
	{
		TinyMapGameTest::mapLoaded(loaded);
		JsonNode rules(JsonPath::builtin("config/newHorizonsMagic"));
		rules["physicalDamageReductionCapPercent"].Integer() = 80;
		loaded->overrideGameSetting(EGameSettings::MAGIC_NEW_HORIZONS, rules);
	}

	static void reduction(CStack * stack, int percent, SpellID source)
	{
		stack->addNewBonus(std::make_shared<Bonus>(BonusDuration::PERMANENT,
			BonusType::GENERAL_DAMAGE_REDUCTION, BonusSource::SPELL_EFFECT, percent,
			BonusSourceID(source), BonusSubtypeID(BonusCustomSubtype::damageTypeMelee)));
	}
};

TEST_F(NewHorizonsPhysicalReductionTest, IndependentSourcesMultiplyInsteadOfAdding)
{
	auto * from = attacker(angel);
	auto * to = defender(angel);
	reduction(to, 20, SpellID::SHIELD);
	reduction(to, 30, SpellID::AIR_SHIELD);
	EXPECT_EQ(estimate(from, to).damage.min, 2800);
}

class HistoricalPhysicalReductionTest : public NewHorizonsPhysicalReductionTest
{
protected:
	void mapLoaded(CMap * loaded) override
	{
		TinyMapGameTest::mapLoaded(loaded);
		JsonNode rules(JsonPath::builtin("config/newHorizonsMagic"));
		rules.Struct().erase("physicalDamageReductionCapPercent");
		loaded->overrideGameSetting(EGameSettings::MAGIC_NEW_HORIZONS, rules);
	}
};

TEST_F(HistoricalPhysicalReductionTest, AbsentSettingRetainsHistoricalCombinedShieldFactor)
{
	auto * from = attacker(angel);
	auto * to = defender(angel);
	reduction(to, 20, SpellID::SHIELD);
	reduction(to, 30, SpellID::AIR_SHIELD);
	EXPECT_EQ(estimate(from, to).damage.min, 2500);
}

TEST_F(NewHorizonsPhysicalReductionTest, ContributionsToOneSourceRemainOneCoefficient)
{
	auto * from = attacker(angel);
	auto * to = defender(angel);
	reduction(to, 20, SpellID::SHIELD);
	reduction(to, 10, SpellID::SHIELD);
	EXPECT_EQ(estimate(from, to).damage.min, 3500);
}

TEST_F(NewHorizonsPhysicalReductionTest, CombinedReductionCapsAtEightyPercent)
{
	auto * from = attacker(angel);
	auto * to = defender(angel);
	reduction(to, 80, SpellID::SHIELD);
	reduction(to, 80, SpellID::AIR_SHIELD);
	EXPECT_EQ(estimate(from, to).damage.min, 1000);
}

TEST_F(NewHorizonsPhysicalReductionTest, PetrificationStaysOutsidePhysicalReductionCap)
{
	auto * from = attacker(angel);
	auto * to = defender(angel);
	reduction(to, 80, SpellID::SHIELD);
	grant(to, BonusType::GENERAL_DAMAGE_REDUCTION, 50,
		BonusSubtypeID(BonusCustomSubtype::damageTypeAll), BonusSource::SPELL_EFFECT);
	EXPECT_EQ(estimate(from, to).damage.min, 500);
}

TEST_F(NewHorizonsPhysicalReductionTest, MeleeOnlyGeneralReductionDoesNotReduceRangedDamage)
{
	auto * from = attacker(titan);
	auto * to = defender(titan);
	const auto meleeBefore = estimate(from, to).damage.min;
	const auto rangedBefore = estimate(from, to, 0, true).damage.min;
	auto bonus = std::make_shared<Bonus>(BonusDuration::PERMANENT,
		BonusType::GENERAL_DAMAGE_REDUCTION, BonusSource::OTHER, 50,
		BonusSourceID(), BonusSubtypeID(BonusCustomSubtype::damageTypeAll));
	bonus->effectRange = BonusLimitEffect::ONLY_MELEE_FIGHT;
	to->addNewBonus(bonus);
	EXPECT_EQ(estimate(from, to).damage.min, meleeBefore / 2);
	EXPECT_EQ(estimate(from, to, 0, true).damage.min, rangedBefore);
}

class SylvanLuckPerkDamageTest : public DamageCalculatorTestBase
{
protected:
	void SetUp() override
	{
		DamageCalculatorTestBase::SetUp();
		if(!vstd::contains(LIBRARY->modh->getActiveMods(), GameConstants::NEW_HORIZONS_MOD_SCOPE))
			GTEST_SKIP() << "Requires the New Horizons module";
	}

	void mapLoaded(CMap * loaded) override
	{
		TinyMapGameTest::mapLoaded(loaded);
		JsonNode legacyPerks(JsonPath::builtin("config/newHorizonsPerks"));
		legacyPerks.Struct().erase("sylvanTacticsPolicy");
		legacyPerks.setOverrideFlag(true);
		loaded->overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS_PERKS, legacyPerks);
	}
};

// ---- no factors at all ------------------------------------------------------------------------

/// The whole suite reads against this: angels have as much attack as defense, so two of them
/// cancel out and the stack deals exactly what its creatures are worth.
TEST_F(DamageCalculatorTest, EqualAttackAndDefenseLeaveCreatureDamageAlone)
{
	auto result = estimate(attacker(angel), defender(angel));

	EXPECT_EQ(result.damage.min, 5000);
	EXPECT_EQ(result.damage.max, 5000);
	EXPECT_EQ(result.kills.min, 25);
	EXPECT_EQ(result.kills.max, 25);
}

/// Titans span 40 to 60 damage, and shrug off the melee penalty their own shooter status would
/// otherwise bring, so the range passes through untouched.
TEST_F(DamageCalculatorTest, DamageRangeFollowsCreatureDamageRange)
{
	auto result = estimate(attacker(titan), defender(titan));

	EXPECT_EQ(result.damage.min, 4000);
	EXPECT_EQ(result.damage.max, 6000);
	EXPECT_EQ(result.kills.min, 13);
	EXPECT_EQ(result.kills.max, 20);
}

// ---- attack and defense ------------------------------------------------------------------------

TEST_F(DamageCalculatorTest, AttackAdvantageAddsFivePercentPerPoint)
{
	ASSERT_NO_FATAL_FAILURE(isolateIntrinsicCreatureStats());
	auto * source = attacker(angel);
	const auto * target = defender(angel);
	grant(source, BonusType::PRIMARY_SKILL, 10, BonusSubtypeID(PrimarySkill::ATTACK));
	ASSERT_EQ(source->getAttack(false), 30);
	ASSERT_EQ(target->getDefense(false), 20);

	auto result = estimate(source, target);

	EXPECT_EQ(result.damage.min, 7500);
	EXPECT_EQ(result.kills.min, 37);
}

TEST_F(DamageCalculatorTest, AttackAdvantageIsCappedAtThreeHundredPercent)
{
	ASSERT_NO_FATAL_FAILURE(isolateIntrinsicCreatureStats());
	auto * source = attacker(angel);
	const auto * target = defender(angel);
	grant(source, BonusType::PRIMARY_SKILL, 200, BonusSubtypeID(PrimarySkill::ATTACK));
	ASSERT_EQ(source->getAttack(false), 220);
	ASSERT_EQ(target->getDefense(false), 20);

	EXPECT_EQ(estimate(source, target).damage.min, 20000);
}

TEST_F(DamageCalculatorTest, DefenseAdvantageRemovesTwoAndAHalfPercentPerPoint)
{
	ASSERT_NO_FATAL_FAILURE(isolateIntrinsicCreatureStats());
	const auto * source = attacker(angel);
	auto * target = defender(angel);
	grant(target, BonusType::PRIMARY_SKILL, 10, BonusSubtypeID(PrimarySkill::DEFENSE));
	ASSERT_EQ(source->getAttack(false), 20);
	ASSERT_EQ(target->getDefense(false), 30);

	auto result = estimate(source, target);

	EXPECT_EQ(result.damage.min, 3750);
	EXPECT_EQ(result.kills.min, 18);
}

TEST_F(DamageCalculatorTest, DefenseAdvantageIsCappedAtSeventyPercent)
{
	ASSERT_NO_FATAL_FAILURE(isolateIntrinsicCreatureStats());
	const auto * source = attacker(angel);
	auto * target = defender(angel);
	grant(target, BonusType::PRIMARY_SKILL, 100, BonusSubtypeID(PrimarySkill::DEFENSE));
	ASSERT_EQ(source->getAttack(false), 20);
	ASSERT_EQ(target->getDefense(false), 120);

	EXPECT_EQ(estimate(source, target).damage.min, 1500);
}

/// Behemoths strip part of the defense of whatever they hit, and the ancient ones strip more.
TEST_F(DamageCalculatorTest, BehemothIgnoresPartOfTheTargetDefense)
{
	ASSERT_NO_FATAL_FAILURE(isolateIntrinsicCreatureStats());
	const auto * source = attacker(behemoth);
	const auto * target = defender(angel);
	ASSERT_EQ(source->getAttack(false), 17);
	ASSERT_EQ(target->getDefense(false), 20);
	// 40% of 20 defense, rounded up to 9, leaves 11 against 17 attack
	EXPECT_EQ(estimate(source, target).damage.min, 3900);
}

TEST_F(DamageCalculatorTest, AncientBehemothIgnoresMoreOfTheTargetDefense)
{
	ASSERT_NO_FATAL_FAILURE(isolateIntrinsicCreatureStats());
	const auto * source = attacker(ancientBehemoth);
	const auto * target = defender(angel);
	ASSERT_EQ(source->getAttack(false), 19);
	ASSERT_EQ(target->getDefense(false), 20);
	// 80% of 20 defense, rounded up to 17, leaves 3 against 19 attack
	EXPECT_EQ(estimate(source, target).damage.min, 5400);
}

/// No Heroes 3 creature lowers the attack of whoever strikes it, so the bonus is granted directly.
TEST_F(DamageCalculatorTest, EnemyAttackReductionLowersEffectiveAttack)
{
	ASSERT_NO_FATAL_FAILURE(isolateIntrinsicCreatureStats());
	const auto * source = attacker(angel);
	auto * target = defender(angel);
	ASSERT_EQ(source->getAttack(false), 20);
	ASSERT_EQ(target->getDefense(false), 20);
	grant(target, BonusType::ENEMY_ATTACK_REDUCTION, 50); // 20 attack halved to 10 against 20 defense

	EXPECT_EQ(estimate(source, target).damage.min, 3750);
}

/// What survives the reduction is rounded down, so a share that does not divide evenly costs the
/// attacker the whole point rather than half of one.
TEST_F(DamageCalculatorTest, EnemyAttackReductionRoundsTheRemainingAttackDown)
{
	ASSERT_NO_FATAL_FAILURE(isolateIntrinsicCreatureStats());
	auto * target = defender(angel);
	grant(target, BonusType::ENEMY_ATTACK_REDUCTION, 57); // 43% of 20 attack is 8.6, leaving 8

	EXPECT_EQ(estimate(attacker(angel), target).damage.min, 3500);
}

// ---- hero secondary skills ---------------------------------------------------------------------

namespace
{

struct SkillCase
{
	const char * name;
	const char * skill;
	int mastery;
	bool onDefender;   ///< armorer belongs to the side being hit
	const char * unit; ///< used on both sides, so attack and defense cancel out
	bool shooting;
	int64_t expectedMin;
	int64_t expectedMax;
};

}

class SecondarySkillDamageTest : public DamageCalculatorTestBase, public ::testing::WithParamInterface<SkillCase>
{
};

TEST_P(SecondarySkillDamageTest, scalesDamageByItsMastery)
{
	const auto & scenario = GetParam();

	setSkill(scenario.onDefender ? defenderSideHero : attackerSideHero, scenario.skill, scenario.mastery);

	const auto * source = attacker(scenario.unit);
	const auto * target = defender(scenario.unit, stackSize, BattleHex(scenario.shooting ? ordinaryShotHex : defenderHex));
	if(scenario.shooting)
	{
		ASSERT_NO_FATAL_FAILURE(assertOrdinaryShot(source, target));
	}
	auto result = estimate(source, target, 0, scenario.shooting);

	EXPECT_EQ(result.damage.min, scenario.expectedMin) << scenario.name;
	EXPECT_EQ(result.damage.max, scenario.expectedMax) << scenario.name;
}

INSTANTIATE_TEST_SUITE_P(Scenarios, SecondarySkillDamageTest, ::testing::Values(
	// 100 angels deal 5000 in melee before any skill applies
	SkillCase{"offenceBasic",     "offence", basic,    false, angel, false, 5500, 5500},
	SkillCase{"offenceAdvanced",  "offence", advanced, false, angel, false, 6000, 6000},
	SkillCase{"offenceExpert",    "offence", expert,   false, angel, false, 6500, 6500},

	// and take 5000 before the armorer of the defending hero cuts it down
	SkillCase{"armorerBasic",     "core:armorer", basic,    true,  angel, false, 4750, 4750},
	SkillCase{"armorerAdvanced",  "core:armorer", advanced, true,  angel, false, 4500, 4500},
	SkillCase{"armorerExpert",    "core:armorer", expert,   true,  angel, false, 4250, 4250},

	// 100 titans shoot for 4000..6000, and archery is worth more than offence at every mastery
	SkillCase{"archeryBasic",     "core:archery", basic,    false, titan, true,  4400, 6600},
	SkillCase{"archeryAdvanced",  "core:archery", advanced, false, titan, true,  5000, 7500},
	SkillCase{"archeryExpert",    "core:archery", expert,   false, titan, true,  6000, 9000},

	// each of the three only applies to the kind of attack it belongs to
	SkillCase{"offenceIgnoredWhenShooting", "offence", expert, false, titan, true,  4000, 6000},
	SkillCase{"archeryIgnoredInMelee",      "core:archery", expert, false, titan, false, 4000, 6000}
),
	[](const ::testing::TestParamInfo<SkillCase> & info) { return info.param.name; });

// ---- luck, death blow and the rest of the attack flags ------------------------------------------

namespace
{

struct FlagCase
{
	const char * name;
	bool lucky;
	bool deathBlow;
	bool unlucky;
	int64_t expected;
};

}

class AttackFlagDamageTest : public DamageCalculatorTestBase, public ::testing::WithParamInterface<FlagCase>
{
};

TEST_P(AttackFlagDamageTest, scalesDamage)
{
	const auto & scenario = GetParam();

	BattleAttackInfo info(attacker(angel), defender(angel), 0, false);
	info.luckyStrike = scenario.lucky;
	info.deathBlow = scenario.deathBlow;
	info.unluckyStrike = scenario.unlucky;

	EXPECT_EQ(battle()->calculateDmgRange(info).damage.min, scenario.expected) << scenario.name;
}

INSTANTIATE_TEST_SUITE_P(Scenarios, AttackFlagDamageTest, ::testing::Values(
	FlagCase{"plain",      false, false, false, 5000},
	FlagCase{"lucky",      true,  false, false, 10000},
	FlagCase{"deathBlow",  false, true,  false, 10000},
	FlagCase{"unlucky",    false, false, true,  2500},
	// luck adds to the attack factors and misfortune multiplies into the defense ones, so the two
	// are worked out apart from each other - here they happen to land back on the plain damage
	FlagCase{"luckyAndUnlucky", true, false, true, 5000}
),
	[](const ::testing::TestParamInfo<FlagCase> & info) { return info.param.name; });

namespace
{

struct SylvanLuckCase
{
	const char * name;
	int mastery;
	int64_t expected;
};

}

class SylvanLuckDamageTest : public DamageCalculatorTestBase, public ::testing::WithParamInterface<SylvanLuckCase>
{
};

TEST_P(SylvanLuckDamageTest, scalesLuckyStrikeAtEveryRank)
{
	const auto & scenario = GetParam();
	setSkill(attackerSideHero, "new-horizons:sylvanLuck", scenario.mastery);

	BattleAttackInfo info(attacker(angel), defender(angel), 0, false);
	info.luckyStrike = true;

	EXPECT_EQ(battle()->calculateDmgRange(info).damage.min, scenario.expected) << scenario.name;
}

TEST_F(DamageCalculatorTest, SylvanLuckDoesNotIncreaseOrdinaryAttackDamage)
{
	setSkill(attackerSideHero, "new-horizons:sylvanLuck", expert);

	EXPECT_EQ(estimate(attacker(angel), defender(angel)).damage.min, 5000);
}

INSTANTIATE_TEST_SUITE_P(Scenarios, SylvanLuckDamageTest, ::testing::Values(
	SylvanLuckCase{"basic", basic, 11250},
	SylvanLuckCase{"advanced", advanced, 13000},
	SylvanLuckCase{"expert", expert, 15000}
),
	[](const ::testing::TestParamInfo<SylvanLuckCase> & info) { return info.param.name; });

TEST_F(SylvanLuckPerkDamageTest, ElvenPrecisionAppliesToLuckyRangedDamage)
{
	battle()->terrainType = TerrainId(ETerrainId::DIRT);
	battle()->nodeHasChanged();
	setSkill(attackerSideHero, "new-horizons:sylvanLuck", basic);
	attackerSideHero->applyPerkSelection({"new-horizons:sylvanLuck", "new-horizons:sylvanLuck.elvenPrecision"});
	ASSERT_TRUE(attackerSideHero->hasActivePerk("new-horizons:sylvanLuck", "new-horizons:sylvanLuck.elvenPrecision"));

	const auto * source = attacker(titan);
	// Keep this shot outside the adjacent-shot penalty, but inside normal range.
	const auto * target = defender(angel, stackSize, BattleHex(attackerHex + 3));
	ASSERT_FALSE(source->isOnNativeTerrain());
	ASSERT_FALSE(target->isOnNativeTerrain());
	ASSERT_EQ(source->getAttack(true), 24);
	ASSERT_EQ(target->getDefense(true), 20);
	ASSERT_FALSE(source->getSurroundingHexes().contains(target->getPosition()));
	ASSERT_FALSE(battle()->battleHasDistancePenalty(source, source->getPosition(), target->getPosition()));
	BattleAttackInfo info(source, target, 0, true);
	info.luckyStrike = true;

	// The target has 20 defense, so Elven Precision removes exactly five points. The
	// regular 5% attack/defense factor then rises from 20% to 45% before the 2.25x
	// basic Sylvan Luck multiplier is applied: 4000 * (1 + .45 + 1.25) = 10800.
	const auto result = battle()->calculateDmgRange(info);
	EXPECT_EQ(result.damage.min, 10800);
	EXPECT_EQ(result.damage.max, 16200);
}

TEST_F(SylvanLuckPerkDamageTest, ElvenPrecisionDoesNotAffectOrdinaryRangedOrLuckyMelee)
{
	setSkill(attackerSideHero, "new-horizons:sylvanLuck", basic);
	const auto * source = attacker(titan);
	const auto * target = defender(angel, stackSize, BattleHex(attackerHex + 3));

	BattleAttackInfo ordinaryRanged(source, target, 0, true);
	BattleAttackInfo luckyMelee(source, target, 0, false);
	luckyMelee.luckyStrike = true;
	const auto ordinaryBefore = battle()->calculateDmgRange(ordinaryRanged).damage;
	const auto meleeBefore = battle()->calculateDmgRange(luckyMelee).damage;
	attackerSideHero->applyPerkSelection({"new-horizons:sylvanLuck", "new-horizons:sylvanLuck.elvenPrecision"});
	const auto ordinaryAfter = battle()->calculateDmgRange(ordinaryRanged).damage;
	EXPECT_EQ(ordinaryAfter.min, ordinaryBefore.min);
	EXPECT_EQ(ordinaryAfter.max, ordinaryBefore.max);

	const auto meleeAfter = battle()->calculateDmgRange(luckyMelee).damage;
	EXPECT_EQ(meleeAfter.min, meleeBefore.min);
	EXPECT_EQ(meleeAfter.max, meleeBefore.max);
}

// ---- jousting ----------------------------------------------------------------------------------

/// Champions gain 5% per hex charged, and black knights have exactly as much defense as a champion
/// has attack, so nothing else moves the number.
TEST_F(DamageCalculatorTest, JoustingScalesWithChargeDistance)
{
	ASSERT_NO_FATAL_FAILURE(isolateIntrinsicCreatureStats());
	const auto * source = attacker(champion);
	const auto * target = defender(blackKnight);
	ASSERT_EQ(source->getAttack(false), 16);
	ASSERT_EQ(target->getDefense(false), 16);
	const auto result = estimate(source, target, 4);

	EXPECT_EQ(result.damage.min, 2400);
	EXPECT_EQ(result.damage.max, 3000);
}

TEST_F(DamageCalculatorTest, JoustingNeedsAChargeToApply)
{
	ASSERT_NO_FATAL_FAILURE(isolateIntrinsicCreatureStats());
	const auto * source = attacker(champion);
	const auto * target = defender(blackKnight);
	ASSERT_EQ(source->getAttack(false), 16);
	ASSERT_EQ(target->getDefense(false), 16);
	const auto result = estimate(source, target, 0);

	EXPECT_EQ(result.damage.min, 2000);
	EXPECT_EQ(result.damage.max, 2500);
}

/// Pikemen are immune to a cavalry charge, so the same charge buys the champion nothing. Their
/// 5 defense against 16 attack is what the rest of the number is.
TEST_F(DamageCalculatorTest, ChargeImmunityBlocksJousting)
{
	const auto * source = attacker(champion);
	const auto * target = defender(pikeman);

	EXPECT_EQ(estimate(source, target, 4).damage.min, 3100);
	EXPECT_EQ(estimate(source, target, 4).damage.max, 3875);
}

// ---- hatred --------------------------------------------------------------------------------------

/// Archangels hate arch devils for half again as much damage, on top of their 2 points of attack
/// advantage over them.
TEST_F(DamageCalculatorTest, HateAddsDamageAgainstTheHatedCreature)
{
	ASSERT_NO_FATAL_FAILURE(isolateIntrinsicCreatureStats());
	const auto * source = attacker(archangel);
	const auto * target = defender(archDevil);
	ASSERT_EQ(source->getAttack(false), 30);
	ASSERT_EQ(target->getDefense(false), 28);
	EXPECT_EQ(estimate(source, target).damage.min, 8000);
}

TEST_F(DamageCalculatorTest, HateIsIgnoredAgainstEveryOtherCreature)
{
	// 10 points of attack over an angel, and no hatred of it
	EXPECT_EQ(estimate(attacker(archangel), defender(angel)).damage.min, 7500);
}

/// Hating a trait rather than a creature has no carrier in Heroes 3, so the test creature hates
/// everything that shoots - which a sharpshooter does, and a horned demon does not.
TEST_F(DamageCalculatorTest, HatedTraitAddsDamageAgainstCreaturesCarryingIt)
{
	const auto * source = attacker("vcmi-test:testDamageTraitHater");

	EXPECT_EQ(estimate(source, defender(sharpshooter)).damage.min, 1500);
}

TEST_F(DamageCalculatorTest, HatedTraitIsIgnoredAgainstCreaturesWithoutIt)
{
	const auto * source = attacker("vcmi-test:testDamageTraitHater");

	EXPECT_EQ(estimate(source, defender(hornedDemon)).damage.min, 1000);
}

// ---- revenge ---------------------------------------------------------------------------------

TEST_F(DamageCalculatorTest, RevengeAddsNothingToAnUnharmedStack)
{
	EXPECT_EQ(estimate(attacker("vcmi-test:testDamageRevenge"), defender(hornedDemon)).damage.min, 1000);
}

TEST_F(DamageCalculatorTest, RevengeGrowsAsTheStackIsWornDown)
{
	auto * source = attacker("vcmi-test:testDamageRevenge");

	int64_t inflicted = 75 * 100; // 100 creatures of 100 health down to 25
	source->damage(inflicted);
	ASSERT_EQ(source->getCount(), 25);

	// sqrt(101 * 100 / (2500 + 100) - 1) = +169.84%, over a base of 25 * 10
	EXPECT_EQ(estimate(source, defender(hornedDemon)).damage.min, 674);
}

// ---- attacking from behind ---------------------------------------------------------------------

TEST_F(DamageCalculatorTest, VulnerableFromBackAppliesWhenTheAttackerHasToTurnAround)
{
	// the attacker stands on the far side of its target, so it has to reverse in order to strike
	const auto * source = attacker(hornedDemon, stackSize, BattleHex(behindHex));
	const auto * target = defender("vcmi-test:testDamageVulnerableBack");

	auto result = estimate(source, target);

	EXPECT_EQ(result.damage.min, 1050);
	EXPECT_EQ(result.damage.max, 1350);
}

TEST_F(DamageCalculatorTest, VulnerableFromBackIsIgnoredFromTheFront)
{
	const auto * source = attacker(hornedDemon);
	const auto * target = defender("vcmi-test:testDamageVulnerableBack");

	auto result = estimate(source, target);

	EXPECT_EQ(result.damage.min, 700);
	EXPECT_EQ(result.damage.max, 900);
}

// ---- damage reduction --------------------------------------------------------------------------

namespace
{

/// Shield and Air Shield reduce damage through the same bonus and differ only in the kind of attack
/// their subtype answers. Both are cast for real, so how much they take off is whatever their own
/// configuration says at the mastery they were cast at.
struct ReductionCase
{
	const char * name;
	SpellID spell;
	int mastery;
	bool shooting;
	int64_t expected;
};

}

class DamageReductionTest : public HistoricalSpellDamageTest, public ::testing::WithParamInterface<ReductionCase>
{
};

TEST_P(DamageReductionTest, reducesDamageOfTheMatchingAttack)
{
	const auto & scenario = GetParam();

	// titans shoot and ignore the melee penalty, so the same pair works for both kinds of attack
	const auto * target = defender(titan, stackSize, BattleHex(scenario.shooting ? ordinaryShotHex : defenderHex));

	// both spells are for the caster's own side, so the shielded stack is shielded by its own hero
	cast(defenderSideHero, scenario.spell, target, scenario.mastery);

	const auto * source = attacker(titan);
	if(scenario.shooting)
	{
		ASSERT_NO_FATAL_FAILURE(assertOrdinaryShot(source, target));
	}
	EXPECT_EQ(estimate(source, target, 0, scenario.shooting).damage.min, scenario.expected) << scenario.name;
}

INSTANTIATE_TEST_SUITE_P(Scenarios, DamageReductionTest, ::testing::Values(
	// 100 titans deal 4000 before any reduction. Shield takes off 15% and 30% at expert mastery
	ReductionCase{"shieldAgainstMelee",       SpellID::SHIELD,     MasteryLevel::NONE,   false, 3400},
	ReductionCase{"expertShieldAgainstMelee", SpellID::SHIELD,     MasteryLevel::EXPERT, false, 2800},
	ReductionCase{"shieldIgnoredWhenShot",    SpellID::SHIELD,     MasteryLevel::EXPERT, true,  4000},

	// and Air Shield 25% and 50%
	ReductionCase{"airShieldAgainstShots",       SpellID::AIR_SHIELD, MasteryLevel::NONE,   true,  3000},
	ReductionCase{"expertAirShieldAgainstShots", SpellID::AIR_SHIELD, MasteryLevel::EXPERT, true,  2000},
	ReductionCase{"airShieldIgnoredInMelee",     SpellID::AIR_SHIELD, MasteryLevel::EXPERT, false, 4000}
),
	[](const ::testing::TestParamInfo<ReductionCase> & info) { return info.param.name; });

/// The stone gaze of a medusa reduces every kind of damage, and comes from a spell rather than from
/// an ability. That is what tells it apart from armorer, which reads the same bonus type and would
/// leave 1000 rather than 2000 were the two counted together.
TEST_F(DamageCalculatorTest, PetrificationReducesDamageWithoutCountingAsArmorer)
{
	const auto * target = defender(titan);
	const auto * medusaCaster = attacker(medusa, 1, BattleHex(attackerHex - 3));
	const auto stoneGaze = SpellID(SpellID::STONE_GAZE);
	const auto trigger = medusaCaster->getBonus(Selector::typeSubtype(
		BonusType::SPELL_AFTER_ATTACK, BonusSubtypeID(stoneGaze)));
	ASSERT_NE(trigger, nullptr);
	ASSERT_EQ(trigger->val, 20);
	ASSERT_NE(trigger->parameters, nullptr);
	ASSERT_TRUE(trigger->parameters->isVector());
	const auto & metadata = trigger->parameters->toVector();
	ASSERT_GE(metadata.size(), 2u);
	ASSERT_EQ(metadata[0], 0);
	ASSERT_EQ(metadata[1], 2);
	ASSERT_FALSE(target->hasBonus(Selector::source(BonusSource::SPELL_EFFECT, BonusSourceID(stoneGaze))));
	// Exercise the real creature-effect producer, not the random proc incidence.
	spells::AbilityCaster caster(medusaCaster, metadata[0]);
	spells::BattleCast passive(battle(), &caster, spells::Mode::PASSIVE, stoneGaze.toSpell());
	spells::Target destination;
	destination.emplace_back(target);
	auto mechanics = stoneGaze.toSpell()->battleMechanics(&passive);
	ASSERT_TRUE(mechanics->canBeCastAt(destination));
	passive.cast(gameHandler->spellEnv.get(), destination);
	const auto effect = target->getBonus(Selector::source(BonusSource::SPELL_EFFECT,
		BonusSourceID(stoneGaze)).And(Selector::type()(BonusType::GENERAL_DAMAGE_REDUCTION)));
	ASSERT_NE(effect, nullptr);
	EXPECT_EQ(effect->val, 50);

	EXPECT_EQ(estimate(attacker(titan), target).damage.min, 2000);
}

/// Blindness lowers the attack of whoever is under it, whatever they strike.
TEST_F(HistoricalSpellDamageTest, BlindnessLowersTheDamageOfItsBearer)
{
	const auto * source = attacker(angel);

	// a hostile spell, so it is the other hero that casts it
	cast(defenderSideHero, SpellID::BLIND, source, MasteryLevel::BASIC);

	EXPECT_EQ(estimate(source, defender(angel)).damage.min, 2500);
}

/// A reduction that swallows the whole attack still leaves the one point of damage every hit deals.
/// No spell reduces damage that far, so the bonus is granted directly.
TEST_F(HistoricalPhysicalReductionTest, DamageNeverDropsBelowOne)
{
	ASSERT_EQ(newHorizonsMagic::physicalDamageReductionCapPercent(battle()->getMagicRules()), -1);
	auto * target = defender(titan);
	grant(target, BonusType::GENERAL_DAMAGE_REDUCTION, 100, BonusSubtypeID(BonusCustomSubtype::damageTypeMelee));

	EXPECT_EQ(estimate(attacker(titan), target).damage.min, 1);
}

TEST_F(NewHorizonsPhysicalReductionTest, FullMeleeReductionRetainsCurrentEightyPercentCap)
{
	ASSERT_EQ(newHorizonsMagic::physicalDamageReductionCapPercent(battle()->getMagicRules()), 80);
	auto * target = defender(titan);
	grant(target, BonusType::GENERAL_DAMAGE_REDUCTION, 100, BonusSubtypeID(BonusCustomSubtype::damageTypeMelee));

	EXPECT_EQ(estimate(attacker(titan), target).damage.min, 800);
}

/// A reduction limited to ranged combat has no business applying to a melee attack.
TEST_F(DamageCalculatorTest, AttackReductionRespectsItsCombatLimiter)
{
	auto * source = attacker(angel);
	auto bonus = std::make_shared<Bonus>(BonusDuration::PERMANENT, BonusType::GENERAL_ATTACK_REDUCTION, BonusSource::OTHER, 50, BonusSourceID());
	bonus->effectRange = BonusLimitEffect::ONLY_DISTANCE_FIGHT;
	source->addNewBonus(bonus);

	EXPECT_EQ(estimate(source, defender(angel)).damage.min, 5000);
}

/// Forgetfulness only ever bites a shot. Medusas carry it well: they shoot, they ignore the melee
/// penalty that would otherwise muddy the melee half of this, and unlike titans they are not immune
/// to mind spells, which the spell refuses to be cast on.
TEST_F(LegacyForgetfulnessDamageTest, ForgetfulnessHalvesRangedDamage)
{
	const auto * source = attacker(medusa);
	const auto * target = defender(medusa);
	const auto before = estimate(source, target, 0, true).damage.min;
	ASSERT_GT(before, 0);
	cast(defenderSideHero, SpellID::FORGETFULNESS, source);

	EXPECT_EQ(estimate(source, target, 0, true).damage.min, before / 2);
}

TEST_F(LegacyForgetfulnessDamageTest, ForgetfulnessIsIgnoredInMelee)
{
	const auto * source = attacker(medusa);
	cast(defenderSideHero, SpellID::FORGETFULNESS, source);

	EXPECT_EQ(estimate(source, defender(medusa)).damage.min, 600);
}

// ---- range penalties -----------------------------------------------------------------------------

namespace
{

struct RangeCase
{
	const char * name;
	const char * shooter;
	const char * target;
	bool shooting;
	bool distant;
	int64_t expectedMin;
	int64_t expectedMax;
};

}

class RangePenaltyDamageTest : public DamageCalculatorTestBase, public ::testing::WithParamInterface<RangeCase>
{
};

TEST_P(RangePenaltyDamageTest, halvesPenalisedAttacks)
{
	const auto & scenario = GetParam();

	// Grass would grant the Crusader extra Defense against the neutral Sharpshooter.
	battle()->terrainType = TerrainId(ETerrainId::DIRT);
	battle()->nodeHasChanged();
	const auto * source = attacker(scenario.shooter, stackSize, BattleHex(scenario.distant ? nearEdgeHex : attackerHex));
	auto * target = defender(scenario.target, stackSize, BattleHex(scenario.distant ? farEdgeHex : defenderHex));
	if(scenario.shooting && !scenario.distant)
	{
		// Check the adjacent shot first, then the same pair at ordinary range.
		ASSERT_TRUE(source->getSurroundingHexes().contains(target->getPosition()));
		const auto adjacent = estimate(source, target, 0, true);
		EXPECT_EQ(adjacent.damage.min, scenario.expectedMin / 2);
		EXPECT_EQ(adjacent.damage.max, scenario.expectedMax / 2);
		target->setPosition(BattleHex(ordinaryShotHex));
		ASSERT_NO_FATAL_FAILURE(assertOrdinaryShot(source, target));
	}

	auto result = estimate(source, target, 0, scenario.shooting);

	EXPECT_EQ(result.damage.min, scenario.expectedMin) << scenario.name;
	EXPECT_EQ(result.damage.max, scenario.expectedMax) << scenario.name;
}

INSTANTIATE_TEST_SUITE_P(Scenarios, RangePenaltyDamageTest, ::testing::Values(
	// monks have as much attack as a crusader has defense, and shoot for 1000..1200 unpenalised
	RangeCase{"monkShootsPointBlank", monk, crusader, true,  false, 1000, 1200},
	RangeCase{"monkShootsFromAfar",   monk, crusader, true,  true,   500,  600},
	RangeCase{"monkStruckInMelee",    monk, crusader, false, false,  500,  600},

	// sharpshooters carry their own answer to the distance penalty
	RangeCase{"sharpshooterShootsFromAfar", sharpshooter, crusader, true, true, 800, 1000},

	// titans ignore the melee penalty instead
	RangeCase{"titanStrikesInMelee", titan, titan, false, false, 4000, 6000}
),
	[](const ::testing::TestParamInfo<RangeCase> & info) { return info.param.name; });

// ---- the elementals that halve their own damage ----------------------------------------------------

/// Magic elementals deal half damage to anything immune to spells of level five, which black
/// dragons are and angels are not.
TEST_F(DamageCalculatorTest, MagicElementalHalvesDamageAgainstHighLevelSpellImmunity)
{
	ASSERT_NO_FATAL_FAILURE(isolateIntrinsicCreatureStats());
	const auto * source = attacker(magicElemental);
	const auto * target = defender(blackDragon);
	ASSERT_EQ(source->getAttack(false), 15);
	ASSERT_EQ(target->getDefense(false), 25);
	ASSERT_TRUE(target->hasBonusOfType(BonusType::LEVEL_SPELL_IMMUNITY));
	auto result = estimate(source, target);

	EXPECT_EQ(result.damage.min, 562);
	EXPECT_EQ(result.damage.max, 937);
}

TEST_F(DamageCalculatorTest, MagicElementalDealsFullDamageToEverythingElse)
{
	auto result = estimate(attacker(magicElemental), defender(angel));

	EXPECT_EQ(result.damage.min, 1312);
	EXPECT_EQ(result.damage.max, 2187);
}

/// Psychic elementals do the same against anything immune to mind spells, such as giants.
TEST_F(DamageCalculatorTest, PsychicElementalHalvesDamageAgainstMindImmunity)
{
	// Academy is sand-native in NH; Dirt is non-native to both subjects in either profile.
	ASSERT_NO_FATAL_FAILURE(isolateIntrinsicCreatureStats(TerrainId(ETerrainId::DIRT)));
	const auto * source = attacker(psychicElemental);
	const auto * target = defender(giant);
	ASSERT_FALSE(source->isOnNativeTerrain());
	ASSERT_FALSE(target->isOnNativeTerrain());
	ASSERT_EQ(source->getAttack(false), 15);
	ASSERT_EQ(target->getDefense(false), 16);
	ASSERT_TRUE(target->hasBonusOfType(BonusType::MIND_IMMUNITY));
	auto result = estimate(source, target);

	EXPECT_EQ(result.damage.min, 487);
	EXPECT_EQ(result.damage.max, 975);
}

TEST_F(DamageCalculatorTest, PsychicElementalDealsFullDamageToEverythingElse)
{
	auto result = estimate(attacker(psychicElemental), defender(angel));

	EXPECT_EQ(result.damage.min, 875);
	EXPECT_EQ(result.damage.max, 1750);
}

// ---- the ballista and its artillery bonus ------------------------------------------------------

/// Artillery doubles what a ballista deals on the shots that roll for it. Its base damage also
/// scales with the attack of its hero, which is zero here, so 100 ballistae shoot for 200..300.
TEST_F(HistoricalMachineDamageTest, ArtilleryDoublesTheDamageOfADoubleDamageShot)
{
	setSkill(attackerSideHero, "artillery", expert);
	const auto * source = attacker(ballista);
	const auto * target = defender(hornedDemon, stackSize, BattleHex(attackerHex + 3));
	ASSERT_FALSE(source->getSurroundingHexes().contains(target->getPosition()));
	ASSERT_FALSE(battle()->battleHasDistancePenalty(source, source->getPosition(), target->getPosition()));
	ASSERT_EQ(source->getAttack(true), 10);
	ASSERT_EQ(target->getDefense(true), 10);

	BattleAttackInfo info(source, target, 0, true);
	info.doubleDamage = true;
	auto result = battle()->calculateDmgRange(info);

	EXPECT_EQ(result.damage.min, 400);
	EXPECT_EQ(result.damage.max, 600);
}

TEST_F(HistoricalMachineDamageTest, ArtilleryIsIgnoredOnAnOrdinaryShot)
{
	setSkill(attackerSideHero, "artillery", expert);
	const auto * source = attacker(ballista);
	const auto * target = defender(hornedDemon, stackSize, BattleHex(attackerHex + 3));
	ASSERT_FALSE(source->getSurroundingHexes().contains(target->getPosition()));
	ASSERT_FALSE(battle()->battleHasDistancePenalty(source, source->getPosition(), target->getPosition()));
	ASSERT_EQ(source->getAttack(true), 10);
	ASSERT_EQ(target->getDefense(true), 10);

	auto result = estimate(source, target, 0, true);

	EXPECT_EQ(result.damage.min, 200);
	EXPECT_EQ(result.damage.max, 300);
}

// ---- base damage: bless and curse ---------------------------------------------------------------

TEST_F(HistoricalSpellDamageTest, BlessCollapsesTheRangeOntoItsMaximum)
{
	const auto * source = attacker(titan);
	cast(attackerSideHero, SpellID(SpellID::BLESS), source);

	auto result = estimate(source, defender(titan));

	EXPECT_EQ(result.damage.min, 6000);
	EXPECT_EQ(result.damage.max, 6000);
}

TEST_F(HistoricalSpellDamageTest, CurseCollapsesTheRangeOntoItsMinimum)
{
	const auto * source = attacker(titan);

	// a hostile spell, so it is the other hero that casts it
	cast(defenderSideHero, SpellID(SpellID::CURSE), source);

	auto result = estimate(source, defender(titan));

	EXPECT_EQ(result.damage.min, 4000);
	EXPECT_EQ(result.damage.max, 4000);
}

/// From advanced mastery the spell shifts the whole range by a point before collapsing it, which is
/// what makes an expert blessing worth more than a plain one.
TEST_F(HistoricalSpellDamageTest, ExpertBlessAddsAPointBeforeCollapsing)
{
	const auto * source = attacker(titan);
	cast(attackerSideHero, SpellID(SpellID::BLESS), source, MasteryLevel::EXPERT); // 40..60 becomes 41..61

	auto result = estimate(source, defender(titan));

	EXPECT_EQ(result.damage.min, 6100);
	EXPECT_EQ(result.damage.max, 6100);
}

TEST_F(HistoricalSpellDamageTest, ExpertCurseTakesAPointBeforeCollapsing)
{
	const auto * source = attacker(titan);
	cast(defenderSideHero, SpellID(SpellID::CURSE), source, MasteryLevel::EXPERT); // 40..60 becomes 39..59

	auto result = estimate(source, defender(titan));

	EXPECT_EQ(result.damage.min, 3900);
	EXPECT_EQ(result.damage.max, 3900);
}

// ---- damage cap ----------------------------------------------------------------------------------

TEST_F(DamageCalculatorTest, DamageCapLimitsBothDamageAndCasualties)
{
	// capped at 10% of one creature's 100 health, so a killing blow becomes a scratch
	auto result = estimate(attacker(hornedDemon), defender("vcmi-test:testDamageCapped"));

	EXPECT_EQ(result.damage.min, 10);
	EXPECT_EQ(result.damage.max, 10);
	EXPECT_EQ(result.kills.min, 0);
	EXPECT_EQ(result.kills.max, 0);
}

// ---- casualties ------------------------------------------------------------------------------------

namespace
{

struct CasualtyCase
{
	const char * name;
	int32_t attackerCount;
	int32_t defenderCount;
	int64_t woundTopCreature; ///< health taken off the defender before the attack
	int64_t expectedDamage;
	int32_t expectedKills;
};

}

class CasualtiesTest : public DamageCalculatorTestBase, public ::testing::WithParamInterface<CasualtyCase>
{
};

TEST_P(CasualtiesTest, countsWholeCreaturesOnly)
{
	const auto & scenario = GetParam();

	const auto * source = attacker(angel, scenario.attackerCount);
	auto * target = defender(angel, scenario.defenderCount);

	if(scenario.woundTopCreature > 0)
	{
		int64_t inflicted = scenario.woundTopCreature;
		target->damage(inflicted);
	}

	auto result = estimate(source, target);

	EXPECT_EQ(result.damage.min, scenario.expectedDamage) << scenario.name;
	EXPECT_EQ(result.kills.min, scenario.expectedKills) << scenario.name;
}

INSTANTIATE_TEST_SUITE_P(Scenarios, CasualtiesTest, ::testing::Values(
	// angels have 200 health each and deal a flat 50 damage
	CasualtyCase{"tooLittleToKillAnything",   3,    100, 0,   150,   0},
	CasualtyCase{"exactlyOneCreature",        4,    100, 0,   200,   1},
	CasualtyCase{"remainderIsNotACasualty",   5,    100, 0,   250,   1},
	CasualtyCase{"woundedTopCreatureFallsFirst", 7, 100, 100, 350,   2},
	CasualtyCase{"cannotExceedTheStackAttacked", 1000, 10, 0, 50000, 10}
),
	[](const ::testing::TestParamInfo<CasualtyCase> & info) { return info.param.name; });

// ---- air shield ------------------------------------------------------------------------------------

/// Air Shield costs the shooter what its own damage reduction says and nothing more. It used to
/// impose the distance penalty on top of that, off a check that compared the value of the bonus - a
/// percentage - against MasteryLevel::ADVANCED, so every Air Shield of every mastery halved the shot
/// a second time.
TEST_F(HistoricalSpellDamageTest, AirShieldOnlyReducesDamageByItsOwnValue)
{
	const auto * source = attacker(titan);
	const auto * target = defender(titan, stackSize, BattleHex(attackerHex + 3));
	ASSERT_FALSE(source->getSurroundingHexes().contains(target->getPosition()));
	ASSERT_FALSE(battle()->battleHasDistancePenalty(source, source->getPosition(), target->getPosition()));
	ASSERT_EQ(source->getAttack(true), 24);
	ASSERT_EQ(target->getDefense(true), 24);
	cast(defenderSideHero, SpellID::AIR_SHIELD, target, MasteryLevel::EXPERT);

	// Neither adjacency nor distance penalises this shot; only Air Shield does.
	EXPECT_EQ(estimate(source, target, 0, true).damage.min, 2000);
}

/// A shot from across the field is penalised the once, whether or not the target is shielded.
TEST_F(HistoricalSpellDamageTest, AirShieldDoesNotDeepenTheDistancePenalty)
{
	const auto * source = attacker(titan, stackSize, BattleHex(nearEdgeHex));
	const auto * target = defender(titan, stackSize, BattleHex(farEdgeHex));
	cast(defenderSideHero, SpellID::AIR_SHIELD, target, MasteryLevel::EXPERT);

	EXPECT_EQ(estimate(source, target, 0, true).damage.min, 1000);
}

// ---- frenzy ------------------------------------------------------------------------------------

/// Frenzy trades the defense of its bearer for attack. A behemoth makes whatever it fights ignore
/// part of its own defense, so there is that much less to trade: 20 defense less the 9 a behemoth
/// takes off leaves 11 to convert, for 31 attack against 17 defense.
TEST_F(HistoricalSpellDamageTest, FrenzyBoostIsBuiltOnTheDefenceABehemothLeaves)
{
	const auto * source = attacker(angel);
	cast(attackerSideHero, SpellID(SpellID::FRENZY), source);

	EXPECT_EQ(estimate(source, defender(behemoth)).damage.min, 8500);
}

/// An ancient behemoth takes off 17, leaving 3 to convert, for 23 attack against 19 defense.
TEST_F(HistoricalSpellDamageTest, FrenzyBoostIsBuiltOnTheDefenceAnAncientBehemothLeaves)
{
	const auto * source = attacker(angel);
	cast(attackerSideHero, SpellID(SpellID::FRENZY), source);

	EXPECT_EQ(estimate(source, defender(ancientBehemoth)).damage.min, 6000);
}

/// Against anything without such an ability the whole defense is converted.
TEST_F(HistoricalSpellDamageTest, FrenzyConvertsTheWholeDefenceIntoAttack)
{
	const auto * source = attacker(angel);
	cast(attackerSideHero, SpellID(SpellID::FRENZY), source); // 20 attack plus 20 defense against 20

	EXPECT_EQ(estimate(source, defender(angel)).damage.min, 10000);
}

/// An advanced frenzy converts half again as much, for 50 attack against 20 defense.
TEST_F(HistoricalSpellDamageTest, AdvancedFrenzyConvertsHalfAgainAsMuchDefence)
{
	const auto * source = attacker(angel);
	cast(attackerSideHero, SpellID(SpellID::FRENZY), source, MasteryLevel::ADVANCED);

	EXPECT_EQ(estimate(source, defender(angel)).damage.min, 12500);
}

/// And the unit that spent its defense has none left when it is the one being hit.
TEST_F(HistoricalSpellDamageTest, FrenzyLeavesItsBearerWithNoDefence)
{
	const auto * target = defender(angel);
	cast(defenderSideHero, SpellID(SpellID::FRENZY), target);

	// 20 attack against no defense at all is worth +100%
	EXPECT_EQ(estimate(attacker(angel), target).damage.min, 10000);
}

// ---- slayer --------------------------------------------------------------------------------------

namespace
{

struct SlayerCase
{
	const char * name;
	int mastery;
	const char * target;
	int64_t expected;
};

}

class SlayerDamageTest : public HistoricalSpellDamageTest, public ::testing::WithParamInterface<SlayerCase>
{
};

TEST_P(SlayerDamageTest, appliesOnlyWithinItsMastery)
{
	const auto & scenario = GetParam();

	const auto * source = attacker(angel);
	cast(attackerSideHero, SpellID(SpellID::SLAYER), source, scenario.mastery);

	EXPECT_EQ(estimate(source, defender(scenario.target)).damage.min, scenario.expected) << scenario.name;
}

INSTANTIATE_TEST_SUITE_P(Scenarios, SlayerDamageTest, ::testing::Values(
	// angels are kings of the second level, and the 8 points of attack the spell grants are worth
	// +40% over their 20 defense - but only from the mastery that reaches a king that high
	SlayerCase{"masteryBelowTheKing",  MasteryLevel::NONE,     angel, 5000},
	SlayerCase{"basicIsStillTooLow",   MasteryLevel::BASIC,    angel, 5000},
	SlayerCase{"masteryCoversTheKing", MasteryLevel::ADVANCED, angel, 7000},
	SlayerCase{"masteryAboveTheKing",  MasteryLevel::EXPERT,   angel, 7000},
	// a demon is no king at all, so the spell buys nothing - the number is the attack advantage
	// of 20 over its 10 defense
	SlayerCase{"targetIsNoKing",       MasteryLevel::EXPERT,   demon, 7500}
),
	[](const ::testing::TestParamInfo<SlayerCase> & info) { return info.param.name; });

// ---- sign of a factor ---------------------------------------------------------------------------

/// A factor is read by its sign rather than by where it came from, so a mod that gives a
/// damage-raising bonus a negative value gets a mitigating factor out of it - and mitigation
/// multiplies rather than eating into the other boosts. Granted directly because nothing in the
/// game ships a bonus with such a value.
TEST_F(DamageCalculatorTest, ABoostTurnedNegativeMitigatesInsteadOfCancellingOtherBoosts)
{
	auto * source = attacker(hornedDemon);
	grant(source, BonusType::GENERAL_DAMAGE_PREMY, 100);
	grant(source, BonusType::PERCENTAGE_DAMAGE_BOOST, -25, BonusSubtypeID(BonusCustomSubtype::damageTypeMelee));

	// 700 doubled and then cut by a quarter. Were the two summed instead, this would be 1225
	auto result = estimate(source, defender(hornedDemon));

	EXPECT_EQ(result.damage.min, 1050);
	EXPECT_EQ(result.damage.max, 1350);
}
