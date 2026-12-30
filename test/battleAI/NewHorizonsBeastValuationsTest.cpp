/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
// How the combat AI values Handling of Hazardous Beasts: chipping a Hydra with Immortal Flesh is
// worthless, flies prefer a fresh organic stack to infest, and unthreatened Wyverns Hold to lay.
#include "StdInc.h"
#include "../server/battles/CastleSpecialtyFixture.h"
#include "../../AI/HorizonsBattleAI/BeastValuations.h"
#include "../../lib/CStack.h"
#include "../../lib/battle/BattleAttackInfo.h"
#include "../../lib/battle/BeastAbility.h"
#include "../../lib/battle/NewHorizonsBeasts.h"
#include "../../lib/battle/resistance/DamageClassification.h"
#include "../../lib/callback/AIFactory.h"
#include "../../lib/callback/CBattleCallback.h"
#include "../../lib/callback/CBattleGameInterface.h"
#include "../../lib/networkPacks/SetStackEffect.h"
#include "../../server/battles/BattleProcessor.h"

namespace newHorizonsBeastValuationsTest
{

namespace
{
const std::string BEASTS = "new-horizons:bulwarkOfTheMire";

class Capture final : public CBattleCallback
{
public:
	Capture() : CBattleCallback(PlayerColor(0), nullptr) {}
	std::optional<BattleAction> sent;
	void battleMakeUnitAction(const BattleID &, const BattleAction & action) override { sent = action; }
	void battleMakeSpellAction(const BattleID &, const BattleAction & action) override { sent = action; }
};

class NewHorizonsBeastValuationsTest : public CastleSpecialtyTest
{
protected:
	void arena(int rank)
	{
		ASSERT_NO_FATAL_FAILURE(specialist("core:wystan", 1, false));
		ASSERT_NO_FATAL_FAILURE(emptyField());
		attackerSideHero->setSecSkillLevel(SecondarySkill(SecondarySkill::decode(BEASTS)), rank, ChangeValueMode::ABSOLUTE);
	}

