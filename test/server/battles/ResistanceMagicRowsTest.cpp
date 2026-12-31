/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "../../ElementalAttunementHistoricalRules.h"
#include "../../battle/ResistanceTestRules.h"

#include "HeroCommandFixture.h"

#include "../../../lib/IGameSettings.h"
#include "../../../lib/battle/BattleAttackInfo.h"
#include "../../../lib/battle/BattleInfo.h"
#include "../../../lib/battle/HeroCommand.h"
#include "../../../lib/battle/NewHorizonsCartEffects.h"
#include "../../../lib/battle/NewHorizonsCommandResources.h"
#include "../../../lib/battle/NewHorizonsElementalAttunement.h"
#include "../../../lib/battle/NewHorizonsWarcast.h"
#include "../../../lib/battle/resistance/ResistanceCollect.h"
#include "../../../lib/battle/resistance/ResistanceMagicPenetration.h"
#include "../../../lib/bonuses/Bonus.h"
#include "../../../lib/entities/hero/NewHorizonsNecromancy.h"
#include "../../../lib/mapping/CMap.h"
#include "../../../lib/modding/CModHandler.h"
#include "../../../lib/networkPacks/SetStackEffect.h"
#include "../../../lib/spells/CSpell.h"
#include "../../../lib/spells/MagicHitForCast.h"
#include "../../../server/battles/BattleCartEffects.h"

// Each row of resistance::MagicSource and each penetration feed, set up by
// the producer that gives it in play (a perk, an Order, a specialty, a
// neighbour, a cart) and read back from resistance::magicHitFor(), which is
// what the spell seam applies. The numbers are the final values of the
// Resistance rules, whatever the older reduction of the same source was.
// Boneward's older reduction variant belongs to a Necromancy policy that the
// current perk rules refuse to load, so only the shipped variant is set up.

class ResistanceMagicRowsTest : public HeroCommandFixture
{
protected:
	enum class RowRules { SHIPPED, ATTUNEMENT };
	RowRules rowRules = RowRules::SHIPPED;
	CStack * target = nullptr;

	void SetUp() override
	{
		HeroCommandFixture::SetUp();
		useRevisedOrders = true;
		if(!vstd::contains(LIBRARY->modh->getActiveMods(), GameConstants::NEW_HORIZONS_MOD_SCOPE))
			GTEST_SKIP() << "Requires shipped New Horizons content";
	}

