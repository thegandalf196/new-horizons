/*
 * NewHorizonsWarMachinesPerksTest.cpp, part of VCMI engine
 * License: GNU General Public License v2.0 or later; see license.txt
 */
#include "StdInc.h"
#include "../../PerkTestSetup.h"
#include "HeroCommandFixture.h"
#include "../../../lib/battle/NewHorizonsWarMachines.h"
#include "../../../lib/battle/PhysicalAffliction.h"
#include "../../../lib/bonuses/Bonus.h"
#include "../../../lib/bonuses/BonusParameters.h"
#include "../../../lib/gameState/CGameState.h"
#include "../../../lib/CPlayerState.h"
#include "../../../lib/GameLibrary.h"
#include "../../../lib/gameState/GameStatePackVisitor.h"
#include "../../../lib/mapObjects/CGTownInstance.h"
#include "../../../lib/serializer/CMemorySerializer.h"
#include "../../../lib/spells/effects/native/StructureCommon.h"
#include "../../../server/ServerSpellCastEnvironment.h"
#include "../../../lib/spells/ISpellMechanics.h"
#include "../../../lib/spells/CSpell.h"
#include "../../../lib/spells/effects/Effect.h"
#include "../../mock/mock_ServerCallback.h"
#include "../../mock/mock_vstd_RNG.h"
#ifdef ENABLE_BATTLE_AI
#include "../../../AI/BattleAI/BattleAI.h"
#include "../../../AI/BattleAI/StackWithBonuses.h"
#include "../../../lib/callback/CBattleCallback.h"
#include "../../../AI/BattleAI/HypotheticBattle.h"
#endif

namespace
{
constexpr auto SKILL = "new-horizons:warMachines";
constexpr auto PRECISION = "new-horizons:warMachines.precisionBombardment";
constexpr auto BREACH = "new-horizons:warMachines.breachmaker";
// Field Workshop moved to Quartermaster (quartermaster-skill-20261130.md, section 2).
constexpr auto SUPPLY_SKILL = "new-horizons:quartermaster";
constexpr auto WORKSHOP = "new-horizons:quartermaster.fieldWorkshop";
}

TEST(NewHorizonsBreachmakerGeometryTest, GateHasPhysicalNeighborsNotEnumNeighbors)
{
	const auto result = newHorizonsWarMachines::overflow(EWallPart::GATE, 1, 102, [](EWallPart part)
	{
		return part == EWallPart::BELOW_GATE ? 40 : part == EWallPart::OVER_GATE ? 30 : 1;
	});
	EXPECT_EQ(result.part, EWallPart::OVER_GATE);
	EXPECT_EQ(result.damage, 50);
}

TEST(NewHorizonsBreachmakerGeometryTest, TiesUseOuterOrderAndSkipDeadNeighbors)
{
	auto result = newHorizonsWarMachines::overflow(EWallPart::BOTTOM_WALL, 100, 103,
		[](EWallPart) { return 20; });
	EXPECT_EQ(result.part, EWallPart::BOTTOM_TOWER);
	EXPECT_EQ(result.damage, 1);
	result = newHorizonsWarMachines::overflow(EWallPart::BOTTOM_WALL, 100, 200, [](EWallPart part)
	{
		return part == EWallPart::BOTTOM_TOWER ? 0 : 20;
	});
	EXPECT_EQ(result.part, EWallPart::BELOW_GATE);
}

TEST(NewHorizonsBreachmakerGeometryTest, TowersKeepAndZeroExcessNeverCarry)
{
	for(const auto part : {EWallPart::KEEP, EWallPart::BOTTOM_TOWER, EWallPart::UPPER_TOWER})
		EXPECT_EQ(newHorizonsWarMachines::overflow(part, 1, 400, [](EWallPart) { return 1; }).damage, 0);
	for(const auto damage : {99, 100, 101})
		EXPECT_EQ(newHorizonsWarMachines::overflow(EWallPart::GATE, 100, damage,
			[](EWallPart) { return 1; }).damage, 0);
}

class NewHorizonsWarMachinesPerksTest : public HeroCommandFixture
{
protected:
	CStack * tent = nullptr;
	CStack * catapult = nullptr;

	void choose(CGHeroInstance * hero, const char * perk)
	{
		const auto rank = [hero](const std::string & id) { return hero->getPerkSkillRank(id); };
		for(uint64_t seed = 0; seed < perkTestSetup::seedLimit(hero->getPerkState(), 4096); ++seed)
		{
			const std::string skillId = std::string_view(perk).starts_with("new-horizons:quartermaster.") ? SUPPLY_SKILL : SKILL;
			const auto offer = perkTestSetup::forSkill(hero->getPerkState(), skillId, rank, seed, hero->getPerkOfferWeightContext());
			const auto choice = std::ranges::find_if(offer, [perk, &skillId](const auto & entry)
			{
				return entry.selection.skillId == skillId && entry.selection.perkId == perk;
			});
			if(choice == offer.end())
				continue;
			gameHandler->levelUpHero(hero, offer, std::distance(offer.begin(), choice), seed, false);
			ASSERT_TRUE(hero->hasActivePerk(skillId, perk));
			return;
		}
		FAIL() << "No ordinary active-registry offer for " << perk;
	}