	std::optional<BattleAction> decide(const CStack * unit)
	{
		auto callback = std::make_shared<Capture>();
		callback->onBattleStarted(battle());
		auto controller = AIFactory::createBattleAI("HorizonsBattleAI");
		if(!controller)
			return std::nullopt;
		controller->initBattleInterface(nullptr, callback);
		BattleSetActiveStack activation;
		activation.battleID = BattleID(0);
		activation.stack = unit->unitId();
		activation.reason = BattleUnitTurnReason::TURN_QUEUE;
		gameHandler->sendAndApply(activation);
		// The hero may issue an order first; let the server apply it and ask the unit again.
		for(int attempt = 0; attempt < 3; ++attempt)
		{
			callback->sent.reset();
			controller->activeStack(BattleID(0), unit);
			if(!callback->sent || (callback->sent->actionType != EActionType::HERO_COMMAND
				&& callback->sent->actionType != EActionType::HERO_SPELL))
				break;
			gameHandler->battles->makePlayerBattleAction(BattleID(0), PlayerColor(0), *callback->sent);
		}
		return callback->sent;
	}
};
}

TEST_F(NewHorizonsBeastValuationsTest, OnlyTheCreaturesAHitKillsCountAgainstImmortalFlesh)
{
	ASSERT_NO_FATAL_FAILURE(arena(3));
	auto * hydras = place(BattleSide::ATTACKER, "core:hydra", BattleHex(3, 5), 10, 50);
	auto * ogres = place(BattleSide::DEFENDER, "core:ogre", BattleHex(10, 5), 10, 40);
	ASSERT_TRUE(hydras && ogres);
	ASSERT_TRUE(beastAbility::has(*hydras, beastAbility::Ability::IMMORTAL_FLESH));
	const int64_t full = hydras->getMaxHealth();
	const auto chip = horizonsCombat::lastingDamage(*hydras, {full - 1, full - 1});
	EXPECT_EQ(chip.min, 0) << "a chip heals back";
	const auto blow = horizonsCombat::lastingDamage(*hydras, {full * 2 + 10, full * 2 + 10});
	EXPECT_EQ(blow.max, full * 2) << "two die, the rest of the blow heals";
	const auto ordinary = horizonsCombat::lastingDamage(*ogres, {50, 50});
	EXPECT_EQ(ordinary.min, 50);
}

TEST_F(NewHorizonsBeastValuationsTest, FliesValueAFreshOrganicTargetAndNotAnInfestedOneOrTheUndead)
{
	ASSERT_NO_FATAL_FAILURE(arena(1));
	auto * flies = place(BattleSide::ATTACKER, "core:serpentFly", BattleHex(3, 5), 20, 100);
	auto * ogres = place(BattleSide::DEFENDER, "core:ogre", BattleHex(10, 3), 20, 40);
	auto * skeletons = place(BattleSide::DEFENDER, "core:skeleton", BattleHex(10, 7), 40, 40);
	ASSERT_TRUE(flies && ogres && skeletons);
	ASSERT_NO_FATAL_FAILURE(beginCombat());
	BattleAttackInfo fresh(flies, ogres, 0, false);
	const auto value = horizonsCombat::parasitismValue(fresh, 30);
	EXPECT_GT(value, 0);
	BattleAttackInfo undead(flies, skeletons, 0, false);
	EXPECT_EQ(horizonsCombat::parasitismValue(undead, 30), 0);

	const auto plan = hazardousBeasts::infestation(fresh, 30);
	SetStackEffect sent;
	sent.battleID = battle()->getBattle()->getBattleID();
	sent.toAdd.push_back({plan.target, plan.add});
	gameHandler->sendAndApply(sent);
	EXPECT_EQ(horizonsCombat::parasitismValue(fresh, 30), 0) << "already infested by these flies";
}

TEST_F(NewHorizonsBeastValuationsTest, UnthreatenedWyvernsHoldToLayEggsOnlyWhenTheyCan)
{
	ASSERT_NO_FATAL_FAILURE(arena(2));
	auto * wyverns = place(BattleSide::ATTACKER, "core:wyvern", BattleHex(1, 5), 20, 100);
	auto * far = place(BattleSide::DEFENDER, "core:pikeman", BattleHex(15, 9), 10, 10);
	ASSERT_TRUE(wyverns && far);
	ASSERT_NO_FATAL_FAILURE(beginCombat());
	EXPECT_GT(horizonsCombat::clutchValue(*wyverns), 0);
	const auto chosen = decide(wyverns);
	ASSERT_TRUE(chosen);
	EXPECT_EQ(chosen->actionType, EActionType::DEFEND) << "Holding lays the clutch";

	attackerSideHero->setSecSkillLevel(SecondarySkill(SecondarySkill::decode(BEASTS)), 1, ChangeValueMode::ABSOLUTE);
	EXPECT_EQ(horizonsCombat::clutchValue(*wyverns), 0) << "Oviposition needs Advanced";
}

TEST_F(NewHorizonsBeastValuationsTest, WoundedGnollsDevourTheCorpseThatRestoresTheMost)
{
	ASSERT_NO_FATAL_FAILURE(arena(1));
	auto * gnolls = place(BattleSide::ATTACKER, "core:gnoll", BattleHex(3, 5), 30, 100);
	auto * small = place(BattleSide::DEFENDER, "core:pikeman", BattleHex(4, 4), 2, 80);
	auto * large = place(BattleSide::DEFENDER, "core:pikeman", BattleHex(6, 5), 10, 70);
	auto * far = place(BattleSide::DEFENDER, "core:pikeman", BattleHex(15, 9), 10, 10);
	ASSERT_TRUE(gnolls && small && large && far);
	ASSERT_NO_FATAL_FAILURE(beginCombat());
	const auto wound = [this](CStack * victim, int creatures)
	{
		StacksInjured injury;
		injury.battleID = battle()->getBattle()->getBattleID();
		BattleStackAttacked hit;
		hit.attackerID = victim->unitId();
		hit.stackAttacked = victim->unitId();
		hit.damageAmount = static_cast<int64_t>(creatures) * victim->getMaxHealth();
		const battle::DamageContext context{battle::DamageClass::UNCLASSIFIED, battle::DamageOrigin::OTHER};
		CStack::prepareAttacked(hit, gameHandler->getRandomGenerator(), victim->acquireState(),
			battle::DamageKind::UNCLASSIFIED, false, false, battle::DamageProvenance::OTHER, nullptr, &context);
		injury.stacks.push_back(hit);
		gameHandler->sendAndApply(injury);
	};
	wound(small, 2);
	wound(large, 10);
	EXPECT_FALSE(horizonsCombat::devourChoice(*battle(), *gnolls).has_value()) << "nothing to regain yet";

	wound(gnolls, 10);
	EXPECT_GT(horizonsCombat::devourValue(*gnolls, *large), horizonsCombat::devourValue(*gnolls, *small));
	const auto chosen = decide(gnolls);
	ASSERT_TRUE(chosen);
	EXPECT_EQ(chosen->actionType, EActionType::WALK_AND_CAST);
	EXPECT_EQ(chosen->spell, SpellID(SpellID::decode(hazardousBeasts::DEVOUR_SPELL)));
	const auto target = chosen->getTarget(battle());
	ASSERT_EQ(target.size(), 2u);
	EXPECT_EQ(target.at(1).hexValue, large->getPosition()) << "the larger corpse restores more";
}
}