	void mapLoaded(CMap * loaded) override
	{
		HeroCommandFixture::mapLoaded(loaded);
		JsonNode heroes = rowRules == RowRules::ATTUNEMENT ? elementalAttunementHistoricalHeroes() : JsonNode(JsonPath::builtin("config/newHorizonsHeroes"));
		JsonNode perks = rowRules == RowRules::ATTUNEMENT ? elementalAttunementHistoricalRules() : JsonNode(JsonPath::builtin("config/newHorizonsPerks"));
		JsonNode magic(JsonPath::builtin("config/newHorizonsMagic"));
		resistanceRulesForTests::optIn(magic);
		for(auto * node : {&heroes, &perks, &magic})
			node->setOverrideFlag(true);
		loaded->overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS, heroes);
		loaded->overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS_PERKS, perks);
		loaded->overrideGameSetting(EGameSettings::MAGIC_NEW_HORIZONS, magic);
	}

	/// Perks of one Skill in tier order; the Skill ends at the rank of the last.
	static void learn(CGHeroInstance * hero, const char * skillName, std::initializer_list<const char *> perks)
	{
		const SecondarySkill skill(SecondarySkill::decode(skillName));
		int tier = 0;
		for(const auto * perk : perks)
		{
			hero->setSecSkillLevel(skill, ++tier, ChangeValueMode::ABSOLUTE);
			ASSERT_NO_THROW(hero->applyPerkSelection({skillName, perk})) << perk;
			ASSERT_TRUE(hero->hasActivePerk(skillName, perk)) << perk;
		}
	}

	/// An empty field with one defending stack; the hero setup comes before it.
	void arena(const char * creature = "core:pikeman")
	{
		startBattle();
		BattleUnitsChanged remove;
		remove.battleID = BattleID(0);
		for(const auto * unit : battle()->battleGetAllUnits(false))
			remove.changedStacks.emplace_back(unit->unitId(), UnitChanges::EOperation::REMOVE);
		gameHandler->sendAndApply(remove);
		target = addStack(BattleSide::DEFENDER, creatureByName(creature), BattleHex(11, 5), 100);
		ASSERT_NE(target, nullptr);
		// Somebody to fight: a side without a stack takes no Orders.
		ASSERT_NE(addStack(BattleSide::ATTACKER, creatureByName("core:pikeman"), BattleHex(1, 1), 100), nullptr);
		beginCombat();
	}

	void activate(const CStack * stack)
	{
		BattleSetActiveStack active;
		active.battleID = BattleID(0);
		active.stack = stack->unitId();
		active.reason = BattleUnitTurnReason::TURN_QUEUE;
		gameHandler->sendAndApply(active);
	}

	bool defenderOrder(HeroCommand command)
	{
		activate(target);
		return gameHandler->battles->makePlayerBattleAction(BattleID(0), PlayerColor(1),
			heroCommands::needsTarget(command) ? BattleAction::makeTargetedHeroCommand(BattleSide::DEFENDER, command, target->unitId())
				: BattleAction::makeHeroCommand(BattleSide::DEFENDER, command));
	}

	CStack * at(BattleSide side, SlotID slot)
	{
		for(const auto * unit : battle()->battleGetAllUnits(false))
			if(unit->unitSide() == side && unit->unitSlot() == slot)
				return battle()->getStack(unit->unitId(), false);
		return nullptr;
	}

	resistance::MagicHitRecord hit(const battle::Unit * unit, SpellID spell = SpellID::LIGHTNING_BOLT) const
	{
		const auto record = resistance::magicHitFor(*battle(), *spell.toSpell(), attackerSideHero, spells::Mode::HERO, *unit);
		EXPECT_TRUE(record.has_value());
		return record.value_or(resistance::MagicHitRecord{});
	}

	int64_t rows(const battle::Unit * unit) const
	{
		return hit(unit).hit.situationalBasisPoints;
	}

	static void resist(CStack * stack, int32_t basisPoints)
	{
		stack->addNewBonus(std::make_shared<Bonus>(BonusDuration::ONE_BATTLE, BonusType::RESISTANCE, BonusSource::OTHER,
			basisPoints, BonusSourceID(), resistance::subtypeFor(resistance::Kind::MAGIC)));
	}
};

TEST_F(ResistanceMagicRowsTest, SpellwardGivesTen)
{
	startGame();
	ASSERT_NO_FATAL_FAILURE(arena());
	EXPECT_EQ(rows(target), 0);
	ASSERT_NO_FATAL_FAILURE(learn(defenderSideHero, "new-horizons:warcasting", {"new-horizons:warcasting.spellward"}));
	EXPECT_EQ(rows(target), 1000);
	EXPECT_EQ(hit(target).usedBasisPoints, 1000);
}

TEST_F(ResistanceMagicRowsTest, MasterSpellwardGivesFifteenAtAnyLevel)
{
	startGame();
	defenderSideHero->setHeroType(HeroTypeID(HeroTypeID::decode("core:thorgrim")));
	ASSERT_NO_FATAL_FAILURE(learn(defenderSideHero, "new-horizons:warcasting", {"new-horizons:warcasting.spellward"}));
	ASSERT_GT(defenderSideHero->getMasterSpellwardExtraBasisPoints(1000), 0) << "the fixture hero must hold the Master Spellward specialty";
	ASSERT_NO_FATAL_FAILURE(arena());
	EXPECT_EQ(rows(target), 1500);
	defenderSideHero->level = 20;
	EXPECT_EQ(rows(target), 1500);
}

