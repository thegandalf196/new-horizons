/*
 * NewHorizonsFireWallTest.cpp, part of VCMI engine
 *
 * License: GNU General Public License v2.0 or later; see license.txt
 */
#include "StdInc.h"
#include "../../OriginalDataRequirement.h"
#include "../../../lib/spells/ISpellMechanics.h"
#include "../../../lib/spells/CSpell.h"

#include "HeroCommandFixture.h"
#include "../../hero/NewHorizonsHeroRulesFixture.h"
#include "../../../lib/battle/BattleAction.h"
#include "../../../lib/battle/CObstacleInstance.h"
#include "../../../lib/bonuses/Bonus.h"
#include "../../../lib/serializer/CMemorySerializer.h"
#include "../../../lib/spells/ObstacleCasterProxy.h"
#include "../../../lib/spells/NewHorizonsFireWall.h"

#include <algorithm>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>

namespace
{
constexpr auto havocMagicSkillId = "new-horizons:havocMagic";
constexpr auto pyromancerPerkId = "new-horizons:havocMagic.pyromancer";
constexpr auto cryomancerPerkId = "new-horizons:havocMagic.cryomancer";

bool setPerkActive(JsonNode & rules, std::string_view skillId, std::string_view perkId)
{
	auto & perks = rules["skills"][std::string(skillId)]["perks"].Vector();
	const auto found = std::find_if(perks.begin(), perks.end(), [perkId](const JsonNode & perk)
	{
		return perk["id"].String() == perkId;
	});
	if(found == perks.end())
		return false;

	(*found)["effect"]["status"].String() = "active";
	return true;
}

class NewHorizonsFireWallRuntimeTest : public HeroCommandFixture
{
protected:
	bool omitGroundedFlyerPolicy = false;
	int32_t schoolRank = 3;
	void mapLoaded(CMap * map) override
	{
		HeroCommandFixture::mapLoaded(map);
		JsonNode magicRules(JsonPath::builtin("config/newHorizonsMagic"));
		if(omitGroundedFlyerPolicy)
			magicRules["spells"]["core:fireWall"].Struct().erase("burnGroundedFlyers");
		map->overrideGameSetting(EGameSettings::MAGIC_NEW_HORIZONS, magicRules);
		map->overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS, testHeroRules());
		JsonNode perkRules(JsonPath::builtin("config/newHorizonsPerks"));
		if(!setPerkActive(perkRules, havocMagicSkillId, pyromancerPerkId)
			|| !setPerkActive(perkRules, havocMagicSkillId, cryomancerPerkId))
			throw std::runtime_error("Missing Pyromancer or Cryomancer from the New Horizons perk registry");
		map->overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS_PERKS, std::move(perkRules));
		captureLegacyPerkOfferPolicy(*map);
	}

	void prepareFireWall(int32_t spellPower = 43, bool selectPyromancer = false)
	{
		prepareCommands(true);
		attackerSideHero->setPrimarySkill(PrimarySkill::SPELL_POWER, spellPower, ChangeValueMode::ABSOLUTE);
		if(selectPyromancer)
		{
			const int havocMagic = SecondarySkill::decode(havocMagicSkillId);
			ASSERT_GE(havocMagic, 0);
			attackerSideHero->setSecSkillLevel(SecondarySkill(havocMagic), MasteryLevel::BASIC,
				ChangeValueMode::ABSOLUTE);
			attackerSideHero->applyPerkSelection({havocMagicSkillId, pyromancerPerkId});
			ASSERT_TRUE(attackerSideHero->hasActivePerk(havocMagicSkillId, pyromancerPerkId));
		}
		attackerSideHero->setPrimarySkill(PrimarySkill::KNOWLEDGE, 100, ChangeValueMode::ABSOLUTE);
		setTestSpellPointTotal(attackerSideHero, attackerSideHero->manaLimit());
		attackerSideHero->addNewBonus(std::make_shared<Bonus>(BonusDuration::PERMANENT,
			BonusType::MAGIC_SCHOOL_SKILL, BonusSource::OTHER, schoolRank, BonusSourceID(), BonusSubtypeID(SpellSchool::ANY)));
		attackerSideHero->addSpellToSpellbook(SpellID::FIRE_WALL);
	}

	BattleAction fireWallAction(const BattleHex & start, BattleHex::EDir direction) const
	{
		BattleAction action;
		action.actionType = EActionType::HERO_SPELL;
		action.side = BattleSide::ATTACKER;
		action.spell = SpellID::FIRE_WALL;
		action.aimToHex(start);
		action.spellFireWallDirection = direction;
		return action;
	}
};
}

