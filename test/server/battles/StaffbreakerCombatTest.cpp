/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "StaffbreakerFixture.h"
#include "../../../lib/battle/HeroCommandCoefficient.h"
#include "../../../lib/battle/MetamagicDoubleCast.h"
#include "../../../lib/callback/GameRandomizer.h"
#include "../../../lib/entities/hero/NewHorizonsHeroRules.h"
#include "../../../lib/entities/hero/NewHorizonsStrongholdSpecialties.h"
#include "../../../lib/gameState/GameStatePackVisitor.h"
#include "../../../lib/gameState/CGameState.h"
#include "../../../lib/battle/BattleLayout.h"
#include "../../../lib/modding/IdentifierStorage.h"
#include "../../../lib/modding/ModScope.h"
#include "../../../lib/networkPacks/PacksForClientBattle.h"
#include "../../../lib/serializer/CMemorySerializer.h"
#include "../../../lib/serializer/ESerializationVersion.h"

namespace
{
using namespace staffbreakerTest;
constexpr auto WARFARE = "new-horizons:command";

JsonNode coefficientFormula(double base, double attack, double defense)
{
	JsonNode formula;
	formula["base"].Float() = base;
	formula["attack"].Float() = attack;
	formula["defense"].Float() = defense;
	return formula;
}

using StaffbreakerCombatTest = StaffbreakerFixture;
}

TEST_F(StaffbreakerCombatTest, EachEnemyHeroSpellAddsAStackUpToThree)
{
	ASSERT_NO_FATAL_FAILURE(duel());
	EXPECT_EQ(stacks(), 0);
	auto readout = newHorizonsStaffbreaker::readout(*battle(), ATTACKER);
	ASSERT_TRUE(readout);
	EXPECT_EQ(readout->maximumStacks, 3);
	EXPECT_EQ(readout->percentPerStack, 11);
	for(int cast = 1; cast <= 5; ++cast)
	{
		ASSERT_TRUE(enemyCasts()) << "cast " << cast;
		EXPECT_EQ(stacks(), std::min(cast, 3)) << "enemy spells after the cap add nothing";
		advanceRound();
	}
	readout = newHorizonsStaffbreaker::readout(*battle(), ATTACKER);
	EXPECT_EQ(readout->stacks, 3);
	EXPECT_EQ(readout->totalPercent(), 33);
	EXPECT_EQ(battle()->getStaffbreakerStacks(DEFENDER), 0) << "only the specialist's side collects stacks";
	EXPECT_FALSE(newHorizonsStaffbreaker::readout(*battle(), DEFENDER)) << "the enemy hero has no Staffbreaker";
}

TEST_F(StaffbreakerCombatTest, StackValueIsTenPlusYogsLevel)
{
	ASSERT_NO_FATAL_FAILURE(duel());
	ASSERT_NO_FATAL_FAILURE(gainStacks(2));
	for(const auto & [level, perStack] : std::array<std::pair<int, int>, 5>{{{1, 11}, {5, 15}, {10, 20}, {20, 30}, {30, 40}}})
	{
		attackerSideHero->level = level;
		EXPECT_EQ(newHorizonsHeroes::staffbreakerPercentPerStack(attackerSideHero), perStack) << "level " << level;
		EXPECT_EQ(newHorizonsStaffbreaker::orderEfficiencyBonusPercent(*battle(), ATTACKER), 2 * perStack) << "level " << level;
		EXPECT_EQ(prepared(HeroCommand::CHARGE)->staffbreakerEfficiencyBonusPercent, 2 * perStack) << "level " << level;
	}
}

TEST_F(StaffbreakerCombatTest, StacksPersistAcrossRoundsAndTheNextOrderConsumesThem)
{
	ASSERT_NO_FATAL_FAILURE(duel(20));
	ASSERT_NO_FATAL_FAILURE(gainStacks(2));
	advanceRound();
	EXPECT_EQ(stacks(), 2) << "stacks persist between rounds";
	const auto formula = battle()->getHeroCommandRules()["commands"]["charge"]["effects"]["meleeDamagePercent"];
	ASSERT_TRUE(issue(HeroCommand::CHARGE));
	const auto order = battle()->battleGetHeroOrderState(ATTACKER);
	ASSERT_TRUE(order);
	EXPECT_EQ(order->staffbreakerEfficiencyBonusPercent, 60) << "a level-20 Yog with 2 stacks gets +60 pp";
	EXPECT_EQ(order->divineMandateEfficiencyBonusPercent() - order->staffbreakerEfficiencyBonusPercent,
		order->battlePlanEfficiencyBonusPercent + order->heroicSpiritEfficiencyBonusPercent
			+ order->sacredCommandEfficiencyBonusPercent + order->knightlySequenceEfficiencyBonusPercent)
		<< "the term is one more additive part of the captured efficiency";
	EXPECT_EQ(stacks(), 0) << "the Order consumes every stack";
	EXPECT_GT(heroCommands::coefficient(formula, *attackerSideHero, order->divineMandateEfficiencyBonusPercent()),
		heroCommands::coefficient(formula, *attackerSideHero, order->divineMandateEfficiencyBonusPercent() - 60));
	advanceRound();
	ASSERT_TRUE(issue(HeroCommand::HOLD_THE_LINE));
	EXPECT_EQ(battle()->battleGetHeroOrderState(ATTACKER)->staffbreakerEfficiencyBonusPercent, 0)
		<< "the following Order has no stacks left";
}