	void acquire(CGHeroInstance * hero, bool workshop)
	{
		const SecondarySkill skill(SecondarySkill::decode(workshop ? SUPPLY_SKILL : SKILL));
		hero->setSecSkillLevel(skill, MasteryLevel::BASIC, ChangeValueMode::ABSOLUTE);
		ASSERT_NO_FATAL_FAILURE(choose(hero, workshop ? "new-horizons:quartermaster.surgeon" : PRECISION));
		hero->setSecSkillLevel(skill, MasteryLevel::ADVANCED, ChangeValueMode::ABSOLUTE);
		ASSERT_NO_FATAL_FAILURE(choose(hero, workshop ? WORKSHOP : BREACH));
		if(workshop)
		{
			hero->setSecSkillLevel(skill, MasteryLevel::EXPERT, ChangeValueMode::ABSOLUTE);
		}
	}

	void prepare(bool selected = true)
	{
		startGame(true);
		if(selected)
		{
			ASSERT_NO_FATAL_FAILURE(acquire(defenderSideHero, true));
			ASSERT_NO_FATAL_FAILURE(acquire(attackerSideHero, false));
		}
		else
		{
			const SecondarySkill skill(SecondarySkill::decode(SKILL));
			for(auto * hero : {attackerSideHero, defenderSideHero})
				hero->setSecSkillLevel(skill, MasteryLevel::EXPERT, ChangeValueMode::ABSOLUTE);
		}
		giveArtifact(defenderSideHero, ArtifactID::FIRST_AID_TENT, ArtifactPosition::MACH3);
		const auto towns = gameState()->getPlayerState(PlayerColor(1))->getTowns();
		ASSERT_EQ(towns.size(), 1u);
		for(const auto building : {BuildingID::FORT, BuildingID::CITADEL, BuildingID::CASTLE})
			if(!towns.front()->hasBuilt(building))
				ASSERT_TRUE(gameHandler->buildStructure(towns.front()->id, building, true));
		startBattle(towns.front());
		for(const auto & stack : battle()->stacks)
		{
			if(stack->isFirstAidTent() && stack->unitSide() == BattleSide::DEFENDER)
				tent = stack.get();
			if(stack->isCatapult())
				catapult = stack.get();
		}
		ASSERT_NE(tent, nullptr);
		ASSERT_NE(catapult, nullptr);
		ASSERT_GT(battle()->getWallStructuralHP(EWallPart::BOTTOM_WALL), 0);
		// Structure-only healing must survive automatic-turn admission.
		battle()->setWallStructuralHP(EWallPart::BOTTOM_WALL, 100);
		beginCombat();
	}

	void activate(const CStack * unit)
	{
		BattleSetActiveStack packet;
		packet.battleID = BattleID(0);
		packet.stack = unit->unitId();
		packet.reason = BattleUnitTurnReason::TURN_QUEUE;
		gameHandler->sendAndApply(packet);
	}

	bool repair(EWallPart part)
	{
		activate(tent);
		BattleAction action;
		action.actionType = EActionType::STACK_HEAL;
		action.stackNumber = tent->unitId();
		action.side = BattleSide::DEFENDER;
		action.aimToHex(battle()->wallPartToBattleHex(part));
		return gameHandler->battles->makePlayerBattleAction(BattleID(0), PlayerColor(1), action);
	}

	BattleStructureRepaired packet(EWallPart part)
	{
		BattleStructureRepaired result;
		result.battleID = BattleID(0);
		result.part = part;
		result.healerID = tent->unitId();
		result.expectedHP = battle()->getWallStructuralHP(part);
		result.replacementHP = result.expectedHP + 50;
		return result;
	}
};

// Field Workshop is retired (owner decision 2026-12-08): its identifier holds Salvage Crew,
// and the Tent repairs neither machines nor fortifications. The packet stays for old replays.
TEST_F(NewHorizonsWarMachinesPerksTest, RetiredWorkshopSlotRepairsNothing)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	EXPECT_EQ(battle()->battleGetFirstAidStructureRepairPreview(tent, EWallPart::BOTTOM_WALL).repairedHP(), 0);
	EXPECT_FALSE(battle()->battleCanRepairWarMachine(tent, catapult));
	repair(EWallPart::BOTTOM_WALL);
	EXPECT_EQ(battle()->getWallStructuralHP(EWallPart::BOTTOM_WALL), 100);
}