TEST(NewHorizonsFireWallTest, DirectionActionAndActivationStateRequireCanonicalProtocol)
{
	VCMI_TEST_REQUIRE_ORIGINAL_DATA();
	BattleAction action;
	action.side = BattleSide::ATTACKER;
	action.actionType = EActionType::HERO_SPELL;
	action.spell = SpellID::FIRE_WALL;
	action.aimToHex(BattleHex(70));
	action.spellFireWallDirection = BattleHex::RIGHT;

	CMemorySerializer current;
	current.oser.version = ESerializationVersion::CURRENT;
	current.iser.version = ESerializationVersion::CURRENT;
	ASSERT_NO_THROW(current.oser & action);
	BattleAction restored;
	ASSERT_NO_THROW(current.iser & restored);
	ASSERT_EQ(restored.target.size(), 1u);
	EXPECT_EQ(restored.target.front().hexValue, BattleHex(70));
	EXPECT_EQ(restored.spellFireWallDirection, BattleHex::RIGHT);

	SpellCreatedObstacle obstacle;
	obstacle.ID = SpellID::FIRE_WALL;
	obstacle.damageSnapshot = true;
	obstacle.minimalDamage = 83;
	obstacle.turnsRemaining = 3;
	obstacle.lastTriggerUnit = 17;
	obstacle.lastTriggerActivation = 9;
	CMemorySerializer obstacleCurrent;
	obstacleCurrent.oser.version = ESerializationVersion::CURRENT;
	obstacleCurrent.iser.version = ESerializationVersion::CURRENT;
	ASSERT_NO_THROW(obstacleCurrent.oser & obstacle);
	SpellCreatedObstacle restoredObstacle;
	ASSERT_NO_THROW(obstacleCurrent.iser & restoredObstacle);
	EXPECT_TRUE(restoredObstacle.damageSnapshot);
	EXPECT_EQ(restoredObstacle.minimalDamage, 83);
	EXPECT_EQ(restoredObstacle.turnsRemaining, 3);
	EXPECT_EQ(restoredObstacle.lastTriggerUnit, 17);
	EXPECT_EQ(restoredObstacle.lastTriggerActivation, 9);

	// Isolate the Fire Wall activation fields for the older-protocol rejection.
	obstacle.damageSnapshot = false;
}

TEST(NewHorizonsFireWallTest, TriggerProxyUsesTheCastTimeSnapshotExactly)
{
	SpellCreatedObstacle obstacle;
	obstacle.ID = SpellID::FIRE_WALL;
	obstacle.minimalDamage = 83;
	obstacle.damageSnapshot = true;
	spells::ObstacleCasterProxy proxy(PlayerColor(0), nullptr, obstacle);

	EXPECT_EQ(proxy.getSpellBonus(nullptr, 85, nullptr), 85);
	EXPECT_EQ(proxy.getEffectValue(nullptr), 83);
}

TEST(NewHorizonsFireWallTest, GroundedFlyerPolicyIsCapturedBooleanAndAbsentOrFalseRetainsLegacy)
{
	JsonNode rules(JsonPath::builtin("config/newHorizonsMagic"));
	ASSERT_TRUE(newHorizonsFireWall::groundedFlyersBurn(rules));
	rules["spells"]["core:fireWall"]["burnGroundedFlyers"].Bool() = false;
	EXPECT_FALSE(newHorizonsFireWall::groundedFlyersBurn(rules));
	rules["spells"]["core:fireWall"].Struct().erase("burnGroundedFlyers");
	EXPECT_FALSE(newHorizonsFireWall::groundedFlyersBurn(rules));
	rules["spells"]["core:fireWall"]["burnGroundedFlyers"].String() = "true";
	EXPECT_FALSE(newHorizonsFireWall::groundedFlyersBurn(rules));
	rules["spells"]["core:fireWall"]["burnGroundedFlyers"].Bool() = true;
	rules["rulesetVersion"].Integer() = newHorizonsMagic::DIRECT_DAMAGE_RULESET_VERSION;
	EXPECT_FALSE(newHorizonsFireWall::groundedFlyersBurn(rules));
}

TEST_F(NewHorizonsFireWallRuntimeTest, ServerBuildsThreeHexLineAndRejectsInvalidPlacements)
{
	prepareFireWall();
	EXPECT_FALSE(attackerSideHero->hasActivePerk(havocMagicSkillId, pyromancerPerkId));
	const auto mana = attackerSideHero->getManaAvailable();

	ASSERT_TRUE(gameHandler->battles->makePlayerBattleAction(BattleID(0), PlayerColor(0),
		fireWallAction(BattleHex(70), BattleHex::RIGHT)));
	ASSERT_EQ(battle()->obstacles.size(), 1u);
	const auto * wall = dynamic_cast<const SpellCreatedObstacle *>(battle()->obstacles.front().get());
	ASSERT_NE(wall, nullptr);
	EXPECT_EQ(wall->customSize.size(), 3u);
	EXPECT_TRUE(wall->customSize.contains(BattleHex(70)));
	EXPECT_TRUE(wall->customSize.contains(BattleHex(71)));
	EXPECT_TRUE(wall->customSize.contains(BattleHex(72)));
	EXPECT_EQ(wall->minimalDamage, 83); // 40 + 1.0 * Spell Power
	EXPECT_TRUE(wall->damageSnapshot);
	EXPECT_TRUE(wall->passable);
	EXPECT_EQ(wall->turnsRemaining, 3); // canonical Fire Wall lasts three full rounds

	// Canonical New Horizons Fire Wall is level 3 and costs 12 mana.
	EXPECT_EQ(attackerSideHero->getManaAvailable(), mana - 12);
}

