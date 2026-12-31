/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "../server/battles/HeroCommandFixture.h"
#include "../SpellPointTestUtils.h"
#include "../../lib/GameLibrary.h"
#include "../../lib/battle/NewHorizonsPlague.h"
#include "../../lib/battle/CObstacleInstance.h"
#include "../../lib/modding/CModHandler.h"
#include "../../lib/spells/CSpell.h"
#include "../../lib/spells/ISpellMechanics.h"
#include "../../lib/spells/NewHorizonsMagic.h"
#include "../../lib/spells/ObstacleCasterProxy.h"
#include "../../lib/spells/SpellDamageBonuses.h"
#include "../../lib/spells/SpellEffectPreview.h"
#include "../../lib/spells/effects/Effect.h"

// How a hero's bonuses to spell damage combine: spellDamageBonusesCombine of the magic rules.

TEST(SpellDamageBonuses, NoBonusCountsForTheBonusPartOfTheDamage)
{
	using namespace newHorizonsSpellDamage;
	EXPECT_EQ(increased(1000, {0, 6000}), 1600);
	EXPECT_EQ(increased(1000, {400, 6000}), 1360);
	EXPECT_EQ(increased(1000, {1000, 6000}), 1000);
	EXPECT_EQ(increased(1000, {5000, 6000}), 1000) << "never less than the damage itself";
	EXPECT_EQ(increased(1000, {-5, 6000}), 1600);
	EXPECT_EQ(increased(1000, {0, -20000}), 0);
	EXPECT_EQ(increased(0, {0, 6000}), 0);
	EXPECT_EQ(increased(std::numeric_limits<int64_t>::max() - 5, {0, 6000}), std::numeric_limits<int64_t>::max());
}

TEST(SpellDamageBonuses, RulesWithoutTheSettingMultiply)
{
	VCMI_TEST_REQUIRE_ORIGINAL_DATA();
	JsonNode rules(JsonPath::builtin("config/newHorizonsMagic"));
	EXPECT_TRUE(newHorizonsSpellDamage::bonusesAdd(rules)) << "the module adds";
	for(const auto * value : {"add", "multiply"})
	{
		rules["spellDamageBonusesCombine"].String() = value;
		EXPECT_NO_THROW(newHorizonsMagic::validateRules(rules));
	}
	EXPECT_FALSE(newHorizonsSpellDamage::bonusesAdd(rules));
	rules["spellDamageBonusesCombine"].String() = "other";
	EXPECT_THROW(newHorizonsMagic::validateRules(rules), std::runtime_error);
	rules.Struct().erase("spellDamageBonusesCombine");
	EXPECT_NO_THROW(newHorizonsMagic::validateRules(rules));
	EXPECT_FALSE(newHorizonsSpellDamage::bonusesAdd(rules));
	EXPECT_FALSE(newHorizonsSpellDamage::bonusesAdd(JsonNode()));
}

class SpellDamageBonusesCombineTest : public HeroCommandFixture
{
protected:
	std::string combine = "add";
	CStack * target = nullptr;