TEST_F(StaffbreakerCombatTest, WorksWithAndWithoutWarfareAtEveryRank)
{
	ASSERT_NO_FATAL_FAILURE(duel(10));
	ASSERT_NO_FATAL_FAILURE(gainStacks(1));
	const SecondarySkill warfare(SecondarySkill::decode(WARFARE));
	ASSERT_TRUE(warfare.hasValue());
	for(const int rank : {MasteryLevel::NONE, MasteryLevel::BASIC, MasteryLevel::ADVANCED, MasteryLevel::EXPERT})
	{
		attackerSideHero->setSecSkillLevel(warfare, rank, ChangeValueMode::ABSOLUTE);
		const auto order = prepared(HeroCommand::CHARGE);
		ASSERT_TRUE(order) << "rank " << rank;
		EXPECT_EQ(order->staffbreakerEfficiencyBonusPercent, 20) << "rank " << rank;
		const int total = order->divineMandateEfficiencyBonusPercent();
		for(const auto attribute : {PrimarySkill::ATTACK, PrimarySkill::DEFENSE})
			EXPECT_EQ(heroCommands::attributeEfficiencyPercent(*attackerSideHero, attribute, total, true)
				- heroCommands::attributeEfficiencyPercent(*attackerSideHero, attribute, total - 20, true), 20)
				<< "rank " << rank << " adds the full stack value on top of the rank's efficiency";
		EXPECT_EQ(heroCommands::leadershipEfficiencyPercent(*attackerSideHero, total)
			- heroCommands::leadershipEfficiencyPercent(*attackerSideHero, total - 20), 20) << "rank " << rank;
	}
}

TEST_F(StaffbreakerCombatTest, ScalesOnlyTheAttributeDerivedOrderComponents)
{
	ASSERT_NO_FATAL_FAILURE(duel(10));
	ASSERT_NO_FATAL_FAILURE(gainStacks(3));
	const auto order = prepared(HeroCommand::HOLD_THE_LINE);
	ASSERT_TRUE(order);
	ASSERT_EQ(order->staffbreakerEfficiencyBonusPercent, 60);
	const int with = order->divineMandateEfficiencyBonusPercent();
	const int without = with - 60;
	// Attack 10 and Defense 10: each attribute part grows with efficiency.
	const auto attackOnly = coefficientFormula(0, 1, 0);
	const auto defenseOnly = coefficientFormula(0, 0, 1);
	const auto flatOnly = coefficientFormula(37, 0, 0);
	EXPECT_GT(heroCommands::coefficient(attackOnly, *attackerSideHero, with),
		heroCommands::coefficient(attackOnly, *attackerSideHero, without)) << "Attack-derived component";
	EXPECT_GT(heroCommands::coefficient(defenseOnly, *attackerSideHero, with),
		heroCommands::coefficient(defenseOnly, *attackerSideHero, without)) << "Defense-derived component";
	EXPECT_EQ(heroCommands::coefficient(flatOnly, *attackerSideHero, with), 37) << "fixed base effects are unchanged";
	EXPECT_EQ(heroCommands::leadershipEfficiencyPercent(*attackerSideHero, with)
		- heroCommands::leadershipEfficiencyPercent(*attackerSideHero, without), 60) << "Leadership-derived component";
	ASSERT_TRUE(issue(HeroCommand::HOLD_THE_LINE));
	const auto issued = battle()->battleGetHeroOrderState(ATTACKER);
	ASSERT_TRUE(issued);
	EXPECT_EQ(issued->staffbreakerEfficiencyBonusPercent, 60);
	EXPECT_EQ(issued->issuedRound, order->issuedRound) << "the Order keeps its ordinary duration";
}