TEST_F(NewHorizonsWarMachinesPerksTest, PacketRoundTripAndOldWriterRejectBeforePrefix)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	auto changed = packet(EWallPart::BOTTOM_WALL);
	CMemorySerializer wire;
	wire.oser & changed;
	BattleStructureRepaired restored;
	wire.iser & restored;
	EXPECT_EQ(restored.part, changed.part);
	EXPECT_EQ(restored.expectedHP, changed.expectedHP);
	EXPECT_EQ(restored.replacementHP, changed.replacementHP);
	CMemorySerializer old;
	old.oser.version = static_cast<ESerializationVersion>(
		static_cast<int>(ESerializationVersion::NEW_HORIZONS_WAR_MACHINES_REPAIR) - 1);
	EXPECT_THROW(old.oser & changed, std::runtime_error);
	EXPECT_TRUE(old.extractBuffer().empty());
	CMemorySerializer malformed;
	changed.expectedHP = 0;
	EXPECT_THROW(malformed.oser & changed, std::runtime_error);
	EXPECT_TRUE(malformed.extractBuffer().empty());
}

TEST_F(NewHorizonsWarMachinesPerksTest, BreachCarryUsesFinalDamageOnlyOnceAndRemovesTower)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	battle()->setWallStructuralHP(EWallPart::BOTTOM_WALL, 1);
	battle()->setWallStructuralHP(EWallPart::BOTTOM_TOWER, 1);
	battle()->setWallStructuralHP(EWallPart::BELOW_GATE, 200);
	const auto * tower = battle()->battleGetUnitByPos(battle()->getTowerShooterHex(EWallPart::BOTTOM_TOWER), false);
	ASSERT_NE(tower, nullptr);
	const auto towerID = tower->unitId();
	const auto raw = battle()->battleGetCatapultStructuralDamage(catapult, 1);
	const auto preview = battle()->battleGetBreachmakerPreview(catapult, EWallPart::BOTTOM_WALL, raw);
	ASSERT_EQ(preview.part, EWallPart::BOTTOM_TOWER);
	EXPECT_EQ(preview.damage, (raw - 1) / 2);
	const nativeEvents::Context context{*gameHandler->spellcastEnvironment(), *battle(), nullptr, nullptr, {}, {}};
	spells::effects::native::structure::catapultAttack(context, catapult, EWallPart::BOTTOM_WALL, 1);
	EXPECT_EQ(battle()->getWallStructuralHP(EWallPart::BOTTOM_WALL), 0);
	EXPECT_EQ(battle()->getWallStructuralHP(EWallPart::BOTTOM_TOWER), 0);
	EXPECT_EQ(battle()->getWallStructuralHP(EWallPart::BELOW_GATE), 200);
	const auto * removedTower = battle()->battleGetUnitByID(towerID);
	ASSERT_NE(removedTower, nullptr);
	EXPECT_TRUE(removedTower->isGhost());
	EXPECT_FALSE(removedTower->alive());
	EXPECT_EQ(battle()->battleGetUnitByPos(battle()->getTowerShooterHex(EWallPart::BOTTOM_TOWER), false), nullptr);
}

TEST_F(NewHorizonsWarMachinesPerksTest, PrecisionActualActionNeverRedirectsOrRetargets)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	// Remove Breachmaker's eligible excess by aiming at a tower; no overflow
	// is permitted from a tower, even if the same hero has both perks.
	const auto part = EWallPart::KEEP;
	battle()->setWallStructuralHP(part, 1);
	std::map<EWallPart, int32_t> before;
	for(int i = 0; i < static_cast<int>(EWallPart::PARTS_COUNT); ++i)
		before[static_cast<EWallPart>(i)] = battle()->getWallStructuralHP(static_cast<EWallPart>(i));
	activate(catapult);
	BattleAction action;
	action.side = BattleSide::ATTACKER;
	action.stackNumber = catapult->unitId();
	action.actionType = EActionType::CATAPULT;
	action.aimToHex(battle()->wallPartToBattleHex(part));
	ASSERT_TRUE(gameHandler->battles->makePlayerBattleAction(BattleID(0), PlayerColor(0), action));
	for(const auto & [other, hp] : before)
		if(other != part)
			EXPECT_EQ(battle()->getWallStructuralHP(other), hp);
}