TEST_F(ResistanceMagicRowsTest, HoldTheLineGivesItsIronDisciplineShareUpToTen)
{
	startGame();
	ASSERT_NO_FATAL_FAILURE(learn(defenderSideHero, newHorizonsIronDiscipline::SKILL, {newHorizonsIronDiscipline::PERK}));
	ASSERT_NO_FATAL_FAILURE(arena());
	EXPECT_EQ(rows(target), 0);
	ASSERT_TRUE(defenderOrder(HeroCommand::HOLD_THE_LINE));
	const int older = battle()->battleGetHoldTheLineMagicalReductionBasisPoints(target);
	ASSERT_GT(older, 0);
	EXPECT_EQ(rows(target), std::min(1000, older));
	EXPECT_LE(rows(target), 1000);
}

TEST_F(ResistanceMagicRowsTest, WardedRanksGivesTen)
{
	startGame();
	ASSERT_NO_FATAL_FAILURE(learn(defenderSideHero, newHorizonsWarcast::SKILL, {newHorizonsWarcast::FIELD_ENCHANTER, newHorizonsWarcast::WARDED_RANKS}));
	ASSERT_NO_FATAL_FAILURE(arena());
	// The hero's own beneficial spell on the stack, as a cast leaves it.
	Bonus effect(BonusDuration::N_TURNS, BonusType::STACKS_SPEED, BonusSource::SPELL_EFFECT, 0, BonusSourceID(SpellID(SpellID::BLESS)));
	effect.turnsRemain = 3;
	effect.spellCasterOwner = PlayerColor(1);
	SetStackEffect pack;
	pack.battleID = BattleID(0);
	pack.toAdd.emplace_back(target->unitId(), std::vector<Bonus>{effect});
	gameHandler->sendAndApply(pack);
	EXPECT_EQ(rows(target), 0);
	ASSERT_TRUE(defenderOrder(HeroCommand::PRESS_THE_ATTACK));
	ASSERT_GT(newHorizonsWarcast::wardedRanksBasisPoints(*battle(), target), 0);
	EXPECT_EQ(rows(target), 1000);
}

TEST_F(ResistanceMagicRowsTest, UnbrokenRanksGivesTen)
{
	startGame();
	ASSERT_NO_FATAL_FAILURE(learn(defenderSideHero, "new-horizons:command",
		{"new-horizons:command.aggressiveCommander", "new-horizons:command.crisisCommand"}));
	ASSERT_NO_FATAL_FAILURE(arena());
	EXPECT_EQ(rows(target), 0);
	ASSERT_TRUE(defenderOrder(HeroCommand::FEINT));
	ASSERT_TRUE(newHorizonsCommand::unbrokenRanks(*battle(), target));
	EXPECT_EQ(rows(target), 1000);
}

TEST_F(ResistanceMagicRowsTest, WaterVeilGivesFifteen)
{
	rowRules = RowRules::ATTUNEMENT;
	startGame();
	defenderSideHero->setHeroType(HeroTypeID(HeroTypeID::decode("core:brissa")));
	const std::string veil = std::string(newHorizonsElementalAttunement::SKILL_ID) + ".primalBurst";
	ASSERT_NO_FATAL_FAILURE(learn(defenderSideHero, newHorizonsElementalAttunement::SKILL_ID, {veil.c_str()}));
	ASSERT_NO_FATAL_FAILURE(arena("core:fireElemental"));
	EXPECT_EQ(rows(target), 0);
	battle()->setElementalAttunementMask(BattleSide::DEFENDER, 2);
	ASSERT_GT(target->elementalAttunementPassives().spellReductionBasisPoints, 0);
	EXPECT_EQ(rows(target), 1500);
}

