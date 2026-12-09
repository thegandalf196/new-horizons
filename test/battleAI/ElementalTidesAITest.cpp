/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "../server/battles/BattleTestFixture.h"
#include "../../AI/BattleAI/AttackPossibility.h"
#include "../../AI/BattleAI/HypotheticBattle.h"
#include "../../AI/BattleAI/StackWithBonuses.h"
#include "../../lib/CStack.h"
#include "../../lib/battle/CPlayerBattleCallback.h"
#include "../../lib/battle/NewHorizonsElementalAttunement.h"
#include "../../lib/battle/NewHorizonsElementalTides.h"
#include "../../lib/bonuses/BonusList.h"
#include "../../lib/callback/CBattleCallback.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/modding/CModHandler.h"
#include "../../lib/networkPacks/PacksForClientBattle.h"
#include "../../server/CGameHandler.h"

namespace
{
class TidesAIEnvironment final : public Environment
{
	std::shared_ptr<CGameState> state;
public:
	explicit TidesAIEnvironment(std::shared_ptr<CGameState> value) : state(std::move(value)) {}
	const Services * services() const override { return LIBRARY; }
	const BattleCb * battle(const BattleID & id) const override { return state->getBattle(id); }
	const GameCb * game() const override { return state.get(); }
};

class TidesAICallback final : public CBattleCallback
{
public:
	TidesAICallback() : CBattleCallback(PlayerColor(0), nullptr) {}
	void battleMakeSpellAction(const BattleID &, const BattleAction &) override {}
};

class ElementalTidesAITest : public BattleTestFixture
{
protected:
	std::shared_ptr<TidesAIEnvironment> environment;
	std::shared_ptr<TidesAICallback> callback;
	CStack * water = nullptr;
	CStack * target = nullptr;

	void SetUp() override
	{
		BattleTestFixture::SetUp();
		if(!vstd::contains(LIBRARY->modh->getActiveMods(), GameConstants::NEW_HORIZONS_MOD_SCOPE))
			GTEST_SKIP() << "Requires the New Horizons content module";
	}
	void mapLoaded(CMap * loaded) override
	{
		BattleTestFixture::mapLoaded(loaded);
		loaded->overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS, JsonNode(JsonPath::builtin("config/newHorizonsHeroes")));
		loaded->overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS_PERKS,
			JsonNode(JsonPath::builtin("config/newHorizonsPerks")));
	}
	/// Expert Tides, a Water Elemental beside an enemy, played into the Water tide (round 3).
	void prepareWaterTide()
	{
		startGame();
		attackerSideHero->setHeroType(HeroTypeID(HeroTypeID::decode("core:brissa")));
		attackerSideHero->setSecSkillLevel(SecondarySkill(SecondarySkill::decode(newHorizonsElementalAttunement::SKILL_ID)),
			3, ChangeValueMode::ABSOLUTE);
		startBattle();
		water = addStack(BattleSide::ATTACKER, creatureByName("core:waterElemental"), BattleHex(80), 10);
		target = addStack(BattleSide::DEFENDER, creatureByName("core:pikeman"), BattleHex(81), 100);
		blockRetaliation(target);
		BattleUnitsChanged remove;
		remove.battleID = BattleID(0);
		for(const auto * unit : battle()->battleGetAllUnits(false))
			if(unit != water && unit != target)
				remove.changedStacks.emplace_back(unit->unitId(), UnitChanges::EOperation::REMOVE);
		gameHandler->sendAndApply(remove);
		ASSERT_NO_FATAL_FAILURE(beginCombat());
		while(battle()->getRound() < 3)
			ASSERT_NO_FATAL_FAILURE(endRound());
		ASSERT_TRUE(water->alive() && target->alive());
		callback = std::make_shared<TidesAICallback>();
		callback->onBattleStarted(battle());
		environment = std::make_shared<TidesAIEnvironment>(gameState());
	}
};
}

TEST_F(ElementalTidesAITest, SimulationSeesTheRoundsTideBonuses)
{
	ASSERT_NO_FATAL_FAILURE(prepareWaterTide());
	auto simulation = std::make_shared<HypotheticBattle>(environment.get(), callback->getBattle(BattleID(0)));
	const auto * simWater = simulation->battleGetUnitByID(water->unitId());
	ASSERT_NE(simWater, nullptr);
	EXPECT_EQ(simWater->getDefense(false), water->getDefense(false));
	int tideDefense = 0;
	if(const auto bonuses = simWater->getBonuses(CSelector(newHorizonsElementalTides::isTideBonus)))
		for(const auto & bonus : *bonuses)
			if(bonus->type == BonusType::PRIMARY_SKILL && bonus->subtype == BonusSubtypeID(PrimarySkill::DEFENSE))
				tideDefense += static_cast<int>(bonus->val);
	EXPECT_EQ(tideDefense, 7);
	EXPECT_EQ(newHorizonsElementalTides::ridingStrength(*simWater, newHorizonsElementalTides::Tide::WATER), 100);
}

TEST_F(ElementalTidesAITest, AttackPreviewProjectsTheWaterTideSlowOnTheTarget)
{
	ASSERT_NO_FATAL_FAILURE(prepareWaterTide());
	auto simulation = std::make_shared<HypotheticBattle>(environment.get(), callback->getBattle(BattleID(0)));
	DamageCache cache;
	cache.buildDamageCache(simulation, BattleSide::ATTACKER);
	const auto * simWater = simulation->battleGetUnitByID(water->unitId());
	const auto * simTarget = simulation->battleGetUnitByID(target->unitId());
	const auto possibility = AttackPossibility::evaluate(BattleAttackInfo(simWater, simTarget, 0, false),
		water->getPosition(), cache, simulation);
	ASSERT_NE(possibility.effectPreview, nullptr);
	const auto projected = possibility.effectPreview->getForUpdate(target->unitId());
	const auto slowed = projected->getAllBonuses(CSelector(newHorizonsElementalTides::isTideDebuff));
	ASSERT_TRUE(slowed);
	int initiative = 0;
	int speed = 0;
	for(const auto & bonus : *slowed)
		(bonus->type == BonusType::STACKS_INITIATIVE ? initiative : speed) += static_cast<int>(bonus->val);
	EXPECT_EQ(initiative, -25); // Expert Water tide slow
	EXPECT_EQ(speed, -25);
	// The live battle is untouched by the forecast.
	EXPECT_FALSE(target->hasBonus(CSelector(newHorizonsElementalTides::isTideDebuff)));
}