TEST_F(StaffbreakerCombatTest, RejectedExtraAllowancePreservesStacksAndLaterOrdersUseOnlyNewCharges)
{
	ASSERT_NO_FATAL_FAILURE(duel(5));
	ASSERT_NO_FATAL_FAILURE(gainStacks(2));
	ASSERT_TRUE(issue(HeroCommand::CHARGE));
	EXPECT_EQ(battle()->battleGetHeroOrderState(ATTACKER, HeroCommand::CHARGE)->staffbreakerEfficiencyBonusPercent, 30);
	EXPECT_EQ(stacks(), 0);
	ASSERT_TRUE(enemyCasts());
	ASSERT_EQ(stacks(), 1);
	ASSERT_NO_FATAL_FAILURE(activate(active));
	// A structurally valid synthetic allowance is not an entitled producer.
	// Legal historical paired-Mandate Orders have separate Divine Mandate tests.
	addUnentitledOrderAllowance();
	const auto before = battle()->getSide(ATTACKER).heroActionAllowances;
	EXPECT_EQ(before.remainingCounts(battle()->getRound()).heroActions, 0);
	EXPECT_EQ(before.remainingCounts(battle()->getRound()).orderActions, 1);
	EXPECT_FALSE(battle()->battleCanUseHeroCommand(ATTACKER, HeroCommand::HOLD_THE_LINE));
	EXPECT_FALSE(submit(BattleAction::makeHeroCommand(ATTACKER, HeroCommand::HOLD_THE_LINE)));
	EXPECT_EQ(battle()->getSide(ATTACKER).heroActionAllowances, before);
	EXPECT_EQ(stacks(), 1);
	advanceRound();
	ASSERT_TRUE(issue(HeroCommand::HOLD_THE_LINE));
	EXPECT_EQ(battle()->battleGetHeroOrderState(ATTACKER, HeroCommand::HOLD_THE_LINE)->staffbreakerEfficiencyBonusPercent, 15);
	EXPECT_EQ(stacks(), 0);
	advanceRound();
	ASSERT_TRUE(enemyCasts());
	ASSERT_EQ(stacks(), 1);
	ASSERT_TRUE(issue(HeroCommand::CHARGE));
	EXPECT_EQ(battle()->battleGetHeroOrderState(ATTACKER, HeroCommand::CHARGE)->staffbreakerEfficiencyBonusPercent, 15);
	EXPECT_EQ(stacks(), 0);
}

TEST_F(StaffbreakerCombatTest, EntitledEnemyDoubleCastGrantsOneStackForEachAcceptedHeroSpell)
{
	ASSERT_NO_FATAL_FAILURE(specialist("core:yog", 1, false));
	defenderSideHero->setHeroType(HeroTypeID(HeroTypeID::decode("core:solmyr")));
	defenderSideHero->initHero(*gameHandler->randomizer);
	ASSERT_NO_FATAL_FAILURE(book(defenderSideHero, SpellID::BLESS, "new-horizons:lightMagic"));
	defenderSideHero->addSpellToSpellbook(SpellID::MAGIC_ARROW);
	for(const char * skill : {"new-horizons:sorceryMagic", "new-horizons:metamagic"})
		defenderSideHero->setSecSkillLevel(SecondarySkill(SecondarySkill::decode(skill)),
			MasteryLevel::BASIC, ChangeValueMode::ABSOLUTE);
	ASSERT_GT(metamagicDoubleCast::maximumUses(defenderSideHero), 0);
	ASSERT_NO_FATAL_FAILURE(emptyField());
	active = place(ATTACKER, "core:pikeman", BattleHex(1, 5), 1000, 500);
	enemy = place(DEFENDER, "core:pikeman", BattleHex(12, 5), 1000, 1000);
	ASSERT_TRUE(active && enemy);
	ASSERT_NO_FATAL_FAILURE(beginCombat());
	ASSERT_NO_FATAL_FAILURE(activate(enemy));
	ASSERT_TRUE(submit(spellAt(DEFENDER, SpellID::BLESS, enemy), PlayerColor(1)));
	ASSERT_EQ(stacks(), 1);
	ASSERT_TRUE(metamagicDoubleCast::offerGranted(battle()->getHeroActionAllowances(DEFENDER)));
	const auto followUp = battle()->battleGetSpellActionAllowance(DEFENDER, SpellID::MAGIC_ARROW);
	ASSERT_TRUE(followUp);
	EXPECT_EQ(followUp->source, HeroActionAllowanceState::GrantSource::METAMAGIC_DOUBLE_CAST);
	ASSERT_TRUE(submit(spellAt(DEFENDER, SpellID::MAGIC_ARROW, active), PlayerColor(1)));
	EXPECT_EQ(stacks(), 2);
	EXPECT_EQ(battle()->getSide(DEFENDER).metamagicDoubleCast.completedDoubleCasts, 1);
	EXPECT_FALSE(metamagicDoubleCast::offerGranted(battle()->getHeroActionAllowances(DEFENDER)));
}