TEST_F(NewHorizonsFireWallRuntimeTest, PyromancerDamageIsLatchedForLaterFireWallTriggers)
{
	prepareFireWall(43, true);
	ASSERT_TRUE(gameHandler->battles->makePlayerBattleAction(BattleID(0), PlayerColor(0),
		fireWallAction(BattleHex(70), BattleHex::RIGHT)));
	ASSERT_EQ(battle()->obstacles.size(), 1u);
	const auto * wall = dynamic_cast<const SpellCreatedObstacle *>(battle()->obstacles.front().get());
	ASSERT_NE(wall, nullptr);
	EXPECT_EQ(wall->minimalDamage, 96); // 40 + floor(43 * 1.15 Havoc * 1.15 Pyromancer)
	EXPECT_TRUE(wall->damageSnapshot);

	auto * foe = addStack(BattleSide::DEFENDER, creatureByName("core:pikeman"), BattleHex(70), 100);
	ASSERT_NE(foe, nullptr);
	const auto healthBefore = foe->getAvailableHealth();
	ASSERT_TRUE(battle()->handleObstacleTriggersForUnit(*gameHandler->spellEnv, *foe));
	EXPECT_EQ(healthBefore - foe->getAvailableHealth(), 96)
		<< "The stored cast-time value must not receive Pyromancer again at the later trigger";
}

TEST_F(NewHorizonsFireWallRuntimeTest, PyromancerLeavesFireWallBaseUnscaledAtZeroSpellPower)
{
	prepareFireWall(0, true);
	ASSERT_TRUE(gameHandler->battles->makePlayerBattleAction(BattleID(0), PlayerColor(0),
		fireWallAction(BattleHex(70), BattleHex::RIGHT)));
	ASSERT_EQ(battle()->obstacles.size(), 1u);
	const auto * wall = dynamic_cast<const SpellCreatedObstacle *>(battle()->obstacles.front().get());
	ASSERT_NE(wall, nullptr);
	EXPECT_EQ(wall->minimalDamage, 40);
}

TEST_F(NewHorizonsFireWallRuntimeTest, ServerRejectsMissingDirectionBoundaryAndOccupiedLineAtomically)
{
	prepareFireWall();
	const auto mana = attackerSideHero->getManaAvailable();

	EXPECT_FALSE(gameHandler->battles->makePlayerBattleAction(BattleID(0), PlayerColor(0),
		fireWallAction(BattleHex(70), BattleHex::NONE)));
	EXPECT_FALSE(gameHandler->battles->makePlayerBattleAction(BattleID(0), PlayerColor(0),
		fireWallAction(BattleHex(15, 0), BattleHex::RIGHT)));
	addStack(BattleSide::DEFENDER, creatureByName("core:pikeman"), BattleHex(71), 10);
	EXPECT_FALSE(gameHandler->battles->makePlayerBattleAction(BattleID(0), PlayerColor(0),
		fireWallAction(BattleHex(70), BattleHex::RIGHT)));

	EXPECT_TRUE(battle()->obstacles.empty());
	EXPECT_EQ(attackerSideHero->getManaAvailable(), mana);
}

