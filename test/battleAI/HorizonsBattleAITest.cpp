#include "../StdInc.h"
#include "../server/battles/HeroCommandFixture.h"
#include "../server/battles/HiddenObstacleTestUtils.h"
#include "../PerkStateFixture.h"
#include "../hero/NewHorizonsHeroRulesFixture.h"
#include "../../lib/callback/AIFactory.h"
#include "../../lib/callback/CBattleGameInterface.h"
#include "../../lib/CStack.h"
#include "../../lib/battle/BattleInfo.h"
#include "../../lib/battle/NewHorizonsFocusMagic.h"
#include "../../lib/battle/PhysicalPoison.h"
#include "../../lib/battle/tentActions/TentMultiTargetPlan.h"
#include "../../lib/battle/CPlayerBattleCallback.h"
#include "../../lib/callback/CBattleCallback.h"
#include "../../lib/entities/hero/NewHorizonsPerkRules.h"
#include "../../lib/modding/CModHandler.h"
#include "../../lib/networkPacks/StackLocation.h"
#include "../../lib/spells/CSpell.h"
#include "../../lib/spells/ISpellMechanics.h"

namespace
{
// Keep the AI's normal submission boundary. The test then hands that exact wire
// action to the real server so rejection and state changes can both be asserted.
class Capture final : public CBattleCallback
{
public:
	Capture() : CBattleCallback(PlayerColor(0), nullptr) {}
	std::optional<BattleAction> sent;
	void battleMakeUnitAction(const BattleID &, const BattleAction & action) override { sent = action; }
	void battleMakeSpellAction(const BattleID &, const BattleAction & action) override { sent = action; }
};
}

class HorizonsBattleAITest : public HeroCommandFixture
{
protected:
	std::shared_ptr<Capture> callback;
	std::shared_ptr<CBattleGameInterface> controller;

	void mapLoaded(CMap * map) override
	{
		HeroCommandFixture::mapLoaded(map);
		if(!useCommands)
			captureLegacyPerkOfferPolicy(*map);
	}

	void connect(EComputerPlay piece = EComputerPlay::KING)
	{
		callback = std::make_shared<Capture>();
		callback->onBattleStarted(battle());
		controller = AIFactory::createBattleAI("HorizonsBattleAI");
		ASSERT_TRUE(controller);
		AutocombatPreferences preferences;
		preferences.play = piece;
		controller->initBattleInterface(nullptr, callback, preferences);
	}

	void select(const CStack * unit)
	{
		BattleSetActiveStack activation;
		activation.battleID = BattleID(0);
		activation.stack = unit->unitId();
		activation.reason = BattleUnitTurnReason::TURN_QUEUE;
		gameHandler->sendAndApply(activation);
		controller->activeStack(BattleID(0), unit);
	}

	bool submitCaptured()
	{
		return gameHandler->battles->makePlayerBattleAction(BattleID(0), PlayerColor(0), *callback->sent);
	}
};

TEST_F(HorizonsBattleAITest, RangedAttackDamagesTheSelectedEnemy)
{
	useCommands = false;
	startGame();
	startBattle();
	auto * archers = addStack(BattleSide::ATTACKER, CreatureID::ARCHER, BattleHex(leftHex - 3), 10);
	auto * enemy = addStack(BattleSide::DEFENDER, CreatureID::ARCHER, BattleHex(rightHex + 2), 30);
	beginCombat();
	connect();
	select(archers);
	ASSERT_TRUE(callback->sent);
	ASSERT_EQ(callback->sent->actionType, EActionType::SHOOT);
	ASSERT_EQ(callback->sent->target.size(), 1u);
	EXPECT_TRUE(enemy->coversPos(callback->sent->target.front().hexValue));
	const auto health = enemy->getAvailableHealth();
	ASSERT_TRUE(submitCaptured());
	EXPECT_LT(enemy->getAvailableHealth(), health);
}

TEST_F(HorizonsBattleAITest, HeroSelectsAndServerAppliesAnOrderWithoutASpellbook)
{
	startGame();
	startBattle();
	// Lines close enough that an Order changes something this round.
	auto * infantry = addStack(BattleSide::ATTACKER, creatureByName("core:swordsman"), BattleHex(leftHex - 2), 50);
	addStack(BattleSide::DEFENDER, creatureByName("core:swordsman"), BattleHex(rightHex), 45);
	beginCombat();
	connect();
	select(infantry);
	ASSERT_TRUE(callback->sent);
	ASSERT_EQ(callback->sent->actionType, EActionType::HERO_COMMAND);
	EXPECT_NE(callback->sent->command, HeroCommand::NONE);
	EXPECT_TRUE(submitCaptured());
}