	void SetUp() override
	{
		HeroCommandFixture::SetUp();
		if(!vstd::contains(LIBRARY->modh->getActiveMods(), GameConstants::NEW_HORIZONS_MOD_SCOPE))
			GTEST_SKIP() << "Requires the New Horizons content module";
	}
	void mapLoaded(CMap * loaded) override
	{
		HeroCommandFixture::mapLoaded(loaded);
		loaded->overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS, JsonNode(JsonPath::builtin("config/newHorizonsHeroes")));
		loaded->overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS_PERKS, JsonNode(JsonPath::builtin("config/newHorizonsPerks")));
		JsonNode magic(JsonPath::builtin("config/newHorizonsMagic"));
		magic["spellDamageBonusesCombine"].String() = combine;
		loaded->overrideGameSetting(EGameSettings::MAGIC_NEW_HORIZONS, magic);
	}
	void learn(const std::string & skill, std::initializer_list<const char *> perks)
	{
		const SecondarySkill id(SecondarySkill::decode("new-horizons:" + skill));
		ASSERT_TRUE(id.hasValue());
		int rank = MasteryLevel::BASIC;
		for(const auto * perk : perks)
		{
			attackerSideHero->setSecSkillLevel(id, rank++, ChangeValueMode::ABSOLUTE);
			attackerSideHero->applyPerkSelection({"new-horizons:" + skill, "new-horizons:" + skill + "." + perk});
			ASSERT_TRUE(attackerSideHero->hasActivePerk("new-horizons:" + skill, "new-horizons:" + skill + "." + perk)) << perk;
		}
		attackerSideHero->setSecSkillLevel(id, MasteryLevel::EXPERT, ChangeValueMode::ABSOLUTE);
	}
	void bonus(BonusType type, int value, BonusSubtypeID subtype = {})
	{
		attackerSideHero->addNewBonus(std::make_shared<Bonus>(BonusDuration::PERMANENT, type, BonusSource::OTHER, value, BonusSourceID(), subtype));
	}
	/// To the Spell Power part: School 45, Spellcraft 30, Stormcaller 15 (lightning), Empower 25 (dear spells),
	/// Worldroot 10. To the whole damage: 20 of the hero, 15 of an item, Arcane Insight 25, Archmage 20 (level 4 and 5).
	void prepare(bool powerBonuses, bool wholeBonuses)
	{
		startGame();
		attackerSideHero->setHeroType(HeroTypeID(HeroTypeID::decode("core:neela")));
		attackerSideHero->setPrimarySkill(PrimarySkill::SPELL_POWER, 20, ChangeValueMode::ABSOLUTE);
		if(powerBonuses)
		{
			ASSERT_NO_FATAL_FAILURE(learn("spellcraft", {"spellPenetration", "empowerSpell"}));
			ASSERT_NO_FATAL_FAILURE(learn("havocMagic", {"stormcaller"}));
			ASSERT_NO_FATAL_FAILURE(learn("natureMagic", {"herbalist", "geomancer", "worldroot"}));
			ASSERT_NO_FATAL_FAILURE(learn("sorceryMagic", {}));
			ASSERT_NO_FATAL_FAILURE(learn("shadowMagic", {}));
		}
		if(wholeBonuses)
		{
			ASSERT_NO_FATAL_FAILURE(learn("wisdom", {"arcaneMomentum", "arcaneInsight", "archmage"}));
			bonus(BonusType::SPELL_DAMAGE, 20, BonusSubtypeID(SpellSchool::ANY));
			bonus(BonusType::ELEMENTAL_SPELL_DAMAGE, 15);
		}
		giveArtifact(attackerSideHero, ArtifactID::SPELLBOOK, ArtifactPosition::SPELLBOOK);
		for(const auto * key : {"core:magicArrow", "core:lightningBolt", "core:chainLightning", "new-horizons:naturesWrath",
			"new-horizons:plague", "core:fireWall"})
			attackerSideHero->addSpellToSpellbook(SpellID(SpellID::decode(key)));
		setTestSpellPointTotal(attackerSideHero, 1000);
		startBattle();
		BattleUnitsChanged remove;
		remove.battleID = BattleID(0);
		for(const auto * unit : battle()->battleGetAllUnits(false))
			remove.changedStacks.emplace_back(unit->unitId(), UnitChanges::EOperation::REMOVE);
		gameHandler->sendAndApply(remove);
		auto * own = addStack(BattleSide::ATTACKER, creatureByName("core:pikeman"), BattleHex(2, 5), 100);
		target = addStack(BattleSide::DEFENDER, creatureByName("core:pikeman"), BattleHex(12, 5), 5000);
		beginCombat();
		BattleSetActiveStack activate;
		activate.battleID = BattleID(0);
		activate.stack = own->unitId();
		activate.reason = BattleUnitTurnReason::TURN_QUEUE;
		gameHandler->sendAndApply(activate);
	}
	/// The damage to the target as the combat AI reads it.
	int64_t forecast(const CSpell & spell)
	{
		spells::BattleCast cast(battle(), attackerSideHero, spells::Mode::HERO, &spell);
		const auto mechanics = spell.battleMechanics(&cast);
		const spells::Target aim{spells::Destination(target)};
		const auto canonical = mechanics->canonicalizeTarget(aim);
		int64_t result = 0;
		mechanics->forEachEffect([&](const spells::effects::Effect & effect)
		{
			auto reached = effect.transformTarget(mechanics.get(), aim, canonical);
			if(reached.size() > 1)
				reached.resize(1);
			result -= effect.getHealthChange(mechanics.get(), reached).hpDelta;
			return false;
		});
		return result;
	}
	bool cast(const CSpell & spell)
	{
		BattleAction action;
		action.actionType = EActionType::HERO_SPELL;
		action.side = BattleSide::ATTACKER;
		action.spell = spell.getId();
		if(spell.getId() == SpellID::FIRE_WALL)
		{
			action.aimToHex(BattleHex(7, 5));
			action.spellFireWallDirection = BattleHex::RIGHT;
		}
		else
			action.aimToUnit(target);
		return gameHandler->battles->makePlayerBattleAction(BattleID(0), PlayerColor(0), action);
	}
	void expectDamage(const char * key, int64_t dealt, int64_t spellbook)
	{
		SCOPED_TRACE(std::string(key) + ", " + combine);
		const auto & spell = *SpellID(SpellID::decode(key)).toSpell();
		const auto preview = newHorizonsMagic::spellEffectPreview(*attackerSideHero, spell, battle());
		ASSERT_TRUE(preview.primary);
		EXPECT_EQ(preview.primary->value, spellbook) << "the spellbook, which leaves out the bonuses of Wisdom";
		EXPECT_EQ(forecast(spell), dealt) << "the forecast";
		const auto before = target->getAvailableHealth();
		ASSERT_TRUE(cast(spell));
		EXPECT_EQ(before - target->getAvailableHealth(), dealt) << "the cast";
	}
};