TEST_F(NewHorizonsFireWallRuntimeTest, GroundFriendAndFoeTriggerOnceAndFlyersOnlyBurnWhenGrounded)
{
	prepareFireWall();
	ASSERT_TRUE(gameHandler->battles->makePlayerBattleAction(BattleID(0), PlayerColor(0),
		fireWallAction(BattleHex(70), BattleHex::RIGHT)));
	ASSERT_EQ(battle()->obstacles.size(), 1u);

	auto * foe = addStack(BattleSide::DEFENDER, creatureByName("core:pikeman"), BattleHex(70), 100);
	const auto foeBefore = foe->getAvailableHealth();
	ASSERT_TRUE(battle()->handleObstacleTriggersForUnit(*gameHandler->spellEnv, *foe));
	EXPECT_EQ(foeBefore - foe->getAvailableHealth(), 83);
	ASSERT_EQ(battle()->obstacles.size(), 1u);
	const auto * wall = dynamic_cast<const SpellCreatedObstacle *>(battle()->obstacles.front().get());
	ASSERT_NE(wall, nullptr);
	EXPECT_EQ(wall->lastTriggerUnit, static_cast<si32>(foe->unitId()));
	EXPECT_EQ(wall->lastTriggerActivation, battle()->getActivationSerial());
	const auto foeAfter = foe->getAvailableHealth();
	// Movement can call the same trigger helper more than once during one
	// activation; the snapshot state prevents duplicate damage.
	ASSERT_TRUE(battle()->handleObstacleTriggersForUnit(*gameHandler->spellEnv, *foe));
	EXPECT_EQ(foe->getAvailableHealth(), foeAfter);

	// A fresh activation of the same creature is allowed to trigger again.
	battle()->nextTurn(foe->unitId(), BattleUnitTurnReason::TURN_QUEUE);
	ASSERT_TRUE(battle()->handleObstacleTriggersForUnit(*gameHandler->spellEnv, *foe));
	EXPECT_EQ(foeAfter - foe->getAvailableHealth(), 83);

	auto * friendUnit = addStack(BattleSide::ATTACKER, creatureByName("core:pikeman"), BattleHex(71), 100);
	const auto friendBefore = friendUnit->getAvailableHealth();
	ASSERT_TRUE(battle()->handleObstacleTriggersForUnit(*gameHandler->spellEnv, *friendUnit));
	EXPECT_EQ(friendBefore - friendUnit->getAvailableHealth(), 83);

	auto * flying = addStack(BattleSide::DEFENDER, creatureByName("core:pikeman"), BattleHex(72), 100);
	flying->addNewBonus(std::make_shared<Bonus>(BonusDuration::PERMANENT, BonusType::FLYING,
		BonusSource::OTHER, 0, BonusSourceID()));
	const auto flyingBefore = flying->getAvailableHealth();
	ASSERT_TRUE(newHorizonsFireWall::groundedFlyersBurn(battle()->getMagicRules()));
	// Airborne crossed-footprint callbacks do not burn or spend the wall's
	// activation receipt. Landing/activation uses the grounded callback below.
	ASSERT_TRUE(battle()->handleObstacleTriggersForUnitAtPositions(*gameHandler->spellEnv, *flying, {BattleHex(72)}));
	EXPECT_EQ(flying->getAvailableHealth(), flyingBefore);
	const auto * currentWall = dynamic_cast<const SpellCreatedObstacle *>(battle()->obstacles.front().get());
	ASSERT_NE(currentWall, nullptr);
	EXPECT_NE(currentWall->lastTriggerUnit, static_cast<si32>(flying->unitId()));
	ASSERT_TRUE(battle()->handleObstacleTriggersForUnit(*gameHandler->spellEnv, *flying));
	EXPECT_EQ(flyingBefore - flying->getAvailableHealth(), 83);
	const auto afterLanding = flying->getAvailableHealth();
	ASSERT_TRUE(battle()->handleObstacleTriggersForUnit(*gameHandler->spellEnv, *flying));
	EXPECT_EQ(flying->getAvailableHealth(), afterLanding);
	EXPECT_EQ(battle()->obstacles.size(), 1u);
}

TEST_F(NewHorizonsFireWallRuntimeTest, FlyingMovementCrossesFlameWithoutDamageButLandingBurns)
{
	prepareFireWall();
	ASSERT_TRUE(newHorizonsFireWall::groundedFlyersBurn(battle()->getMagicRules()));
	ASSERT_TRUE(gameHandler->battles->makePlayerBattleAction(BattleID(0), PlayerColor(0),
		fireWallAction(BattleHex(70), BattleHex::RIGHT)));
	auto * flying = addStack(BattleSide::ATTACKER, creatureByName("core:pikeman"), BattleHex(69), 100);
	flying->addNewBonus(std::make_shared<Bonus>(BonusDuration::PERMANENT, BonusType::FLYING,
		BonusSource::OTHER, 0, BonusSourceID()));
	BattleSetActiveStack activate;
	activate.battleID = BattleID(0);
	activate.stack = flying->unitId();
	activate.reason = BattleUnitTurnReason::TURN_QUEUE;
	gameHandler->sendAndApply(activate);
	const auto health = flying->getAvailableHealth();
	ASSERT_TRUE(gameHandler->battles->makePlayerBattleAction(BattleID(0), PlayerColor(0),
		BattleAction::makeMove(flying, BattleHex(73))));
	EXPECT_EQ(flying->getPosition(), BattleHex(73));
	EXPECT_EQ(flying->getAvailableHealth(), health);
	// An independent fresh flyer now lands instead of crossing the flame.
	auto * landing = addStack(BattleSide::ATTACKER, creatureByName("core:pikeman"), BattleHex(69), 100);
	landing->addNewBonus(std::make_shared<Bonus>(BonusDuration::PERMANENT, BonusType::FLYING,
		BonusSource::OTHER, 0, BonusSourceID()));
	activate.stack = landing->unitId();
	gameHandler->sendAndApply(activate);
	ASSERT_TRUE(gameHandler->battles->makePlayerBattleAction(BattleID(0), PlayerColor(0),
		BattleAction::makeMove(landing, BattleHex(72))));
	EXPECT_EQ(landing->getPosition(), BattleHex(72));
	EXPECT_EQ(health - landing->getAvailableHealth(), 83);
}