TEST_F(HorizonsBattleAITest, EngagedInfantryIssuesAnOrderThatCanHelpAStationaryAttack)
{
	startGame();
	startBattle();
	const auto swordsmen = creatureByName("core:swordsman");
	auto * infantry = addStack(BattleSide::ATTACKER, swordsmen, BattleHex(leftHex), 50);
	addStack(BattleSide::DEFENDER, swordsmen, BattleHex(rightHex), 45);
	beginCombat();
	connect();
	select(infantry);
	ASSERT_TRUE(callback->sent);
	ASSERT_EQ(callback->sent->actionType, EActionType::HERO_COMMAND);
	EXPECT_NE(callback->sent->command, HeroCommand::PRESS_THE_ATTACK);
	ASSERT_TRUE(submitCaptured());
}

TEST_F(HorizonsBattleAITest, ShootsTheActiveThreatWithoutWakingBlindedSurvivors)
{
	useCommands = false;
	startGame();
	startBattle();
	auto * shooter = addStack(BattleSide::ATTACKER, CreatureID::ARCHER, BattleHex(leftHex - 5), 12);
	auto * blinded = addStack(BattleSide::DEFENDER, CreatureID::ARCHER, BattleHex(rightHex), 100);
	auto * threat = addStack(BattleSide::DEFENDER, CreatureID::ARCHER, BattleHex(7, 4), 20);
	beginCombat();
	blinded->addNewBonus(std::make_shared<Bonus>(BonusDuration::UNTIL_BEING_ATTACKED, BonusType::NOT_ACTIVE,
		BonusSource::SPELL_EFFECT, 1, BonusSourceID(SpellID(SpellID::BLIND))));
	connect();
	select(shooter);
	ASSERT_TRUE(callback->sent);
	ASSERT_EQ(callback->sent->actionType, EActionType::SHOOT);
	ASSERT_TRUE(threat->coversPos(callback->sent->target.front().hexValue));
	const auto health = threat->getAvailableHealth();
	ASSERT_TRUE(submitCaptured());
	EXPECT_LT(threat->getAvailableHealth(), health);
	EXPECT_TRUE(blinded->hasBonusOfType(BonusType::NOT_ACTIVE));
}

TEST_F(HorizonsBattleAITest, FireballHitsTwoStacksFromAnEmptyHexAndSparesTheAlly)
{
	useCommands = false;
	startGame();
	giveArtifact(attackerSideHero, ArtifactID::SPELLBOOK, ArtifactPosition::SPELLBOOK);
	attackerSideHero->addSpellToSpellbook(SpellID::FIREBALL);
	attackerSideHero->setPrimarySkill(PrimarySkill::SPELL_POWER, 10, ChangeValueMode::ABSOLUTE);
	setTestSpellPointTotal(attackerSideHero, 100);
	startBattle();
	auto * ally = addStack(BattleSide::ATTACKER, CreatureID::ARCHER, BattleHex(5, 5), 60);
	auto * left = addStack(BattleSide::DEFENDER, CreatureID::ARCHER, BattleHex(6, 5), 60);
	auto * right = addStack(BattleSide::DEFENDER, CreatureID::ARCHER, BattleHex(8, 5), 60);
	beginCombat();
	connect();
	select(ally);
	ASSERT_TRUE(callback->sent);
	ASSERT_EQ(callback->sent->actionType, EActionType::HERO_SPELL);
	ASSERT_EQ(callback->sent->spell, SpellID::FIREBALL);
	ASSERT_EQ(callback->sent->target.size(), 1u);
	EXPECT_EQ(battle()->battleGetUnitByPos(callback->sent->target.front().hexValue, true), nullptr);
	const auto allyHealth = ally->getAvailableHealth();
	const auto leftHealth = left->getAvailableHealth();
	const auto rightHealth = right->getAvailableHealth();
	ASSERT_TRUE(submitCaptured());
	EXPECT_EQ(ally->getAvailableHealth(), allyHealth);
	EXPECT_LT(left->getAvailableHealth(), leftHealth);
	EXPECT_LT(right->getAvailableHealth(), rightHealth);
}