TEST_F(ResistanceMagicRowsTest, BonewardGivesThirtyAsARejectionChance)
{
	startGame();
	defenderSideHero->setHeroType(HeroTypeID(HeroTypeID::decode("core:galthran")));
	ASSERT_NO_FATAL_FAILURE(learn(defenderSideHero, newHorizonsNecromancy::SKILL_ID, {newHorizonsNecromancy::DARK_CONVERSION_ID}));
	defenderSideHero->clearSlots();
	ASSERT_TRUE(defenderSideHero->setCreature(SlotID(0), creatureByName("core:skeleton"), 60));
	ASSERT_TRUE(defenderSideHero->setCreature(SlotID(1), creatureByName("core:zombie"), 60));
	startBattle();
	const auto * skeleton = at(BattleSide::DEFENDER, SlotID(0));
	const auto * zombie = at(BattleSide::DEFENDER, SlotID(1));
	ASSERT_NE(skeleton, nullptr);
	ASSERT_NE(zombie, nullptr);
	EXPECT_EQ(hit(skeleton).usedBasisPoints, 3000);
	EXPECT_EQ(hit(zombie).usedBasisPoints, 0);
}

TEST_F(ResistanceMagicRowsTest, TheAuraCoversAnAdjacentAllyAndNotItsBearer)
{
	startGame();
	ASSERT_NO_FATAL_FAILURE(arena());
	const BattleHex beside(12, 5);
	const BattleHex away(12, 9);
	const auto * unicorn = addStack(BattleSide::DEFENDER, creatureByName("core:unicorn"), beside, 1);
	ASSERT_NE(unicorn, nullptr);
	ASSERT_TRUE(unicorn->hasBonusOfType(BonusType::SPELL_RESISTANCE_AURA));
	EXPECT_EQ(rows(target), 1500);
	EXPECT_EQ(rows(unicorn), 0);
	battle()->moveUnit(unicorn->unitId(), away);
	EXPECT_EQ(rows(target), 0);
	battle()->moveUnit(unicorn->unitId(), beside);
	EXPECT_EQ(rows(target), 1500);
	// An enemy's aura covers nobody on this side.
	battle()->moveUnit(unicorn->unitId(), away);
	const auto * hostile = addStack(BattleSide::ATTACKER, creatureByName("core:unicorn"), beside, 1);
	ASSERT_NE(hostile, nullptr);
	EXPECT_EQ(rows(target), 0);
}

TEST_F(ResistanceMagicRowsTest, SpellPenetrationGivesTenAndOnlyAgainstTheOtherSide)
{
	startGame();
	ASSERT_NO_FATAL_FAILURE(arena());
	resist(target, 4000);
	EXPECT_EQ(hit(target).usedBasisPoints, 4000);
	ASSERT_NO_FATAL_FAILURE(learn(attackerSideHero, "new-horizons:spellcraft", {"new-horizons:spellcraft.spellPenetration"}));
	const auto & rules = battle()->getBattle()->getMagicRules();
	EXPECT_EQ(resistance::heroCastPenetrationBasisPoints(attackerSideHero, rules, SpellID::LIGHTNING_BOLT), 1000);
	EXPECT_EQ(hit(target).hit.penetrationOfTheHitBasisPoints, 1000);
	EXPECT_EQ(hit(target).usedBasisPoints, 3000);
	auto * friendly = addStack(BattleSide::ATTACKER, creatureByName("core:pikeman"), BattleHex(3, 5), 100);
	ASSERT_NE(friendly, nullptr);
	resist(friendly, 4000);
	EXPECT_EQ(hit(friendly).hit.penetrationOfTheHitBasisPoints, 0);
	EXPECT_EQ(hit(friendly).usedBasisPoints, 4000);
}