struct CombinedDamage
{
	const char * spell;
	const char * combine;
	int64_t dealt;
	int64_t spellbook;
};
class SpellDamageBonusesCombineValuesTest : public SpellDamageBonusesCombineTest, public testing::WithParamInterface<CombinedDamage> {};

TEST_P(SpellDamageBonusesCombineValuesTest, FullCasterDealsWhatForecastAndRuleSay)
{
	combine = GetParam().combine;
	ASSERT_NO_FATAL_FAILURE(prepare(true, true));
	expectDamage(GetParam().spell, GetParam().dealt, GetParam().spellbook);
}

INSTANTIATE_TEST_SUITE_P(Spells, SpellDamageBonusesCombineValuesTest, testing::Values(
	// 27 x 1.60 + 240 x (1 + 0.75 + 0.60)
	CombinedDamage{"core:magicArrow", "add", 607, 540},
	CombinedDamage{"core:magicArrow", "multiply", 825, 660},
	// 20 x 1.60 + 600 x (1 + 0.90 + 0.60)
	CombinedDamage{"core:lightningBolt", "add", 1532, 1377},
	CombinedDamage{"core:lightningBolt", "multiply", 2276, 1821},
	// 130 x 1.80 + 700 x (1 + 1.15 + 0.80)
	CombinedDamage{"core:chainLightning", "add", 2299, 1925},
	CombinedDamage{"core:chainLightning", "multiply", 4052, 2795},
	// 110 x 1.65 + 800 x (1 + 1.10 + 0.65): its data do not call it a damage spell, so the item does not count
	CombinedDamage{"new-horizons:naturesWrath", "add", 2381, 1972},
	CombinedDamage{"new-horizons:naturesWrath", "multiply", 3797, 2619}));