TEST_F(HorizonsBattleAITest, MagicArrowSkipsReadyMirrorScalesThatWouldTurnItOntoAnAlly)
{
	useCommands = false;
	startGame();
	giveArtifact(attackerSideHero, ArtifactID::SPELLBOOK, ArtifactPosition::SPELLBOOK);
	attackerSideHero->addSpellToSpellbook(SpellID::MAGIC_ARROW);
	attackerSideHero->setPrimarySkill(PrimarySkill::SPELL_POWER, 10, ChangeValueMode::ABSOLUTE);
	setTestSpellPointTotal(attackerSideHero, 100);
	startBattle();
	auto * ally = addStack(BattleSide::ATTACKER, CreatureID::ARCHER, BattleHex(9, 5), 60);
	auto * dragons = addStack(BattleSide::DEFENDER, creatureByName("core:fairieDragon"), BattleHex(10, 5), 5);
	auto * pikemen = addStack(BattleSide::DEFENDER, creatureByName("core:pikeman"), BattleHex(14, 9), 10);
	beginCombat();
	connect();
	select(ally);
	ASSERT_TRUE(callback->sent);
	// The scales would turn the arrow onto the Archers next to the Dragons.
	ASSERT_EQ(callback->sent->actionType, EActionType::HERO_SPELL);
	ASSERT_EQ(callback->sent->spell, SpellID::MAGIC_ARROW);
	ASSERT_EQ(callback->sent->target.size(), 1u);
	EXPECT_EQ(battle()->battleGetUnitByPos(callback->sent->target.front().hexValue), pikemen);
	const auto allyHealth = ally->getAvailableHealth();
	ASSERT_TRUE(submitCaptured());
	EXPECT_EQ(ally->getAvailableHealth(), allyHealth);
	EXPECT_TRUE(dragons->alive());
}

TEST_F(HorizonsBattleAITest, TwinArrowDrawsTheArrowToTheStackWithAValuableNeighbour)
{
	useCommands = false;
	startGame();
	giveArtifact(attackerSideHero, ArtifactID::SPELLBOOK, ArtifactPosition::SPELLBOOK);
	attackerSideHero->addSpellToSpellbook(SpellID::MAGIC_ARROW);
	attackerSideHero->setPrimarySkill(PrimarySkill::SPELL_POWER, 10, ChangeValueMode::ABSOLUTE);
	attackerSideHero->setSecSkillLevel(SecondarySkill(SecondarySkill::decode("new-horizons:sorceryMagic")), MasteryLevel::BASIC,
		ChangeValueMode::ABSOLUTE);
	attackerSideHero->applyPerkSelection({"new-horizons:sorceryMagic", "new-horizons:sorceryMagic.twinArrow"});
	setTestSpellPointTotal(attackerSideHero, 100);
	startBattle();
	auto * ally = addStack(BattleSide::ATTACKER, CreatureID::ARCHER, BattleHex(2, 5), 60);
	// Equal stacks. The nearest enemy of the first is a peasant, that of the other two is the other of them.
	auto * besideThePeasant = addStack(BattleSide::DEFENDER, creatureByName("core:swordsman"), BattleHex(14, 1), 40);
	addStack(BattleSide::DEFENDER, creatureByName("core:peasant"), BattleHex(13, 1), 1);
	auto * left = addStack(BattleSide::DEFENDER, creatureByName("core:swordsman"), BattleHex(12, 9), 40);
	auto * right = addStack(BattleSide::DEFENDER, creatureByName("core:swordsman"), BattleHex(14, 9), 40);
	beginCombat();
	connect();
	select(ally);
	ASSERT_TRUE(callback->sent);
	ASSERT_EQ(callback->sent->actionType, EActionType::HERO_SPELL);
	ASSERT_EQ(callback->sent->spell, SpellID::MAGIC_ARROW);
	ASSERT_EQ(callback->sent->target.size(), 1u);
	const auto * chosen = battle()->battleGetUnitByPos(callback->sent->target.front().hexValue);
	EXPECT_NE(chosen, besideThePeasant);
	EXPECT_TRUE(chosen == left || chosen == right);
	const auto leftHealth = left->getAvailableHealth();
	const auto rightHealth = right->getAvailableHealth();
	ASSERT_TRUE(submitCaptured());
	EXPECT_LT(left->getAvailableHealth(), leftHealth);
	EXPECT_LT(right->getAvailableHealth(), rightHealth);
}

TEST_F(HorizonsBattleAITest, SlowGoesToTheStackWhoseMagicResistanceShrinksItLeast)
{
	useCommands = false;
	startGame();
	giveArtifact(attackerSideHero, ArtifactID::SPELLBOOK, ArtifactPosition::SPELLBOOK);
	attackerSideHero->addSpellToSpellbook(SpellID::SLOW);
	setTestSpellPointTotal(attackerSideHero, 100);
	startBattle();
	auto * ally = addStack(BattleSide::ATTACKER, creatureByName("core:pikeman"), BattleHex(7, 5), 60);
	// The resistant stack comes first, so an even score would choose it. Both are about to attack.
	auto * resistant = addStack(BattleSide::DEFENDER, creatureByName("core:swordsman"), BattleHex(10, 3), 40);
	auto * plain = addStack(BattleSide::DEFENDER, creatureByName("core:swordsman"), BattleHex(10, 7), 40);
	resistant->addNewBonus(std::make_shared<Bonus>(BonusDuration::PERMANENT, BonusType::MAGIC_RESISTANCE,
		BonusSource::OTHER, 40, BonusSourceID()));
	beginCombat();
	connect();
	select(ally);
	ASSERT_TRUE(callback->sent);
	ASSERT_EQ(callback->sent->actionType, EActionType::HERO_SPELL);
	ASSERT_EQ(callback->sent->spell, SpellID::SLOW);
	ASSERT_EQ(callback->sent->target.size(), 1u);
	EXPECT_EQ(battle()->battleGetUnitByPos(callback->sent->target.front().hexValue), plain);
}