TEST_F(NewHorizonsFireWallRuntimeTest, ActualNormalActivationBurnsGroundedFlyerOnce)
{
	prepareFireWall();
	ASSERT_TRUE(newHorizonsFireWall::groundedFlyersBurn(battle()->getMagicRules()));
	ASSERT_TRUE(gameHandler->battles->makePlayerBattleAction(BattleID(0), PlayerColor(0),
		fireWallAction(BattleHex(70), BattleHex::RIGHT)));
	auto * flying = addStack(BattleSide::ATTACKER, creatureByName("core:pikeman"), BattleHex(70), 100);
	flying->addNewBonus(std::make_shared<Bonus>(BonusDuration::PERMANENT, BonusType::FLYING,
		BonusSource::OTHER, 0, BonusSourceID()));
	flying->addNewBonus(std::make_shared<Bonus>(BonusDuration::PERMANENT, BonusType::STACKS_INITIATIVE_FLAT,
		BonusSource::OTHER, 1000, BonusSourceID()));
	// Defer the new stack to the next round, where the real flow activates it.
	flying->movedThisRound = true;
	const auto health = flying->getAvailableHealth();
	endRound();
	ASSERT_EQ(battle()->battleActiveUnit()->unitId(), flying->unitId());
	EXPECT_EQ(health - flying->getAvailableHealth(), 83);
	const auto ready = std::find_if(server.inputReadyActivations.rbegin(), server.inputReadyActivations.rend(),
		[flying](const BattleSetActiveStack & pack) { return pack.stack == flying->unitId(); });
	ASSERT_NE(ready, server.inputReadyActivations.rend());
	const auto readyIndex = server.inputReadyActivations.size() - 1
		- static_cast<size_t>(std::distance(server.inputReadyActivations.rbegin(), ready));
	EXPECT_EQ(server.inputReadyHealth.at(readyIndex), flying->getAvailableHealth());
	EXPECT_EQ(ready->readyActivationSerial, battle()->getActivationSerial());
	EXPECT_EQ(battle()->getPendingActivationInputSerial(), -1);
	const auto afterActivation = flying->getAvailableHealth();
	ASSERT_TRUE(gameHandler->battles->makePlayerBattleAction(BattleID(0), PlayerColor(0),
		BattleAction::makeDefend(flying)));
	EXPECT_EQ(flying->getAvailableHealth(), afterActivation);
}

TEST_F(NewHorizonsFireWallRuntimeTest, CapturedAbsentPolicyRetainsGroundedFlyerImmunity)
{
	omitGroundedFlyerPolicy = true;
	prepareFireWall();
	ASSERT_FALSE(newHorizonsFireWall::groundedFlyersBurn(battle()->getMagicRules()));
	ASSERT_TRUE(gameHandler->battles->makePlayerBattleAction(BattleID(0), PlayerColor(0),
		fireWallAction(BattleHex(70), BattleHex::RIGHT)));
	auto * flying = addStack(BattleSide::DEFENDER, creatureByName("core:pikeman"), BattleHex(70), 100);
	flying->addNewBonus(std::make_shared<Bonus>(BonusDuration::PERMANENT, BonusType::FLYING,
		BonusSource::OTHER, 0, BonusSourceID()));
	const auto health = flying->getAvailableHealth();
	ASSERT_TRUE(battle()->handleObstacleTriggersForUnit(*gameHandler->spellEnv, *flying));
	EXPECT_EQ(flying->getAvailableHealth(), health);
}

TEST_F(NewHorizonsFireWallRuntimeTest, SpellContinuationsKeepTheSameActivationToken)
{
	prepareFireWall();
	ASSERT_TRUE(gameHandler->battles->makePlayerBattleAction(BattleID(0), PlayerColor(0),
		fireWallAction(BattleHex(70), BattleHex::RIGHT)));

	auto * foe = addStack(BattleSide::DEFENDER, creatureByName("core:pikeman"), BattleHex(70), 100);
	ASSERT_TRUE(battle()->handleObstacleTriggersForUnit(*gameHandler->spellEnv, *foe));
	const auto healthAfterFirstTrigger = foe->getAvailableHealth();
	const auto activation = battle()->getActivationSerial();

	// These transitions are continuations of the same creature activation. A
	// movement callback after either one must remain suppressed.
	battle()->nextTurn(foe->unitId(), BattleUnitTurnReason::HERO_SPELLCAST);
	EXPECT_EQ(battle()->getActivationSerial(), activation);
	ASSERT_TRUE(battle()->handleObstacleTriggersForUnit(*gameHandler->spellEnv, *foe));
	EXPECT_EQ(foe->getAvailableHealth(), healthAfterFirstTrigger);

	battle()->nextTurn(foe->unitId(), BattleUnitTurnReason::UNIT_SPELLCAST);
	EXPECT_EQ(battle()->getActivationSerial(), activation);
	ASSERT_TRUE(battle()->handleObstacleTriggersForUnit(*gameHandler->spellEnv, *foe));
	EXPECT_EQ(foe->getAvailableHealth(), healthAfterFirstTrigger);
}