TEST_F(StaffbreakerCombatTest, CreatureOwnAutomaticAndRejectedCastsGiveNoStack)
{
	ASSERT_NO_FATAL_FAILURE(duel());
	// A creature spellcaster on the enemy side.
	auto * caster = battle()->getStack(enemy->unitId());
	caster->addNewBonus(std::make_shared<Bonus>(BonusDuration::PERMANENT, BonusType::SPELLCASTER,
		BonusSource::CREATURE_ABILITY, 1, BonusSourceID(), BonusSubtypeID(SpellID(SpellID::BLESS))));
	caster->addNewBonus(std::make_shared<Bonus>(BonusDuration::PERMANENT, BonusType::CASTS,
		BonusSource::CREATURE_ABILITY, 1, BonusSourceID()));
	activate(enemy);
	ASSERT_TRUE(submit(BattleAction::makeCreatureSpellcast(caster, spells::Target{spells::Destination(caster)},
		SpellID(SpellID::BLESS)), PlayerColor(1)));
	EXPECT_EQ(stacks(), 0) << "creature spellcasting";
	// A rejected enemy hero cast (no Spell Points) changes nothing.
	advanceRound();
	setTestSpellPointTotal(defenderSideHero, 0);
	EXPECT_FALSE(enemyCasts());
	EXPECT_EQ(stacks(), 0) << "a failed cast";
	// Yog's own spell is not an enemy spell.
	ASSERT_NO_FATAL_FAILURE(book(attackerSideHero, SpellID::BLESS, "new-horizons:lightMagic"));
	activate(active);
	ASSERT_TRUE(cast(attackerSideHero, SpellID::BLESS, active));
	EXPECT_EQ(stacks(), 0) << "his own spell";
	// The accepted-cast receipt filter: only an actual hero Spell Action counts.
	BattleSpellCast receipt;
	receipt.side = DEFENDER;
	receipt.spellID = SpellID::BLESS;
	EXPECT_TRUE(newHorizonsStaffbreaker::countsAsHeroSpell(receipt));
	auto creature = receipt;
	creature.castByHero = false;
	creature.casterStack = static_cast<si32>(enemy->unitId());
	EXPECT_FALSE(newHorizonsStaffbreaker::countsAsHeroSpell(creature)) << "creature or war machine caster";
	auto passive = receipt;
	passive.activeCast = false;
	EXPECT_FALSE(newHorizonsStaffbreaker::countsAsHeroSpell(passive)) << "passive or reflected effect";
	auto automatic = receipt;
	automatic.automaticHeroCast.kind = spells::AutomaticHeroCastKind::DIVINE_FURY;
	EXPECT_FALSE(newHorizonsStaffbreaker::countsAsHeroSpell(automatic)) << "perk-triggered automatic hero cast";
}