TEST_F(HorizonsBattleAITest, FocusEnablesAnUnengagedMeleeStackToTakeARangedShot)
{
	useCommands = false;
	startGame();
	const SpellID focus(SpellID::decode(newHorizonsFocusMagic::SPELL));
	ASSERT_TRUE(focus.hasValue());
	giveArtifact(attackerSideHero, ArtifactID::SPELLBOOK, ArtifactPosition::SPELLBOOK);
	attackerSideHero->addSpellToSpellbook(focus);
	setTestSpellPointTotal(attackerSideHero, 100);
	startBattle();
	const CreatureID ogre(CreatureID::decode("core:ogre"));
	auto * ogres = addStack(BattleSide::ATTACKER, ogre, BattleHex(2, 2), 34);
	auto * engaged = addStack(BattleSide::ATTACKER, ogre, BattleHex(11, 7), 80);
	auto * archers = addStack(BattleSide::ATTACKER, CreatureID::ARCHER, BattleHex(3, 9), 2);
	addStack(BattleSide::DEFENDER, creatureByName("core:pikeman"), BattleHex(8, 2), 60);
	addStack(BattleSide::DEFENDER, ogre, BattleHex(12, 7), 30);
	beginCombat();
	connect();
	ASSERT_FALSE(ogres->isShooter());
	ASSERT_TRUE(battle()->battleIsUnitBlocked(engaged));
	ASSERT_TRUE(archers->isShooter());
	select(ogres);
	ASSERT_TRUE(callback->sent);
	ASSERT_EQ(callback->sent->actionType, EActionType::HERO_SPELL);
	ASSERT_EQ(callback->sent->spell, focus);
	ASSERT_TRUE(submitCaptured());
	ASSERT_TRUE(newHorizonsFocusMagic::active(*ogres));
	EXPECT_FALSE(newHorizonsFocusMagic::active(*engaged));
	EXPECT_FALSE(newHorizonsFocusMagic::active(*archers));
	ASSERT_EQ(ogres->shots.available(), 3);
	callback->sent.reset();
	controller->activeStack(BattleID(0), ogres);
	ASSERT_TRUE(callback->sent);
	ASSERT_EQ(callback->sent->actionType, EActionType::SHOOT);
	ASSERT_FALSE(callback->sent->target.empty());
	const auto * victim = battle()->battleGetUnitByPos(callback->sent->target.front().hexValue);
	ASSERT_NE(victim, nullptr);
	const auto before = victim->getAvailableHealth();
	ASSERT_TRUE(submitCaptured());
	EXPECT_LT(victim->getAvailableHealth(), before);
	EXPECT_EQ(ogres->shots.available(), 2);
}

TEST_F(HorizonsBattleAITest, HeroRestoresActualCasualties)
{
	useCommands = false;
	startGame();
	const StackLocation army(attackerSideHero->id, SlotID(0));
	ASSERT_TRUE(gameHandler->changeStackType(army, CreatureID(CreatureID::ARCHER).toCreature()));
	ASSERT_TRUE(gameHandler->changeStackCount(army, 40, ChangeValueMode::ABSOLUTE));
	giveArtifact(attackerSideHero, ArtifactID::SPELLBOOK, ArtifactPosition::SPELLBOOK);
	attackerSideHero->addSpellToSpellbook(SpellID::RESURRECTION);
	attackerSideHero->setPrimarySkill(PrimarySkill::SPELL_POWER, 25, ChangeValueMode::ABSOLUTE);
	setTestSpellPointTotal(attackerSideHero, 100);
	startBattle();
	beginCombat();
	auto * injured = battle()->getStack(battle()->battleActiveUnit()->unitId());
	ASSERT_EQ(injured->unitSide(), BattleSide::ATTACKER);
	ASSERT_EQ(injured->creatureId(), CreatureID::ARCHER);
	int64_t wound = 25 * injured->getMaxHealth();
	injured->damage(wound);
	const auto before = injured->getCount();
	connect();
	const auto * spell = SpellID(SpellID::RESURRECTION).toSpell();
	const auto view = callback->getBattle(BattleID(0));
	ASSERT_TRUE(attackerSideHero->canCastThisSpell(spell));
	spells::BattleCast cast(view.get(), attackerSideHero, spells::Mode::HERO, spell);
	ASSERT_TRUE(spell->battleMechanics(&cast)->canBeCastAt({battle::Destination(injured)}));
	select(injured);
	ASSERT_TRUE(callback->sent);
	ASSERT_EQ(callback->sent->actionType, EActionType::HERO_SPELL);
	EXPECT_EQ(callback->sent->spell, SpellID::RESURRECTION);
	ASSERT_TRUE(submitCaptured());
	EXPECT_GT(injured->getCount(), before);
}