TEST_F(NewHorizonsFireWallRuntimeTest, FireWallExpiresAfterThreeRoundBoundaries)
{
	prepareFireWall();
	ASSERT_TRUE(gameHandler->battles->makePlayerBattleAction(BattleID(0), PlayerColor(0),
		fireWallAction(BattleHex(70), BattleHex::RIGHT)));
	ASSERT_EQ(battle()->obstacles.size(), 1u);

	endRound();
	ASSERT_EQ(battle()->obstacles.size(), 1u);
	EXPECT_EQ(dynamic_cast<const SpellCreatedObstacle *>(battle()->obstacles.front().get())->turnsRemaining, 2);
	endRound();
	ASSERT_EQ(battle()->obstacles.size(), 1u);
	EXPECT_EQ(dynamic_cast<const SpellCreatedObstacle *>(battle()->obstacles.front().get())->turnsRemaining, 1);
	endRound();
	EXPECT_TRUE(battle()->obstacles.empty());
}

TEST_F(NewHorizonsFireWallRuntimeTest, SecondWindLethalWallTriggerAdvancesBattleFlow)
{
	prepareFireWall();
	ASSERT_TRUE(gameHandler->battles->makePlayerBattleAction(BattleID(0), PlayerColor(0),
		fireWallAction(BattleHex(70), BattleHex::RIGHT)));
	// The hero spell consumes this round's shared hero exchange.  Begin the
	// next round before issuing Second Wind so the command is independently
	// legal while the three-round wall is still active.
	endRound();

	// One Pikeman cannot survive the cast-time Fire Wall snapshot. Marking it
	// moved makes it a legal Second Wind recipient without requiring a separate
	// player action that would move the active fixture stack.
	auto * target = addStack(BattleSide::ATTACKER, creatureByName("core:pikeman"), BattleHex(70), 1);
	target->movedThisRound = true;
	// endRound() legitimately leaves whichever side wins the next-round queue
	// active. Pin this command test to an attacker activation so player/side
	// validation is deterministic across creature initiative data sets.
	auto * commander = addStack(BattleSide::ATTACKER, creatureByName("core:pikeman"), BattleHex(80), 10);
	battle()->activeStack = commander->unitId();
	const auto activation = battle()->getActivationSerial();
	ASSERT_TRUE(target->moved());

	ASSERT_TRUE(gameHandler->battles->makePlayerBattleAction(BattleID(0), PlayerColor(0),
		BattleAction::makeTargetedHeroCommand(BattleSide::ATTACKER, HeroCommand::SECOND_WIND, target->unitId())));
	EXPECT_FALSE(target->alive());
	EXPECT_GT(battle()->getActivationSerial(), activation);
	ASSERT_NE(battle()->battleActiveUnit(), nullptr);
	EXPECT_NE(battle()->battleActiveUnit()->unitId(), target->unitId());
}