TEST_F(NewHorizonsWarMachinesPerksTest, RegisteredPrecisionMissKeepsAccuracyAndQualityDrawsWithoutDamage)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	const auto part = EWallPart::KEEP;
	std::map<EWallPart, int32_t> before;
	for(int i = 0; i < static_cast<int>(EWallPart::PARTS_COUNT); ++i)
		before[static_cast<EWallPart>(i)] = battle()->getWallStructuralHP(static_cast<EWallPart>(i));
	const SpellID spellID(SpellID::decode("core:catapultShot"));
	ASSERT_NE(spellID, SpellID::NONE);
	spells::BattleCast cast(battle(), catapult, spells::Mode::SPELL_LIKE_ATTACK, spellID.toSpell());
	cast.setSpellLevel(MasteryLevel::ADVANCED); // Registered two-shot script profile.
	const auto mechanics = spellID.toSpell()->battleMechanics(&cast);
	::testing::StrictMock<ServerCallbackMock> authority;
	::testing::StrictMock<vstd::RNGMock> rng;
	EXPECT_CALL(authority, getRNG()).Times(4).WillRepeatedly(::testing::Return(&rng));
	EXPECT_CALL(rng, nextInt(0, 99)).Times(4).WillRepeatedly(::testing::Return(99));
	EXPECT_CALL(authority, apply(::testing::Matcher<CatapultAttack &>(::testing::_))).Times(2)
		.WillRepeatedly(::testing::Invoke([&](CatapultAttack & attack)
		{
			EXPECT_EQ(attack.attackedPart, part);
			EXPECT_EQ(attack.damageDealt, 0);
			EXPECT_EQ(attack.structuralDamage, 0);
			gameHandler->sendAndApply(attack);
		}));
	int effects = 0;
	mechanics->forEachEffect([&](const spells::effects::Effect & effect)
	{
		++effects;
		effect.apply(&authority, mechanics.get(), {battle::Destination(battle()->wallPartToBattleHex(part))});
		return true;
	});
	ASSERT_EQ(effects, 1);
	for(const auto & [other, hp] : before)
		EXPECT_EQ(battle()->getWallStructuralHP(other), hp);
}

TEST_F(NewHorizonsWarMachinesPerksTest, RegisteredPrecisionDestroyedTargetStopsBeforeLaterDraws)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	const auto part = EWallPart::KEEP;
	battle()->setWallStructuralHP(part, 1);
	std::map<EWallPart, int32_t> before;
	for(int i = 0; i < static_cast<int>(EWallPart::PARTS_COUNT); ++i)
		before[static_cast<EWallPart>(i)] = battle()->getWallStructuralHP(static_cast<EWallPart>(i));
	const SpellID spellID(SpellID::decode("core:catapultShot"));
	ASSERT_NE(spellID, SpellID::NONE);
	spells::BattleCast cast(battle(), catapult, spells::Mode::SPELL_LIKE_ATTACK, spellID.toSpell());
	cast.setSpellLevel(MasteryLevel::ADVANCED);
	const auto mechanics = spellID.toSpell()->battleMechanics(&cast);
	::testing::StrictMock<ServerCallbackMock> authority;
	::testing::StrictMock<vstd::RNGMock> rng;
	EXPECT_CALL(authority, getRNG()).Times(2).WillRepeatedly(::testing::Return(&rng));
	{
		::testing::InSequence sequence;
		EXPECT_CALL(rng, nextInt(0, 99)).WillOnce(::testing::Return(0)); // Accuracy succeeds.
		EXPECT_CALL(rng, nextInt(0, 99)).WillOnce(::testing::Return(99)); // Ordinary critical quality.
	}
	EXPECT_CALL(authority, apply(::testing::Matcher<CatapultAttack &>(::testing::_))).Times(1)
		.WillOnce(::testing::Invoke([&](CatapultAttack & attack)
		{
			EXPECT_EQ(attack.attackedPart, part);
			EXPECT_GT(attack.structuralDamage, 1);
			gameHandler->sendAndApply(attack);
		}));
	int effects = 0;
	mechanics->forEachEffect([&](const spells::effects::Effect & effect)
	{
		++effects;
		effect.apply(&authority, mechanics.get(), {battle::Destination(battle()->wallPartToBattleHex(part))});
		return true;
	});
	ASSERT_EQ(effects, 1);
	EXPECT_EQ(battle()->getWallStructuralHP(part), 0);
	for(const auto & [other, hp] : before)
		if(other != part)
			EXPECT_EQ(battle()->getWallStructuralHP(other), hp);
}

#ifdef ENABLE_BATTLE_AI
namespace
{
class WorkshopEnvironment : public Environment
{
	std::shared_ptr<CGameState> state;
public:
	explicit WorkshopEnvironment(std::shared_ptr<CGameState> value) : state(std::move(value)) {}
	const Services * services() const override { return LIBRARY; }
	const BattleCb * battle(const BattleID & id) const override { return state->getBattle(id); }
	const GameCb * game() const override { return state.get(); }
};
}

#endif