class HorizonsBattleAIGateTest : public HorizonsBattleAITest
{
	void mapLoaded(CMap * map) override
	{
		BattleTestFixture::mapLoaded(map);
		for(const auto & object : map->objects)
			if(auto * hero = dynamic_cast<CGHeroInstance *>(object.get()); hero && hero->getOwner() == PlayerColor(0))
				hero->setHeroType(HeroTypeID(HeroTypeID::decode("core:calh")));
	}

protected:
	void openInfernoBattle()
	{
		startGame();
		const CreatureID imp(CreatureID::decode("core:imp"));
		const StackLocation origin(attackerSideHero->id, SlotID(0));
		ASSERT_TRUE(gameHandler->changeStackType(origin, imp.toCreature()));
		ASSERT_TRUE(gameHandler->changeStackCount(origin, 12, ChangeValueMode::ABSOLUTE));
		attackerSideHero->setSecSkillLevel(SecondarySkill(SecondarySkill::decode("new-horizons:demonicGating")),
			MasteryLevel::BASIC, ChangeValueMode::ABSOLUTE);
		auto & perks = const_cast<newHorizonsHeroes::PerkState &>(attackerSideHero->getPerkState());
		perkStateFixture::editRules(perks, [](JsonNode & rules) { rules["demonicGatingPolicy"]["version"].Integer() = 2; });
		perks.replaceSelected({});
		attackerSideHero->setDemonicReserve({});
		startBattle();
		beginCombat();
		connect();
	}

	/// Answers the hero's prompts until the active stack itself acts.
	void decideStackAction()
	{
		const auto * active = battle()->battleGetStackByID(battle()->battleActiveUnit()->unitId());
		ASSERT_EQ(active->creatureId(), CreatureID(CreatureID::decode("core:imp")));
		for(int prompt = 0; prompt < 3; ++prompt)
		{
			controller->activeStack(BattleID(0), active);
			ASSERT_TRUE(callback->sent);
			if(callback->sent->actionType != EActionType::HERO_COMMAND)
				break;
			ASSERT_TRUE(submitCaptured());
		}
		ASSERT_EQ(callback->sent->actionType, EActionType::DEMONIC_GATING);
	}
};

TEST_F(HorizonsBattleAIGateTest, DistantOriginalInfernoStackOpensATemporaryGate)
{
	if(!vstd::contains(LIBRARY->modh->getActiveMods(), GameConstants::NEW_HORIZONS_MOD_SCOPE))
		GTEST_SKIP() << "Requires New Horizons content";
	ASSERT_NO_FATAL_FAILURE(openInfernoBattle());
	ASSERT_NO_FATAL_FAILURE(decideStackAction());
	ASSERT_TRUE(submitCaptured());
	const auto & arrivals = battle()->getSide(BattleSide::ATTACKER).pendingDemonicGates;
	ASSERT_EQ(arrivals.size(), 1u);
	EXPECT_TRUE(arrivals.front().temporary);
	EXPECT_EQ(arrivals.front().count, 3);
}

TEST_F(HorizonsBattleAIGateTest, AGateOverAMineTheStackCannotSeeIsTaken)
{
	if(!vstd::contains(LIBRARY->modh->getActiveMods(), GameConstants::NEW_HORIZONS_MOD_SCOPE))
		GTEST_SKIP() << "Requires New Horizons content";
	ASSERT_NO_FATAL_FAILURE(openInfernoBattle());
	for(int tile = 0; tile < GameConstants::BFIELD_SIZE; ++tile)
		if(const BattleHex hex(tile); hex.isAvailable() && !battle()->battleGetUnitByPos(hex, true))
			hiddenObstacles::place(*battle(), SpellID::LAND_MINE, BattleSide::DEFENDER, hex);
	ASSERT_NO_FATAL_FAILURE(decideStackAction());
	EXPECT_TRUE(submitCaptured());
	EXPECT_EQ(battle()->getSide(BattleSide::ATTACKER).pendingDemonicGates.size(), 1u);
}