TEST_F(ResistanceMagicRowsTest, ArchmageGivesFiveOnTheHighLevelsOnly)
{
	startGame();
	attackerSideHero->setHeroType(HeroTypeID(HeroTypeID::decode("core:solmyr")));
	ASSERT_NO_FATAL_FAILURE(learn(attackerSideHero, "new-horizons:wisdom",
		{"new-horizons:wisdom.spellFamiliarity", "new-horizons:wisdom.arcaneInsight", "new-horizons:wisdom.archmage"}));
	ASSERT_NO_FATAL_FAILURE(arena());
	resist(target, 4000);
	ASSERT_GE(battle()->battleGetSpellLevel(SpellID::IMPLOSION), 4);
	ASSERT_LT(battle()->battleGetSpellLevel(SpellID::LIGHTNING_BOLT), 4);
	EXPECT_EQ(hit(target, SpellID::IMPLOSION).hit.penetrationOfTheHitBasisPoints, 500);
	EXPECT_EQ(hit(target, SpellID::IMPLOSION).usedBasisPoints, 3500);
	EXPECT_EQ(hit(target, SpellID::LIGHTNING_BOLT).hit.penetrationOfTheHitBasisPoints, 0);
	EXPECT_EQ(hit(target, SpellID::LIGHTNING_BOLT).usedBasisPoints, 4000);
}

TEST_F(ResistanceMagicRowsTest, TheCapacitorChargeCountsUpToFifteenAndTheSumUpToTheCap)
{
	startGame();
	for(const char * skill : {"new-horizons:warMachines", "new-horizons:quartermaster"})
		attackerSideHero->setSecSkillLevel(SecondarySkill(SecondarySkill::decode(skill)), MasteryLevel::EXPERT, ChangeValueMode::ABSOLUTE);
	giveArtifact(attackerSideHero, ArtifactID(ArtifactID::decode("new-horizons:arcaneCapacitor")), ArtifactPosition::MACH2);
	ASSERT_NO_FATAL_FAILURE(learn(attackerSideHero, "new-horizons:spellcraft", {"new-horizons:spellcraft.spellPenetration"}));
	ASSERT_NO_FATAL_FAILURE(learn(attackerSideHero, "new-horizons:wisdom",
		{"new-horizons:wisdom.spellFamiliarity", "new-horizons:wisdom.arcaneInsight", "new-horizons:wisdom.archmage"}));
	attackerSideHero->clearSlots();
	defenderSideHero->clearSlots();
	ASSERT_TRUE(attackerSideHero->setCreature(SlotID(0), creatureByName("core:mage"), 20));
	ASSERT_TRUE(defenderSideHero->setCreature(SlotID(0), creatureByName("core:pikeman"), 50));
	startBattle();
	const auto * mage = at(BattleSide::ATTACKER, SlotID(0));
	auto * enemy = at(BattleSide::DEFENDER, SlotID(0));
	ASSERT_NE(mage, nullptr);
	ASSERT_NE(enemy, nullptr);
	resist(enemy, 4000);
	const auto shot = newHorizonsCartEffects::primaryHit(*battle(), BattleAttackInfo(mage, enemy, 0, true), 10);
	newHorizonsCartEffects::applyPrimary(*gameHandler, *battle(), shot);
	newHorizonsCartEffects::applyPrimary(*gameHandler, *battle(), shot);
	ASSERT_GT(enemy->magicalProtectionShredBasisPoints(), 1500);
	EXPECT_EQ(resistance::storedPenetrationBasisPoints(*enemy), 1500);
	// 15 stored + 10 Spell Penetration (+ 5 Archmage on Implosion): the hit removes at most the captured 25.
	EXPECT_EQ(hit(enemy, SpellID::LIGHTNING_BOLT).hit.penetrationOfTheHitBasisPoints, 2500);
	EXPECT_EQ(hit(enemy, SpellID::LIGHTNING_BOLT).usedBasisPoints, 1500);
	EXPECT_EQ(hit(enemy, SpellID::IMPLOSION).hit.penetrationOfTheHitBasisPoints, 3000);
	EXPECT_EQ(hit(enemy, SpellID::IMPLOSION).usedBasisPoints, 1500);
}