TEST_F(StaffbreakerCombatTest, StacksRoundTripAndOlderWritersRejectThem)
{
	ASSERT_NO_FATAL_FAILURE(duel(20));
	ASSERT_NO_FATAL_FAILURE(gainStacks(2));
	const auto restored = CMemorySerializer::deepCopy(*battle(), gameState().get());
	ASSERT_NE(restored, nullptr);
	EXPECT_EQ(restored->getStaffbreakerStacks(ATTACKER), 2) << "the battle save keeps the stacks";
	CMemorySerializer oldSideWriter;
	oldSideWriter.oser.version = ESerializationVersion::NEW_HORIZONS_REVISED_SPECIALTIES;
	EXPECT_THROW(oldSideWriter.oser & battle()->getSide(ATTACKER), std::runtime_error);
	EXPECT_TRUE(oldSideWriter.extractBuffer().empty()) << "rejected before any byte";
	CMemorySerializer oldBattleWriter;
	oldBattleWriter.oser.version = ESerializationVersion::NEW_HORIZONS_REVISED_SPECIALTIES;
	EXPECT_THROW(oldBattleWriter.oser & *battle(), std::runtime_error);
	EXPECT_TRUE(oldBattleWriter.extractBuffer().empty()) << "rejected before any byte";

	ASSERT_TRUE(issue(HeroCommand::CHARGE));
	const auto withOrder = CMemorySerializer::deepCopy(*battle(), gameState().get());
	ASSERT_NE(withOrder, nullptr);
	ASSERT_TRUE(withOrder->getHeroOrderState(ATTACKER));
	EXPECT_EQ(withOrder->getHeroOrderState(ATTACKER)->staffbreakerEfficiencyBonusPercent, 60);
	EXPECT_EQ(withOrder->getStaffbreakerStacks(ATTACKER), 0);
	CMemorySerializer oldOrderWriter;
	oldOrderWriter.oser.version = ESerializationVersion::NEW_HORIZONS_REVISED_SPECIALTIES;
	EXPECT_THROW(oldOrderWriter.oser & *battle(), std::runtime_error) << "the captured Order term cannot be dropped";
	// A progress-only Order update cannot rewrite the captured term.
	auto forged = battle()->battleGetHeroOrderStates(ATTACKER);
	forged.front().staffbreakerEfficiencyBonusPercent = 0;
	BattleHeroOrderStateChanged update;
	update.battleID = battle()->getBattleID();
	update.side = ATTACKER;
	update.states = forged;
	update.state = forged.back();
	BattleStatePackVisitor visitor(*battle());
	EXPECT_THROW(visitor.visitBattleHeroOrderStateChanged(update), std::runtime_error);
	EXPECT_EQ(battle()->battleGetHeroOrderState(ATTACKER)->staffbreakerEfficiencyBonusPercent, 60);
}

TEST_F(StaffbreakerCombatTest, StacksAreClearedWhenTheCombatEnds)
{
	ASSERT_NO_FATAL_FAILURE(duel());
	ASSERT_NO_FATAL_FAILURE(gainStacks(2));
	ASSERT_EQ(stacks(), 2);
	const auto ended = battle()->getBattleID();
	BattleResultAccepted accepted;
	accepted.battleID = ended;
	accepted.heroResult[ATTACKER].heroID = attackerSideHero->id;
	accepted.heroResult[DEFENDER].heroID = defenderSideHero->id;
	accepted.heroResult[ATTACKER].armyID = battle()->battleGetArmyObject(ATTACKER)->id;
	accepted.heroResult[DEFENDER].armyID = battle()->battleGetArmyObject(DEFENDER)->id;
	accepted.winnerSide = ATTACKER;
	gameHandler->sendAndApply(accepted);
	BattleEnded finished;
	finished.battleID = ended;
	gameHandler->sendAndApply(finished);
	ASSERT_TRUE(gameState()->currentBattles.empty()) << "the stacks ended with their battle";
	// The next combat between the same heroes starts without stacks.
	const int3 tile(4, 4, 0);
	const BattleField field(*LIBRARY->identifiers()->getIdentifier(ModScope::scopeGame(), "battlefield", std::string("core:sand_shore")));
	const BattleSideArray<const CGHeroInstance *> heroes = {attackerSideHero, defenderSideHero};
	const BattleSideArray<const CArmedInstance *> armies = {attackerSideHero, defenderSideHero};
	BattleStart next;
	next.battleID = gameState()->nextBattleID;
	next.info = BattleInfo::setupBattle(gameState().get(), tile, gameState()->getTile(tile)->getTerrainID(), field,
		armies, heroes, BattleLayout::createDefaultLayout(*gameState(), attackerSideHero, defenderSideHero), nullptr);
	gameHandler->sendAndApply(next);
	ASSERT_EQ(gameState()->currentBattles.size(), 1u);
	EXPECT_EQ(gameState()->currentBattles.front()->getStaffbreakerStacks(ATTACKER), 0) << "a new combat starts with none";
	EXPECT_EQ(newHorizonsStaffbreaker::orderEfficiencyBonusPercent(*gameState()->currentBattles.front(), ATTACKER), 0);
}

TEST_F(StaffbreakerCombatTest, HistoricalYogKeepsConcussiveShotAndCollectsNothing)
{
	stripped = {"staffbreaker"};
	ASSERT_NO_FATAL_FAILURE(duel());
	EXPECT_FALSE(newHorizonsHeroes::staffbreakerRules(attackerSideHero));
	EXPECT_FALSE(newHorizonsHeroes::strongholdSpecialtyRetiresHistorical(*attackerSideHero));
	ASSERT_TRUE(enemyCasts());
	EXPECT_EQ(stacks(), 0);
	EXPECT_FALSE(newHorizonsStaffbreaker::readout(*battle(), ATTACKER));
	const auto presentation = attackerSideHero->getSpecialtyPresentation();
	EXPECT_EQ(presentation.name, "Concussive Shot");
}