class HorizonsSupportMachineTest : public HorizonsBattleAITest
{
protected:
	void equip(const char * artifact, ArtifactPosition position)
	{
		startGame();
		attackerSideHero->setSecSkillLevel(SecondarySkill(SecondarySkill::decode("new-horizons:quartermaster")),
			MasteryLevel::EXPERT, ChangeValueMode::ABSOLUTE);
		giveArtifact(attackerSideHero, ArtifactID(ArtifactID::decode(artifact)), position);
	}

	void openBattle()
	{
		startBattle();
		beginCombat();
		connect();
	}

	CStack * tent()
	{
		for(const auto & stack : battle()->stacks)
			if(stack->unitSide() == BattleSide::ATTACKER && stack->isFirstAidTent())
				return stack.get();
		return nullptr;
	}

	void selectMachineAction(const CStack * unit)
	{
		select(unit);
		for(int prompt = 0; prompt < 3 && callback->sent && callback->sent->actionType == EActionType::HERO_COMMAND; ++prompt)
		{
			ASSERT_TRUE(submitCaptured());
			callback->sent.reset();
			controller->activeStack(BattleID(0), unit);
		}
		ASSERT_TRUE(callback->sent);
	}

	void SetUp() override
	{
		HorizonsBattleAITest::SetUp();
		if(!vstd::contains(LIBRARY->modh->getActiveMods(), GameConstants::NEW_HORIZONS_MOD_SCOPE))
			GTEST_SKIP() << "Requires faction support machines";
	}
};

TEST_F(HorizonsSupportMachineTest, GroveTreatsTwoSeparatedStacksFromAnEmptyHex)
{
	ASSERT_NO_FATAL_FAILURE(equip("new-horizons:groveSanctuary", ArtifactPosition::MACH3));
	attackerSideHero->clearSlots();
	ASSERT_TRUE(attackerSideHero->setCreature(SlotID(0), CreatureID::ARCHER, 35));
	ASSERT_TRUE(attackerSideHero->setCreature(SlotID(1), CreatureID::ARCHER, 35));
	ASSERT_NO_FATAL_FAILURE(openBattle());
	ASSERT_NE(tent(), nullptr);
	const CStack * left = nullptr;
	const CStack * right = nullptr;
	for(const auto & stack : battle()->stacks)
	{
		if(stack->unitSide() != BattleSide::ATTACKER || stack->creatureId() != CreatureID::ARCHER)
			continue;
		const bool first = stack->unitSlot() == SlotID(0);
		(first ? left : right) = stack.get();
		auto state = stack->acquireState();
		state->setPosition(BattleHex(first ? 5 : 7, 5));
		int64_t wounds = 103;
		state->damage(wounds);
		battle()->updateUnit(stack->unitId(), state->save(), -wounds);
	}
	ASSERT_NE(left, nullptr);
	ASSERT_NE(right, nullptr);
	const auto context = tentActions::context(*battle(), tent());
	ASSERT_TRUE(context);
	ASSERT_EQ(context->kind, tentActions::Kind::GROVE_SANCTUARY);
	ASSERT_EQ(tentActions::planMultiTarget(*context, {battle::Destination(BattleHex(6, 5))}).heals.size(), 2u);
	const auto leftBefore = left->getAvailableHealth();
	const auto rightBefore = right->getAvailableHealth();
	ASSERT_NO_FATAL_FAILURE(selectMachineAction(tent()));
	ASSERT_EQ(callback->sent->actionType, EActionType::STACK_HEAL);
	ASSERT_EQ(callback->sent->target.size(), 1u);
	EXPECT_EQ(battle()->battleGetUnitByPos(callback->sent->target[0].hexValue), nullptr);
	ASSERT_TRUE(submitCaptured());
	EXPECT_GT(left->getAvailableHealth(), leftBefore);
	EXPECT_GT(right->getAvailableHealth(), rightBefore);
}

