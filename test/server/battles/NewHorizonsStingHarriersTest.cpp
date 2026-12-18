/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "HeroCommandFixture.h"
#include "../../../server/battles/BattleActionProcessor.h"
#include "../../../server/battles/BattleProcessor.h"
#include <utility>
#include "BattleStartSnapshotFixture.h"
#include "../../../lib/GameLibrary.h"
#include "../../../lib/gameState/CGameState.h"
#include "../../../lib/battle/SideInBattle.h"
#include "../../../lib/battle/BattleAction.h"
#include "../../../lib/battle/BattleLayout.h"
#include "../../../lib/battle/BattleAttackInfo.h"
#include "../../../lib/battle/CPlayerBattleCallback.h"
#include "../../../lib/battle/NewHorizonsBulwark.h"
#include "../../../lib/battle/NewHorizonsGnollHarriers.h"
#include "../../../lib/battle/NewHorizonsToxicSting.h"
#include "../../../lib/battle/NewHorizonsDungeonCreatureSpecialties.h"
#include "../../../lib/entities/hero/NewHorizonsOrdinaryCreatureSpecialties.h"
#include "../../../server/battles/BattleToxicSting.h"
#include "../../../lib/networkPacks/SetStackEffect.h"
#include "../../../server/battles/BattleVoluntaryMovementHistory.h"
namespace
{
namespace sting = newHorizonsToxicSting;
namespace harriers = newHorizonsGnollHarriers;
class StingHarriersServer : public RecordingGameServer
{
	struct PoisonUpdate
	{
		BattleID battle;
		uint32_t target;
		int64_t base;
		int32_t source;
	};
	std::vector<PoisonUpdate> pendingPoisonUpdates;
public:
	uint32_t actorId = 0;
	int poisonApplications = 0;
	int poisonSource = -1;
	uint32_t poisonTarget = 0;
	int poisonStateSnapshots = 0;
	int64_t poisonBase = 0;
	int counterMultiplier = 0;
	std::vector<std::string> ordered;
	void applyPack(CPackForClient & pack) override
	{
		const auto precedingPoisonUpdates = std::exchange(pendingPoisonUpdates, {});
		if(const auto * cast = dynamic_cast<const BattleSpellCast *>(&pack))
			ordered.push_back(cast->spellID == SpellID::PARALYZE ? "paralysis" : "spell");
		if(const auto * changes = dynamic_cast<const BattleUnitsChanged *>(&pack))
			for(const auto & change : changes->changedStacks)
				if(change.operation == UnitChanges::EOperation::UPDATE && change.data.isStruct() && change.data["state"].isStruct()
					&& change.data["state"].Struct().contains("physicalPoisonActivationsRemaining")
					&& change.data["state"]["physicalPoisonActivationsRemaining"].Integer() == 3)
				{
					++poisonStateSnapshots;
					pendingPoisonUpdates.push_back({changes->battleID, change.id,
						change.data["state"]["physicalPoisonBaseDamage"].Integer(),
						static_cast<int32_t>(change.data["state"]["physicalPoisonSourceStackId"].Integer())});
				}
		if(const auto * message = dynamic_cast<const BattleLogMessage *>(&pack))
			for(const auto & line : message->lines)
				if(line.toString(LIBRARY->staticTexts()).starts_with("Toxic Sting poisons "))
				{
					++poisonApplications; ordered.push_back("poison");
					EXPECT_EQ(precedingPoisonUpdates.size(), 1u) << "Toxic Sting requires its immediately preceding native UPDATE";
					if(precedingPoisonUpdates.size() != 1) continue;
					const auto & receipt = precedingPoisonUpdates.front();
					EXPECT_EQ(receipt.battle, message->battleID); EXPECT_GT(receipt.base, 0); EXPECT_GE(receipt.source, 0);
					const auto * combat = gameState->getBattle(message->battleID);
					const auto * target = combat ? combat->battleGetStackByID(receipt.target, false) : nullptr;
					EXPECT_NE(target, nullptr);
					if(!target) continue;
					EXPECT_EQ(target->physicalPoisonActivationsRemaining, 3);
					EXPECT_EQ(target->physicalPoisonBaseDamage, receipt.base);
					EXPECT_EQ(target->physicalPoisonSourceStackId, receipt.source);
					poisonBase = receipt.base; poisonSource = receipt.source; poisonTarget = receipt.target;
				}
		if(const auto * attack = dynamic_cast<const BattleAttack *>(&pack); attack && attack->counter() && attack->stackAttacking == actorId)
		{
			const auto * combat = gameState->getBattle(attack->battleID);
			const auto * actor = combat->battleGetUnitByID(actorId);
			const auto * victim = attack->bsa.empty() ? nullptr : combat->battleGetUnitByID(attack->bsa.front().stackAttacked);
			BattleAttackInfo info(actor, victim, 0, false); info.retaliation = true;
			counterMultiplier = newHorizonsHeroes::ordinaryCreatureDamageMultiplier(*combat, info);
		}
		RecordingGameServer::applyPack(pack);
	}
};
class NewHorizonsStingHarriersTest : public HeroCommandFixture
{
protected:
	CStack * actor = nullptr;
	CStack * victim = nullptr;
	StingHarriersServer observed;
	int captureMode = 0;
	bool currentToxicSting = false;
	int chance = 100; // Deterministic native witness; the experimental profile is20, tested separately.
	void TearDown() override
	{
		gameHandler.reset(); observed.gameState.reset(); HeroCommandFixture::TearDown();
	}
	void mapLoaded(CMap * map) override
	{
		useRevisedOrders = true; HeroCommandFixture::mapLoaded(map);
		JsonNode rules(JsonPath::builtin("config/newHorizonsHeroes"));
		// These retained controls exercise the pre-Dungeon captured coefficient.
		if(!currentToxicSting) rules["revisedSpecialties"].Struct().erase("toxicSting");
		auto & policy = rules["additionalSpecialties"]["ordinaryCreatureSpecialties"];
		policy["toxicStingChancePercent"].Integer() = captureMode == 2 ? 0 : chance;
		policy["gnollHarriersDamagePercent"].Integer() = captureMode == 2 ? 0 : 20;
		if(captureMode == 1)
			for(const char * key : {"toxicStingChancePercent", "gnollHarriersDamagePercent"}) policy.Struct().erase(key);
		rules.setOverrideFlag(true); map->overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS, rules);
	}
	void prepare(bool drakon = false, bool upgraded = false, bool victimFirst = false,
		std::vector<std::byte> * beforeBattle = nullptr)
	{
		TinyH3M::TinyH3MBuilder builder(EMapFormat::SOD);
		builder.size(36, false).playerActive(PlayerColor(0)).playerActive(PlayerColor(1))
			.hero({5, 5, 0}, HeroTypeID(HeroTypeID::decode(drakon ? "core:drakon" : "core:synca")), PlayerColor(0)).heroExperience(0)
			.heroGarrison({{creatureByName(drakon ? (upgraded ? "core:gnollMarauder" : "core:gnoll")
				: (upgraded ? "core:scorpicore" : "core:manticore")), 100}})
			.hero({7, 7, 0}, HeroTypeID(HeroTypeID::decode("core:orrin")), PlayerColor(1)).heroExperience(0)
			.heroGarrison({{creatureByName("core:pikeman"), 200}});
		startWithMap(std::move(builder)); server.gameState = gameState(); observed.gameState = gameState();
		gameHandler = std::make_shared<CGameHandler>(observed, gameState());
		attackerSideHero = findHeroByOwner(PlayerColor(0)); defenderSideHero = findHeroByOwner(PlayerColor(1));
		if(!drakon)
			ASSERT_EQ(newHorizonsDungeonCreatures::toxicStingChance(attackerSideHero), currentToxicSting ? 20 : -1);
		if(beforeBattle)
			*beforeBattle = gameState()->saveToMemory();
		startBattle();
		for(const auto & unit : battle()->stacks)
			if(unit->unitSlot() == SlotID(0)) (unit->unitSide() == BattleSide::ATTACKER ? actor : victim) = unit.get();
		ASSERT_NE(actor, nullptr); ASSERT_NE(victim, nullptr); observed.actorId = actor->unitId();
		actor->setPosition(BattleHex(3, 5)); victim->setPosition(BattleHex(4, 5));
		for(auto * unit : {actor, victim})
		{
			for(const auto type : {BonusType::NO_MORALE, BonusType::NO_LUCK})
				unit->addNewBonus(std::make_shared<Bonus>(BonusDuration::ONE_BATTLE, type, BonusSource::OTHER, 1, BonusSourceID()));
			for(const auto bound : {BonusValueType::INDEPENDENT_MIN, BonusValueType::INDEPENDENT_MAX})
			{
				unit->addNewBonus(std::make_shared<Bonus>(BonusDuration::ONE_BATTLE, BonusType::STACKS_INITIATIVE_BASE,
					BonusSource::OTHER, (unit == victim) == victimFirst ? 1000 : 10, BonusSourceID(), BonusSubtypeID(), bound));
				for(const auto subtype : {BonusCustomSubtype::creatureDamageMin, BonusCustomSubtype::creatureDamageMax})
					unit->addNewBonus(std::make_shared<Bonus>(BonusDuration::ONE_BATTLE, BonusType::CREATURE_DAMAGE,
						BonusSource::OTHER, unit == actor ? 2 : 1, BonusSourceID(), subtype, bound));
			}
		}
	}
	void giveVictimGuardianPool(int32_t pool)
	{
		Bonus marker(BonusDuration::N_TURNS, BonusType::GUARDIAN_SPIRIT,
			BonusSource::SPELL_EFFECT, pool, BonusSourceID(SpellID(SpellID::HASTE)));
		marker.turnsRemain = 3;
		SetStackEffect effects; effects.battleID = BattleID(0);
		effects.toAdd.emplace_back(victim->unitId(), std::vector<Bonus>{marker});
		gameHandler->sendAndApply(effects);
	}
	void commitHistory(bool voluntary = true)
	{
		battleVoluntaryMovementHistory::record(*gameHandler, *battle(), *victim, voluntary, BattleHex(5, 5), victim->getPosition(),
			BattleHex::getDistance(BattleHex(5, 5), victim->getPosition()));
	}
};
}
TEST_F(NewHorizonsStingHarriersTest, SyncaUsesCapturedTwentyPercentAndOrdinaryRetaliationWithExistingPoisonMath)
{
	chance = 20; prepare(); BattleAttackInfo hit(actor, victim, 0, false); hit.retaliation = true;
	const auto plan = sting::prepare(*battle(), hit, 19); ASSERT_TRUE(plan);
	EXPECT_EQ(plan->chancePercent, 20); EXPECT_EQ(plan->baseDamage, 4);
	auto state = victim->acquireState(); ASSERT_TRUE(sting::apply(*plan, *state));
	EXPECT_EQ(newHorizonsBulwark::physicalPoisonTickDamage(state.get()), 4);
	newHorizonsBulwark::advancePhysicalPoison(state.get());
	EXPECT_EQ(newHorizonsBulwark::physicalPoisonTickDamage(state.get()), 6);
	EXPECT_TRUE(sting::apply(*plan, *state)); EXPECT_EQ(state->physicalPoisonActivationsRemaining, 3);
	auto weaker = *plan; weaker.baseDamage = 3;
	EXPECT_FALSE(sting::apply(weaker, *state)); EXPECT_EQ(state->physicalPoisonBaseDamage, 4);
	newHorizonsBulwark::advancePhysicalPoison(state.get()); newHorizonsBulwark::advancePhysicalPoison(state.get());
	EXPECT_EQ(newHorizonsBulwark::physicalPoisonTickDamage(state.get()), 8);
	newHorizonsBulwark::clearPhysicalPoison(state.get()); EXPECT_EQ(state->physicalPoisonActivationsRemaining, 0);
}
TEST_F(NewHorizonsStingHarriersTest, SyncaRejectsNonlivingZeroBodyAndNonordinaryPrimaryFacts)
{
	prepare(); BattleAttackInfo hit(actor, victim, 0, false);
	EXPECT_FALSE(sting::prepare(*battle(), hit, 0));
	for(int exclusion = 0; exclusion < 6; ++exclusion)
	{
		auto invalid = hit;
		if(exclusion == 0) invalid.shooting = true;
		if(exclusion == 1) invalid.physicalDamage = false;
		if(exclusion == 2) invalid.secondaryAttack = true;
		if(exclusion == 3) invalid.bracePreemptive = true;
		if(exclusion == 4) invalid.preemptiveDamagePercent = 50;
		if(exclusion == 5) invalid.cleaveDamagePercent = 50;
		EXPECT_FALSE(sting::prepare(*battle(), invalid, 4));
	}
	for(const auto type : {BonusType::UNDEAD, BonusType::NON_LIVING, BonusType::MECHANICAL, BonusType::SIEGE_WEAPON})
	{
		victim->addNewBonus(std::make_shared<Bonus>(BonusDuration::ONE_BATTLE, type, BonusSource::OTHER, 1, BonusSourceID()));
		EXPECT_FALSE(sting::prepare(*battle(), hit, 4));
		victim->removeBonusesRecursive(Selector::type()(type));
	}
}
TEST_F(NewHorizonsStingHarriersTest, NativeScorpicoreParalysisPrecedesPoisonWithoutAnAdditionalCastOrAction)
{
	prepare(false, true);
	ASSERT_TRUE(actor->hasBonus(Selector::typeSubtype(BonusType::SPELL_AFTER_ATTACK, BonusSubtypeID(SpellID(SpellID::PARALYZE)))));
	actor->addNewBonus(std::make_shared<Bonus>(BonusDuration::ONE_BATTLE, BonusType::SPELL_AFTER_ATTACK,
		BonusSource::OTHER, 80, BonusSourceID(), BonusSubtypeID(SpellID(SpellID::PARALYZE))));
	beginCombat(); ASSERT_EQ(battle()->battleActiveUnit(), actor);
	const auto initialActions = observed.startedActions.size(); ASSERT_TRUE(attack(actor, victim->getPosition()));
	ASSERT_EQ(observed.poisonApplications, 1); EXPECT_EQ(observed.poisonSource, actor->unitId());
	ASSERT_FALSE(observed.attacks.empty());
	const auto primary = std::ranges::find(observed.attacks.front().bsa, victim->unitId(), &BattleStackAttacked::stackAttacked);
	ASSERT_NE(primary, observed.attacks.front().bsa.end());
	EXPECT_EQ(observed.poisonBase, std::max<int64_t>(1, primary->damageAmount / 4));
	ASSERT_EQ(observed.ordered.size(), 2u); EXPECT_EQ(observed.ordered[0], "paralysis"); EXPECT_EQ(observed.ordered[1], "poison");
	EXPECT_EQ(observed.startedActions.size(), initialActions + 1);
}
TEST_F(NewHorizonsStingHarriersTest, NativeShieldOnlyHitDoesNotApplyPoison)
{
	prepare(); giveVictimGuardianPool(100000);
	beginCombat(); ASSERT_EQ(battle()->battleActiveUnit(), actor);
	ASSERT_TRUE(victim->hasBonusOfType(BonusType::GUARDIAN_SPIRIT));
	ASSERT_EQ(victim->guardianSpiritHitPoints, 100000); ASSERT_EQ(victim->guardianSpiritRoundsRemaining, 3);
	const auto bodyBefore = victim->getHealth().getCreatureHealthAvailable();
	ASSERT_TRUE(attack(actor, victim->getPosition())); ASSERT_FALSE(observed.attacks.empty());
	const auto primary = std::ranges::find(observed.attacks.front().bsa, victim->unitId(), &BattleStackAttacked::stackAttacked);
	ASSERT_NE(primary, observed.attacks.front().bsa.end()); EXPECT_EQ(primary->damageAmount, 0);
	EXPECT_EQ(victim->getHealth().getCreatureHealthAvailable(), bodyBefore);
	EXPECT_EQ(observed.poisonApplications, 0); EXPECT_EQ(victim->physicalPoisonBaseDamage, 0);
}
TEST_F(NewHorizonsStingHarriersTest, NativePrimaryReceiptExcludesTemporaryHealthWithoutSubtractingGuardianTwice)
{
	prepare(); victim->editHealth()->addTemporaryHitPoints(9); giveVictimGuardianPool(13);
	beginCombat(); ASSERT_EQ(battle()->battleActiveUnit(), actor);
	ASSERT_EQ(victim->guardianSpiritHitPoints, 13); ASSERT_EQ(victim->guardianSpiritRoundsRemaining, 3);
	ASSERT_EQ(victim->getHealth().getTemporaryHitPoints(), 9);
	ASSERT_TRUE(attack(actor, victim->getPosition()));
	ASSERT_EQ(observed.poisonApplications, 1) << "Full Poison snapshots: " << observed.poisonStateSnapshots;
	EXPECT_EQ(observed.poisonTarget, victim->unitId()); EXPECT_EQ(observed.poisonSource, actor->unitId());
	ASSERT_FALSE(observed.attacks.empty());
	const auto primary = std::ranges::find(observed.attacks.front().bsa, victim->unitId(), &BattleStackAttacked::stackAttacked);
	ASSERT_NE(primary, observed.attacks.front().bsa.end()); ASSERT_GT(primary->damageAmount, 9);
	EXPECT_NE(primary->flags & BattleStackAttacked::GUARDIAN_SPIRIT_EXHAUSTED, 0u);
	EXPECT_EQ(victim->guardianSpiritHitPoints, 0); EXPECT_EQ(victim->getHealth().getTemporaryHitPoints(), 0);
	EXPECT_EQ(observed.poisonBase, std::max<int64_t>(1, (primary->damageAmount - 9) / 4));
}
TEST_F(NewHorizonsStingHarriersTest, PrehitBodyReceiptSubtractsTemporaryPoolRatherThanUsingNetPostRevivalHealth)
{
	prepare(); auto state = victim->acquireState();
	state->editHealth()->addTemporaryHitPoints(9); victim->load(state->save());
	ASSERT_EQ(victim->getHealth().getTemporaryHitPoints(), 9);
	BattleStackAttacked hit; hit.stackAttacked = victim->unitId(); hit.attackerID = actor->unitId(); hit.damageAmount = 13;
	const auto plan = battleToxicSting::prepare(*battle(), BattleAttackInfo(actor, victim, 0, false), {hit});
	ASSERT_TRUE(plan); EXPECT_EQ(plan->baseDamage, 1);
	hit.damageAmount = 9;
	EXPECT_FALSE(battleToxicSting::prepare(*battle(), BattleAttackInfo(actor, victim, 0, false), {hit}));
}
TEST_F(NewHorizonsStingHarriersTest, NativeWalkingCommitArmsHarriersBeforeOrdinaryRetaliation)
{
	prepare(true, true, true); victim->setPosition(BattleHex(6, 5)); beginCombat(); ASSERT_EQ(battle()->battleActiveUnit(), victim);
	ASSERT_TRUE(gameHandler->battles->makePlayerBattleAction(BattleID(0), PlayerColor(1),
		BattleAction::makeMeleeAttack(victim, actor, BattleHex(4, 5))));
	EXPECT_EQ(observed.counterMultiplier, 120);
	EXPECT_TRUE(victim->hasBonus(CSelector(harriers::isMovementHistory)));
}
TEST_F(NewHorizonsStingHarriersTest, NativeFlyingMoveRecordsTheSameHistoryWithoutRequiringAnAttack)
{
	prepare(true, false, true); victim->setPosition(BattleHex(6, 5));
	victim->addNewBonus(std::make_shared<Bonus>(BonusDuration::ONE_BATTLE, BonusType::FLYING, BonusSource::OTHER, 1, BonusSourceID()));
	beginCombat(); ASSERT_EQ(battle()->battleActiveUnit(), victim);
	ASSERT_TRUE(gameHandler->battles->makePlayerBattleAction(BattleID(0), PlayerColor(1), BattleAction::makeMove(victim, BattleHex(5, 5))));
	EXPECT_TRUE(victim->hasBonus(CSelector(harriers::isMovementHistory)));
	EXPECT_EQ(harriers::damagePercent(*battle(), BattleAttackInfo(actor, victim, 0, false)), 20);
}
TEST_F(NewHorizonsStingHarriersTest, NativeAutomaticMoveHasNoVoluntaryHistory)
{
	prepare(true, false, true); victim->setPosition(BattleHex(6, 5)); beginCombat(); ASSERT_EQ(battle()->battleActiveUnit(), victim);
	BattleActionProcessor automatic(gameHandler->battles.get(), gameHandler.get());
	ASSERT_TRUE(automatic.makeAutomaticBattleAction(*battle(), BattleAction::makeMove(victim, BattleHex(5, 5))));
	EXPECT_EQ(victim->getPosition(), BattleHex(5, 5));
	EXPECT_FALSE(victim->hasBonus(CSelector(harriers::isMovementHistory)));
}
TEST_F(NewHorizonsStingHarriersTest, NativeHeroTeleportDoesNotCreateMovementHistory)
{
	prepare(true, false, true); victim->setPosition(BattleHex(6, 5));
	giveArtifact(defenderSideHero, ArtifactID::SPELLBOOK, ArtifactPosition::SPELLBOOK);
	defenderSideHero->addSpellToSpellbook(SpellID::TELEPORT); setTestSpellPointTotal(defenderSideHero, 100);
	beginCombat(); ASSERT_EQ(battle()->battleActiveUnit(), victim);
	BattleAction teleport; teleport.actionType = EActionType::HERO_SPELL;
	teleport.side = BattleSide::DEFENDER; teleport.spell = SpellID::TELEPORT;
	teleport.aimToUnit(victim); teleport.aimToHex(BattleHex(5, 5));
	ASSERT_TRUE(gameHandler->battles->makePlayerBattleAction(BattleID(0), PlayerColor(1), teleport));
	EXPECT_EQ(victim->getPosition(), BattleHex(5, 5));
	EXPECT_FALSE(victim->hasBonus(CSelector(harriers::isMovementHistory)));
}
TEST_F(NewHorizonsStingHarriersTest, LatestBegunActivationHistorySurvivesRoundsAndContinuationsButNotDeferredWaitEntry)
{
	prepare(true); EXPECT_FALSE(victim->hasBonus(CSelector(harriers::isMovementHistory))); commitHistory();
	BattleNextRound next; next.battleID = BattleID(0); gameHandler->sendAndApply(next);
	EXPECT_TRUE(victim->hasBonus(CSelector(harriers::isMovementHistory)));
	for(const auto reason : {BattleUnitTurnReason::HERO_SPELLCAST, BattleUnitTurnReason::UNIT_SPELLCAST,
		BattleUnitTurnReason::ACTION_REJECTED, BattleUnitTurnReason::PURSUIT_CONTINUATION,
		BattleUnitTurnReason::RANGED_ATTACK_CONTINUATION, BattleUnitTurnReason::CRISIS_RESUME,
		BattleUnitTurnReason::HERO_COMMAND, BattleUnitTurnReason::MASTER_GATE_CONTINUATION,
		BattleUnitTurnReason::DREAD_CAVALRY_CONTINUATION})
	{
		EXPECT_FALSE(battle()->battleBeginsActivation(victim, reason)); battle()->nextTurn(victim->unitId(), reason);
		EXPECT_TRUE(victim->hasBonus(CSelector(harriers::isMovementHistory)));
	}
	victim->afterWait(); ASSERT_TRUE(victim->waited());
	// Pin the actual shared helper: deferred Wait returns via TURN_QUEUE and is genuine.
	ASSERT_TRUE(battle()->battleBeginsActivation(victim, BattleUnitTurnReason::TURN_QUEUE));
	battle()->nextTurn(victim->unitId(), BattleUnitTurnReason::TURN_QUEUE);
	EXPECT_FALSE(victim->hasBonus(CSelector(harriers::isMovementHistory)));
}
TEST_F(NewHorizonsStingHarriersTest, ForcedMovementDoesNotCreateOrEraseCommittedVoluntaryHistory)
{
	prepare(true); commitHistory(false); EXPECT_FALSE(victim->hasBonus(CSelector(harriers::isMovementHistory)));
	commitHistory(); ASSERT_TRUE(victim->hasBonus(CSelector(harriers::isMovementHistory)));
	commitHistory(false); EXPECT_TRUE(victim->hasBonus(CSelector(harriers::isMovementHistory)));

}
TEST_F(NewHorizonsStingHarriersTest, MoraleReducedExtraAndGenuineIncapacitatedActivationReplacePriorMovementHistory)
{
	prepare(true);
	victim->addNewBonus(std::make_shared<Bonus>(BonusDuration::ONE_BATTLE, BonusType::NOT_ACTIVE, BonusSource::OTHER, 1, BonusSourceID()));
	for(const auto reason : {BattleUnitTurnReason::MORALE, BattleUnitTurnReason::REDUCED_EXTRA_ACTIVATION,
		BattleUnitTurnReason::AUTOMATIC_ACTION})
	{
		commitHistory(); ASSERT_TRUE(victim->hasBonus(CSelector(harriers::isMovementHistory)));
		ASSERT_TRUE(battle()->battleBeginsActivation(victim, reason)); battle()->nextTurn(victim->unitId(), reason);
		EXPECT_FALSE(victim->hasBonus(CSelector(harriers::isMovementHistory)));
	}
}
TEST_F(NewHorizonsStingHarriersTest, HarriersRejectsReactionsSpellsAndCollateralButIncludesOrdinaryRetaliation)
{
	prepare(true); commitHistory(); BattleAttackInfo hit(actor, victim, 0, false); hit.retaliation = true;
	EXPECT_EQ(harriers::damagePercent(*battle(), hit), 20);
	for(int exclusion = 0; exclusion < 6; ++exclusion)
	{
		auto invalid = hit;
		if(exclusion == 0) invalid.shooting = true;
		if(exclusion == 1) invalid.physicalDamage = false;
		if(exclusion == 2) invalid.secondaryAttack = true;
		if(exclusion == 3) invalid.bracePreemptive = true;
		if(exclusion == 4) invalid.preemptiveDamagePercent = 50;
		if(exclusion == 5) invalid.cleaveDamagePercent = 50;
		EXPECT_EQ(harriers::damagePercent(*battle(), invalid), 0);
	}
}
TEST_F(NewHorizonsStingHarriersTest, MovementHistoryDescriptorRoundtripRetainsExactNeutralShape)
{
	std::vector<std::byte> beforeBattle;
	ASSERT_NO_FATAL_FAILURE(prepare(true, false, false, &beforeBattle));
	commitHistory();
	const auto before = victim->getUnstackedBonuses(CSelector(harriers::isMovementHistory))->toJsonNode();
	ASSERT_TRUE(victim->hasBonus(CSelector(harriers::isMovementHistory)));
	// Retain the live battle for CURRENT. The older descriptor needs the same
	// stacks and army references without later command, magic or Leadership captures.
	auto detached = battleStartFixture::snapshot(*battle(), gameState().get());
	BattleInfo historical(nullptr, battle()->getLayout());
	historical.cb = gameState().get();
	historical.battleID = battle()->battleID;
	historical.tile = battle()->tile;
	historical.terrainType = battle()->terrainType;
	historical.battlefieldType = battle()->battlefieldType;
	historical.replayAllowed = battle()->replayAllowed;
	historical.stacks = std::move(detached->stacks);
	for(const auto side : {BattleSide::ATTACKER, BattleSide::DEFENDER})
	{
		const auto & live = battle()->getSide(side);
		auto & legacy = historical.getSide(side);
		legacy.cb = gameState().get();
		legacy.color = live.color;
		legacy.heroID = live.heroID;
		legacy.armyObjectID = live.armyObjectID;
		ASSERT_TRUE(live.leadershipComposition.captured);
		ASSERT_FALSE(legacy.leadershipComposition.captured);
	}
	CMemorySerializer old;
	old.oser.version = ESerializationVersion::NEW_HORIZONS_ORDINARY_COMBAT_SPECIALTIES;
	try
	{
		battleStartFixture::writeDescriptors(historical, old);
		FAIL() << "Expected the historical movement marker to reject format 1151";
	}
	catch(const std::runtime_error & error)
	{
		EXPECT_STREQ(error.what(), "Unsupported extended ordinary specialty bonus format");
	}
	EXPECT_TRUE(old.extractBuffer().empty());
	for(const auto version : {ESerializationVersion::NEW_HORIZONS_EXTENDED_ORDINARY_SPECIALTIES,
		ESerializationVersion::CURRENT})
	{
		CMemorySerializer wire;
		wire.oser.version = version;
		auto & source = version == ESerializationVersion::CURRENT ? *battle() : historical;
		ASSERT_NO_THROW(battleStartFixture::writeDescriptors(source, wire));
		// Bind descriptors to a separate army graph. The reader checks Command
		// before decoding Magic, so the prior receiver must start without a
		// modern spell-metadata capture, matching its historical source.
		auto replica = std::make_shared<CGameState>();
		replica->preInit(LIBRARY);
		replica->loadFromMemory(beforeBattle);
		wire.iser.version = version;
		wire.iser.cb = replica.get();
		auto restored = std::make_unique<BattleInfo>(version == ESerializationVersion::CURRENT ? replica.get() : nullptr);
		restored->cb = replica.get();
		for(const auto side : {BattleSide::ATTACKER, BattleSide::DEFENDER})
			restored->getSide(side).cb = replica.get();
		if(version != ESerializationVersion::CURRENT)
			ASSERT_TRUE(restored->getMagicRules().isNull());
		ASSERT_NO_THROW(wire.iser & *restored);
		EXPECT_EQ(restored->getMagicRules(), source.getMagicRules());
		const auto * loaded = restored->getStack(victim->unitId(), false); ASSERT_NE(loaded, nullptr);
		BonusList decoded;
		loaded->getExportedBonusList().getBonuses(decoded, CSelector(harriers::isMovementHistory));
		EXPECT_EQ(decoded.toJsonNode(), before);
		ASSERT_NO_THROW(restored->localInit());
		EXPECT_EQ(attackerSideHero->battle, battle());
		EXPECT_EQ(defenderSideHero->battle, battle());
		EXPECT_EQ(loaded->getUnstackedBonuses(CSelector(harriers::isMovementHistory))->toJsonNode(), before);
	}
	auto malformed = *victim->getFirstBonus(CSelector(harriers::isMovementHistory)); malformed.val = 2;
	EXPECT_THROW(harriers::isMovementHistory(&malformed), std::runtime_error);
}
class HistoricalStingHarriersTest : public NewHorizonsStingHarriersTest, public ::testing::WithParamInterface<int> {};
TEST_P(HistoricalStingHarriersTest, CapturedAbsenceAndExplicitZeroProduceNeitherPoisonNorMovementHistory)
{
	captureMode = GetParam(); prepare(); beginCombat(); ASSERT_TRUE(attack(actor, victim->getPosition()));
	EXPECT_EQ(observed.poisonApplications, 0);
	EXPECT_FALSE(sting::prepare(*battle(), BattleAttackInfo(actor, victim, 0, false), 10));
	EXPECT_FALSE(harriers::movement(*battle(), *victim, true, BattleHex(5, 5), victim->getPosition()));
}
INSTANTIATE_TEST_SUITE_P(AbsentAndZero, HistoricalStingHarriersTest, ::testing::Values(1, 2));