TEST_F(NewHorizonsFireWallRuntimeTest, InsightSnapshotsOutputAndDurationBeforeCompletion)
{
	prepareFireWall();
	attackerSideHero->setHeroType(HeroTypeID(HeroTypeID::decode("core:solmyr")));
	const SecondarySkill wisdom(SecondarySkill::decode("new-horizons:wisdom"));
	attackerSideHero->setSecSkillLevel(wisdom, MasteryLevel::BASIC, ChangeValueMode::ABSOLUTE);
	attackerSideHero->applyPerkSelection({"new-horizons:wisdom", "new-horizons:wisdom.arcaneMomentum"});
	attackerSideHero->setSecSkillLevel(wisdom, MasteryLevel::ADVANCED, ChangeValueMode::ABSOLUTE);
	attackerSideHero->applyPerkSelection({"new-horizons:wisdom", "new-horizons:wisdom.arcaneInsight"});
	attackerSideHero->setSecSkillLevel(SecondarySkill(SecondarySkill::decode("new-horizons:metamagic")),
		MasteryLevel::EXPERT, ChangeValueMode::ABSOLUTE);
	ASSERT_TRUE(gameHandler->battles->makePlayerBattleAction(BattleID(0), PlayerColor(0),
		fireWallAction(BattleHex(70), BattleHex::RIGHT)));
	const auto * wall = dynamic_cast<const SpellCreatedObstacle *>(battle()->obstacles.front().get());
	ASSERT_NE(wall, nullptr);
	EXPECT_EQ(wall->minimalDamage, 83); // Raw damage still precedes target MDR.
	EXPECT_EQ(wall->capturedMdrPenetration["effectivenessBonusPercent"].Integer(), 25);
	EXPECT_EQ(wall->turnsRemaining, 3); // floor(3 * 1.25), first Momentum cast still zero.
	EXPECT_EQ(battle()->getWisdomCombatState(BattleSide::ATTACKER).priorCasts(SpellID::FIRE_WALL), 1);
	attackerSideHero->setSecSkillLevel(wisdom, MasteryLevel::NONE, ChangeValueMode::ABSOLUTE);
	CMemorySerializer wire;
	wire.oser & *wall;
	SpellCreatedObstacle restored;
	wire.iser & restored;
	auto * victim = addStack(BattleSide::DEFENDER, creatureByName("core:pikeman"), BattleHex(70), 100);
	spells::ObstacleCasterProxy proxy(PlayerColor(0), attackerSideHero, restored);
	const SpellID trigger(SpellID::decode("core:fireWallTrigger"));
	spells::BattleCast cast(battle(), &proxy, spells::Mode::PASSIVE, trigger.toSpell());
	const auto mechanics = trigger.toSpell()->battleMechanics(&cast);
	EXPECT_EQ(mechanics->adjustEffectValue(victim), 103); // floor(83 * 1.25), preserving the captured Insight after removal.
	EXPECT_EQ(mechanics->adjustEffectValue(victim), 103);
	EXPECT_EQ(restored.turnsRemaining, 3);
}

TEST_F(NewHorizonsFireWallRuntimeTest, DelayedEffectivenessFollowsRecipientMdrThenOneFloorAndNativeCap)
{
	prepareFireWall();
	auto * victim = addStack(BattleSide::DEFENDER, creatureByName("core:pikeman"), BattleHex(70), 100);
	victim->addNewBonus(std::make_shared<Bonus>(BonusDuration::PERMANENT,
		BonusType::SPELL_DAMAGE_REDUCTION, BonusSource::OTHER, 50, BonusSourceID(), BonusSubtypeID(SpellSchool::ANY)));
	SpellCreatedObstacle obstacle;
	obstacle.ID = SpellID::FIRE_WALL;
	obstacle.casterSide = BattleSide::ATTACKER;
	obstacle.casterPowerDivisor = 10;
	obstacle.minimalDamage = 7;
	obstacle.damageSnapshot = true;
	obstacle.capturedMdrPenetration["effectivenessBonusPercent"].Integer() = 25;
	spells::ObstacleCasterProxy proxy(PlayerColor(0), attackerSideHero, obstacle);
	const SpellID trigger(SpellID::decode("core:fireWallTrigger"));
	spells::BattleCast cast(battle(), &proxy, spells::Mode::PASSIVE, trigger.toSpell());
	const auto mechanics = trigger.toSpell()->battleMechanics(&cast);
	EXPECT_EQ(mechanics->adjustEffectValue(victim), 3); // floor(floor7*0.5)*1.25; prescalingraw would give4.
	EXPECT_EQ(mechanics->adjustEffectValue(victim), 3);
	victim->addNewBonus(std::make_shared<Bonus>(BonusDuration::PERMANENT,
		BonusType::DAMAGE_RECEIVED_CAP, BonusSource::OTHER, 10, BonusSourceID()));
	EXPECT_EQ(mechanics->adjustEffectValue(victim), 1);
}

TEST_F(NewHorizonsFireWallRuntimeTest, LethalActivationWallNeverReleasesInputForDeadStack)
{
	prepareFireWall();
	ASSERT_TRUE(gameHandler->battles->makePlayerBattleAction(BattleID(0), PlayerColor(0),
		fireWallAction(BattleHex(70), BattleHex::RIGHT)));
	auto * victim = addStack(BattleSide::ATTACKER, creatureByName("core:pikeman"), BattleHex(70), 1);
	victim->addNewBonus(std::make_shared<Bonus>(BonusDuration::PERMANENT, BonusType::STACKS_INITIATIVE_FLAT,
		BonusSource::OTHER, 1000, BonusSourceID()));
	victim->movedThisRound = true;
	const auto victimId = victim->unitId();
	const auto begin = server.inputReadyActivations.size();
	endRound();
	const auto * after = battle()->battleGetUnitByID(victimId);
	EXPECT_TRUE(!after || !after->alive());
	ASSERT_NE(battle()->battleActiveUnit(), nullptr);
	EXPECT_TRUE(battle()->battleActiveUnit()->alive());
	for(size_t i = begin; i < server.inputReadyActivations.size(); ++i)
		EXPECT_NE(server.inputReadyActivations[i].stack, victimId);
	EXPECT_EQ(battle()->getPendingActivationInputSerial(), -1);
}