TEST_F(HorizonsSupportMachineTest, ShadowApothecaryFreesABlockedShooterWhoCanThenFire)
{
	ASSERT_NO_FATAL_FAILURE(equip("new-horizons:shadowApothecary", ArtifactPosition::MACH3));
	ASSERT_NO_FATAL_FAILURE(openBattle());
	ASSERT_NE(tent(), nullptr);
	auto * shooter = addStack(BattleSide::ATTACKER, CreatureID::ARCHER, BattleHex(5, 5), 40);
	auto * enemy = addStack(BattleSide::DEFENDER, creatureByName("core:pikeman"), BattleHex(6, 5), 100);
	ASSERT_FALSE(battle()->battleCanShootAction(shooter, enemy->getPosition()));
	int64_t wound = 25;
	shooter->damage(wound);
	const auto hp = shooter->getAvailableHealth();
	const auto before = shooter->getPosition();
	ASSERT_NO_FATAL_FAILURE(selectMachineAction(tent()));
	ASSERT_EQ(callback->sent->actionType, EActionType::STACK_HEAL);
	ASSERT_EQ(callback->sent->target.size(), 2u);
	ASSERT_TRUE(submitCaptured());
	EXPECT_GT(shooter->getAvailableHealth(), hp);
	EXPECT_NE(shooter->getPosition(), before);
	ASSERT_TRUE(battle()->battleCanShootAction(shooter, enemy->getPosition()));
	ASSERT_NO_FATAL_FAILURE(selectMachineAction(shooter));
	ASSERT_EQ(callback->sent->actionType, EActionType::SHOOT);
	ASSERT_TRUE(submitCaptured());
}

TEST_F(HorizonsSupportMachineTest, LizardmenWithAVenomCauldronPoisonAFreshTarget)
{
	ASSERT_NO_FATAL_FAILURE(equip("new-horizons:venomCauldron", ArtifactPosition::MACH2));
	ASSERT_NO_FATAL_FAILURE(openBattle());
	auto * shooter = addStack(BattleSide::ATTACKER, creatureByName("core:lizardman"), BattleHex(4, 5), 40);
	auto * poisoned = addStack(BattleSide::DEFENDER, creatureByName("core:pikeman"), BattleHex(7, 4), 100);
	auto * fresh = addStack(BattleSide::DEFENDER, creatureByName("core:pikeman"), BattleHex(7, 6), 100);
	ASSERT_TRUE(physicalPoison::apply(poisoned, 150, shooter->unitId()));
	ASSERT_TRUE(battle()->battleCanShootAction(shooter, poisoned->getPosition()));
	ASSERT_TRUE(battle()->battleCanShootAction(shooter, fresh->getPosition()));
	const auto previousHP = fresh->getAvailableHealth();
	ASSERT_NO_FATAL_FAILURE(selectMachineAction(shooter));
	ASSERT_EQ(callback->sent->actionType, EActionType::SHOOT);
	ASSERT_EQ(callback->sent->target.size(), 1u);
	ASSERT_TRUE(fresh->coversPos(callback->sent->target.front().hexValue));
	ASSERT_TRUE(submitCaptured());
	EXPECT_LT(fresh->getAvailableHealth(), previousHP);
	EXPECT_TRUE(fresh->equipmentPoison);
	EXPECT_GT(fresh->physicalPoisonBaseDamage, 0);
	EXPECT_EQ(fresh->physicalPoisonSourceStackId, static_cast<int32_t>(shooter->unitId()));
}

TEST_F(HorizonsBattleAITest, MeleeScreenWaitsForEnemyApproachWhileItsArchersCanFire)
{
	useCommands = false;
	startGame();
	const StackLocation ranged(attackerSideHero->id, SlotID(0));
	const StackLocation attackers(defenderSideHero->id, SlotID(0));
	ASSERT_TRUE(gameHandler->changeStackType(ranged, CreatureID(CreatureID::ARCHER).toCreature()));
	ASSERT_TRUE(gameHandler->changeStackCount(ranged, 30, ChangeValueMode::ABSOLUTE));
	ASSERT_TRUE(gameHandler->changeStackType(attackers, CreatureID(CreatureID::decode("core:ogre")).toCreature()));
	ASSERT_TRUE(gameHandler->changeStackCount(attackers, 50, ChangeValueMode::ABSOLUTE));
	startBattle();
	const auto * enemy = battle()->battleAliveUnits(BattleSide::DEFENDER).front();
	auto * screen = addStack(BattleSide::ATTACKER, CreatureID(CreatureID::decode("core:pikeman")), BattleHex(enemy->getPosition().toInt() - 7), 20);
	beginCombat();
	connect();
	select(screen);
	ASSERT_TRUE(callback->sent);
	ASSERT_EQ(callback->sent->actionType, EActionType::WAIT);
	ASSERT_TRUE(submitCaptured());
	EXPECT_TRUE(screen->waitedThisTurn);
}