class SpellDamageBonusesCombineBothTest : public SpellDamageBonusesCombineTest, public testing::WithParamInterface<const char *>
{
	void SetUp() override
	{
		combine = GetParam();
		SpellDamageBonusesCombineTest::SetUp();
	}
};

TEST_P(SpellDamageBonusesCombineBothTest, OneBonusIsTheSameInBothRules)
{
	ASSERT_NO_FATAL_FAILURE(prepare(false, false));
	bonus(BonusType::SPELL_DAMAGE, 20, BonusSubtypeID(SpellSchool::ANY));
	expectDamage("core:chainLightning", 996, 996); // (130 + 700) x 1.20
}

TEST_P(SpellDamageBonusesCombineBothTest, OneBonusToTheSpellPowerPartIsTheSameInBothRules)
{
	ASSERT_NO_FATAL_FAILURE(prepare(false, false));
	attackerSideHero->setSecSkillLevel(SecondarySkill(SecondarySkill::decode("new-horizons:havocMagic")),
		MasteryLevel::EXPERT, ChangeValueMode::ABSOLUTE);
	expectDamage("core:chainLightning", 1145, 1145); // 130 + 700 x 1.45
}

TEST_P(SpellDamageBonusesCombineBothTest, StoredDamageFollowsTheRuleOfItsCast)
{
	ASSERT_NO_FATAL_FAILURE(prepare(true, true));
	const bool add = combine == "add";
	const auto & plague = *SpellID(SpellID::decode("new-horizons:plague")).toSpell();
	ASSERT_TRUE(cast(plague));
	const auto marker = target->getBonus(Selector::type()(BonusType::COMBAT_EVENT_TRIGGER)
		.And(Selector::source(BonusSource::SPELL_EFFECT, BonusSourceID(plague.getId()))));
	ASSERT_TRUE(marker);
	ASSERT_TRUE(marker->parameters);
	const auto captured = marker->parameters->toCustom<JsonNode>()["mdrPenetration"];
	// 25 x 1.60 + 300 x (1 + 0.75 + 0.60); Arcane Insight counts at the cast, the rest at the tick.
	EXPECT_EQ(marker->val, add ? 631 : 737);
	EXPECT_EQ(newHorizonsPlague::adjustedTickDamage(*battle(), BattleSide::ATTACKER, target, marker->val, &captured), add ? 744 : 1016);
}

TEST_P(SpellDamageBonusesCombineBothTest, FireWallKeepsThePartThatIsABonus)
{
	ASSERT_NO_FATAL_FAILURE(prepare(true, true));
	const bool add = combine == "add";
	const auto & wall = *SpellID(SpellID::FIRE_WALL).toSpell();
	ASSERT_TRUE(cast(wall));
	const SpellCreatedObstacle * burning = nullptr;
	for(const auto & obstacle : battle()->obstacles)
		if(const auto * created = dynamic_cast<const SpellCreatedObstacle *>(obstacle.get()); created && SpellID(created->ID) == SpellID::FIRE_WALL)
			burning = created;
	ASSERT_TRUE(burning);
	EXPECT_EQ(burning->minimalDamage, add ? 740 : 794);
	EXPECT_EQ(newHorizonsSpellDamage::storedCounted(burning->capturedMdrPenetration), add ? 300 : 0);
	const spells::ObstacleCasterProxy proxy(PlayerColor(0), attackerSideHero, *burning);
	const auto * trigger = burning->trigger.toSpell();
	ASSERT_TRUE(trigger);
	spells::BattleCast hit(battle(), &proxy, spells::Mode::PASSIVE, trigger);
	// 40 x 1.40 + 400 x (1 + 0.75 + 0.40): a wall has never taken the hero's bonus to every spell.
	EXPECT_EQ(trigger->battleMechanics(&hit)->adjustEffectValue(target), add ? 916 : 1141);
}

INSTANTIATE_TEST_SUITE_P(Rules, SpellDamageBonusesCombineBothTest, testing::Values("add", "multiply"));