TEST_F(NewHorizonsFireWallRuntimeTest, StationaryHazardsStillBurnOncePerFireWallActivation)
{
	prepareFireWall();
	ASSERT_TRUE(gameHandler->battles->makePlayerBattleAction(BattleID(0), PlayerColor(0),
		fireWallAction(BattleHex(70), BattleHex::RIGHT)));
	auto * foe = addStack(BattleSide::DEFENDER, creatureByName("core:pikeman"), BattleHex(70), 100);
	ASSERT_NE(foe, nullptr);
	const auto health = foe->getAvailableHealth();
	ASSERT_TRUE(battle()->handleStationaryObstacleTriggersForUnit(*gameHandler->spellEnv, *foe));

	EXPECT_EQ(health - foe->getAvailableHealth(), 83);
	ASSERT_TRUE(battle()->handleStationaryObstacleTriggersForUnit(*gameHandler->spellEnv, *foe));
	EXPECT_EQ(health - foe->getAvailableHealth(), 83);
	battle()->nextTurn(foe->unitId(), BattleUnitTurnReason::TURN_QUEUE);
	ASSERT_TRUE(battle()->handleStationaryObstacleTriggersForUnit(*gameHandler->spellEnv, *foe));
	EXPECT_EQ(health - foe->getAvailableHealth(), 166);
}

class NewHorizonsFireWallFlamesTest : public NewHorizonsFireWallRuntimeTest, public ::testing::WithParamInterface<int>
{
};

TEST_P(NewHorizonsFireWallFlamesTest, EveryBurningHexShowsAFlameUntilTheWallExpires)
{
	schoolRank = GetParam();
	prepareFireWall();
	ASSERT_TRUE(gameHandler->battles->makePlayerBattleAction(BattleID(0), PlayerColor(0),
		fireWallAction(BattleHex(70), BattleHex::BOTTOM_RIGHT)));
	ASSERT_EQ(battle()->obstacles.size(), 1u);
	const auto * wall = dynamic_cast<const SpellCreatedObstacle *>(battle()->obstacles.front().get());
	ASSERT_NE(wall, nullptr);
	EXPECT_EQ(wall->getAffectedTiles().size(), 3u);
	EXPECT_EQ(wall->getRenderTiles(), wall->getAffectedTiles());

	// A saved battle and the pack that announces a removal both carry the mark.
	CMemorySerializer saved;
	saved.oser & *wall;
	SpellCreatedObstacle restored;
	saved.iser & restored;
	EXPECT_EQ(restored.getRenderTiles(), wall->getAffectedTiles());
	ObstacleChanges removal;
	restored.toInfo(removal, BattleChanges::EOperation::REMOVE);
	EXPECT_TRUE(removal.data["obstacle"]["renderAtEachHex"].Bool());
	EXPECT_EQ(removal.data["obstacle"]["customSize"].Vector().size(), 3u);

	endRound();
	ASSERT_EQ(battle()->obstacles.size(), 1u);
	EXPECT_EQ(battle()->obstacles.front()->getRenderTiles().size(), 3u);
}

INSTANTIATE_TEST_SUITE_P(EverySchoolRank, NewHorizonsFireWallFlamesTest, ::testing::Values(0, 1, 2, 3));

TEST_F(NewHorizonsFireWallRuntimeTest, AWallOfTheDefendingHeroShowsAFlameOnEveryHex)
{
	prepareFireWall();
	if(!defenderSideHero->hasSpellbook())
		giveArtifact(defenderSideHero, ArtifactID::SPELLBOOK, ArtifactPosition::SPELLBOOK);
	defenderSideHero->addSpellToSpellbook(SpellID::FIRE_WALL);
	setTestSpellPointTotal(defenderSideHero, 100);
	auto * unit = addStack(BattleSide::DEFENDER, creatureByName("core:pikeman"), BattleHex(100), 10);
	battle()->activeStack = unit->unitId();
	auto action = fireWallAction(BattleHex(72), BattleHex::LEFT);
	action.side = BattleSide::DEFENDER;
	ASSERT_TRUE(gameHandler->battles->makePlayerBattleAction(BattleID(0), PlayerColor(1), action));
	ASSERT_EQ(battle()->obstacles.size(), 1u);
	EXPECT_EQ(battle()->obstacles.front()->getAffectedTiles().size(), 3u);
	EXPECT_EQ(battle()->obstacles.front()->getRenderTiles(), battle()->obstacles.front()->getAffectedTiles());
}