TEST_F(HorizonsBattleAITest, GivesDoubleShooterATargetThatCanAbsorbBothStrikes)
{
	useCommands = false;
	startGame();
	startBattle();
	const auto pike = CreatureID(CreatureID::decode("core:pikeman"));
	auto * shooter = addStack(BattleSide::ATTACKER, CreatureID(CreatureID::decode("core:marksman")), BattleHex(leftHex - 3), 12);
	auto * remnants = addStack(BattleSide::DEFENDER, pike, BattleHex(rightHex + 1), 80);
	auto * column = addStack(BattleSide::DEFENDER, pike, BattleHex(rightHex + 1 - GameConstants::BFIELD_WIDTH), 80);
	beginCombat();
	connect();
	const auto view = callback->getBattle(BattleID(0));
	ASSERT_EQ(shooter->getTotalAttacks(true), 2);
	const auto first = view->battleEstimateDamage(BattleAttackInfo(shooter, remnants, 0, true)).damage;
	const auto other = view->battleEstimateDamage(BattleAttackInfo(shooter, column, 0, true)).damage;
	ASSERT_EQ(first.min, other.min);
	ASSERT_EQ(first.max, other.max);
	// Both targets return the same value for one shot. Only the column can
	// absorb a second full shot; the earlier-created remnants are almost gone.
	int64_t wound = remnants->getAvailableHealth() - first.max - 1;
	ASSERT_GT(wound, 0);
	remnants->damage(wound);
	select(shooter);
	ASSERT_TRUE(callback->sent);
	ASSERT_EQ(callback->sent->actionType, EActionType::SHOOT);
	ASSERT_TRUE(column->coversPos(callback->sent->target.front().hexValue));
	const auto health = column->getAvailableHealth();
	const auto attacks = server.attacks.size();
	ASSERT_TRUE(submitCaptured());
	EXPECT_EQ(server.attacks.size() - attacks, 2u);
	EXPECT_LT(column->getAvailableHealth(), health);
}

TEST_F(HorizonsBattleAITest, ReservesUncontestedInfantryMoveUntilTheOpponentCommits)
{
	useCommands = false;
	startGame();
	startBattle();
	beginCombat();
	connect();
	const auto * attacker = battle()->battleGetStackByID(battle()->battleAliveUnits(BattleSide::ATTACKER).front()->unitId());
	select(attacker);
	ASSERT_TRUE(callback->sent);
	ASSERT_EQ(callback->sent->actionType, EActionType::WAIT);
	ASSERT_TRUE(submitCaptured());
	ASSERT_TRUE(attacker->waitedThisTurn);
	// Re-enter this creature's activation as in the waiting phase. It must
	// spend its reserved movement even if the other army has also waited.
	select(attacker);
	ASSERT_TRUE(callback->sent);
	ASSERT_EQ(callback->sent->actionType, EActionType::WALK);
	ASSERT_TRUE(submitCaptured());
}

TEST_F(HorizonsBattleAITest, aKnightAdvancesWhereAKingLetsTheOpponentCome)
{
	useCommands = false;
	startGame();
	startBattle();
	beginCombat();
	connect(EComputerPlay::KNIGHT);
	select(battle()->battleGetStackByID(battle()->battleAliveUnits(BattleSide::ATTACKER).front()->unitId()));
	ASSERT_TRUE(callback->sent);
	EXPECT_EQ(callback->sent->actionType, EActionType::WALK);
	EXPECT_TRUE(submitCaptured());
}

TEST_F(HorizonsBattleAITest, WalksIntoContactToDenyAVolleyWhenRetaliationWouldKillTheBlocker)
{
	useCommands = false;
	startGame();
	for(auto * hero : {attackerSideHero, defenderSideHero})
	{
		const StackLocation slot(hero->id, SlotID(0));
		ASSERT_TRUE(gameHandler->changeStackType(slot, CreatureID(CreatureID::ARCHER).toCreature()));
		ASSERT_TRUE(gameHandler->changeStackCount(slot, 80, ChangeValueMode::ABSOLUTE));
	}
	startBattle();
	auto * archers = battle()->getStack(battle()->battleAliveUnits(BattleSide::ATTACKER).front()->unitId());
	const auto * shooter = battle()->battleAliveUnits(BattleSide::DEFENDER).front();
	archers->setPosition(BattleHex(shooter->getPosition().toInt() - 6));
	auto * blocker = addStack(BattleSide::ATTACKER, CreatureID(CreatureID::decode("core:pikeman")),
		BattleHex(shooter->getPosition().toInt() - 3), 1);
	beginCombat();
	connect();
	ASSERT_TRUE(battle()->battleCanShootAction(shooter, archers->getPosition()));
	select(blocker);
	ASSERT_TRUE(callback->sent);
	ASSERT_EQ(callback->sent->actionType, EActionType::WALK);
	ASSERT_TRUE(submitCaptured());
	EXPECT_TRUE(blocker->alive());
	EXPECT_TRUE(battle()->isMeleeAttackPossible(blocker, shooter));
	EXPECT_FALSE(battle()->battleCanShootAction(shooter, archers->getPosition()));
}