TEST_F(NewHorizonsStingHarriersTest, NativeApplicationObserverCountsIdenticalProducerRefreshesButNotUnchangedSnapshots)
{
	prepare(); beginCombat();
	const auto plan = sting::prepare(*battle(), BattleAttackInfo(actor, victim, 0, false), 20);
	ASSERT_TRUE(plan); ASSERT_EQ(plan->chancePercent, 100);
	battleToxicSting::apply(*gameHandler, *gameHandler->battles, *battle(), plan);
	ASSERT_EQ(observed.poisonApplications, 1);
	const auto first = victim->save();
	BattleUnitsChanged snapshot; snapshot.battleID = BattleID(0);
	UnitChanges unchanged(victim->unitId(), UnitChanges::EOperation::UPDATE); unchanged.data = first;
	snapshot.changedStacks.push_back(std::move(unchanged)); gameHandler->sendAndApply(snapshot);
	EXPECT_EQ(observed.poisonApplications, 1); EXPECT_EQ(victim->save(), first);
	battleToxicSting::apply(*gameHandler, *gameHandler->battles, *battle(), plan);
	EXPECT_EQ(observed.poisonApplications, 2); EXPECT_EQ(victim->save(), first);
	EXPECT_EQ(observed.poisonTarget, victim->unitId()); EXPECT_EQ(observed.poisonSource, actor->unitId());
	EXPECT_EQ(observed.poisonBase, plan->baseDamage); EXPECT_EQ(victim->physicalPoisonActivationsRemaining, 3);
	ASSERT_EQ(observed.ordered.size(), 2u); EXPECT_EQ(observed.ordered[0], "poison"); EXPECT_EQ(observed.ordered[1], "poison");
}
