/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "../../battle/ResistanceTestRules.h"

#include "HeroCommandFixture.h"

#include "../../../AI/BattleAI/HypotheticBattle.h"
#include "../../../lib/IGameSettings.h"
#include "../../../lib/battle/ArcaneReprisal.h"
#include "../../../lib/battle/CPlayerBattleCallback.h"
#include "../../../lib/battle/DemonicGateArrival.h"
#include "../../../lib/battle/HeroCommand.h"
#include "../../../lib/battle/NewHorizonsCartEffects.h"
#include "../../../lib/battle/NewHorizonsCommandResources.h"
#include "../../../lib/battle/NewHorizonsMagicalAbilityDamage.h"
#include "../../../lib/battle/resistance/ResistanceCollect.h"
#include "../../../lib/battle/resistance/ResistanceMath.h"
#include "../../../lib/bonuses/Bonus.h"
#include "../../../lib/gameState/CGameState.h"
#include "../../../lib/mapping/CMap.h"
#include "../../../lib/modding/CModHandler.h"
#include "../../../lib/spells/IncomingMagicalDamage.h"
#include "../../../lib/spells/MagicHitForCast.h"

#include <vcmi/Environment.h>

// Magical damage that no spell delivers, through the function each producer
// calls: a judgment and a reprisal, a burn, a cart's ignition and the fire of a
// gate. Under the Resistance rules each meets the one Magic Resistance once,
// with Unbroken Ranks among its sources; nothing grounds it; the AI's copy of
// the battle gives the same number. Without the rules nothing changes.

namespace
{
class AbilitySeamEnvironment final : public Environment
{
	std::shared_ptr<CGameState> state;
public:
	explicit AbilitySeamEnvironment(std::shared_ptr<CGameState> state) : state(std::move(state)) {}
	const Services * services() const override { return LIBRARY; }
	const BattleCb * battle(const BattleID & id) const override { return state->getBattle(id); }
	const GameCb * game() const override { return state.get(); }
};

using AbilityProducer = std::function<int64_t(const CBattleInfoCallback &, const battle::Unit &)>;

std::vector<std::pair<const char *, AbilityProducer>> abilityProducers()
{
	return {
		{"judgment", [](const auto & battle, const auto & unit) { return newHorizonsMagicalAbilityDamage::adjustDamage(battle, unit, 1000); }},
		{"reprisal", [](const auto & battle, const auto & unit) { return arcaneInspiration::reprisalDamage(battle, unit, 1000); }},
		{"burn", [](const auto & battle, const auto & unit) { return newHorizonsMagicalAbilityDamage::adjustFireDamage(battle, unit, 1000); }},
		{"ignition", [](const auto & battle, const auto & unit) { return newHorizonsCartEffects::hellforgeDamage(battle, unit, 1000); }},
		{"temporary gate", [](const auto & battle, const auto & unit) { return newHorizonsDemonicGating::hellfireDamage(battle, unit, 1000, true); }},
		{"reserve gate", [](const auto & battle, const auto & unit) { return newHorizonsDemonicGating::hellfireDamage(battle, unit, 1000, false); }}
	};
}
}

class ResistanceAbilityDamageTest : public HeroCommandFixture
{
protected:
	CStack * target = nullptr;

	virtual bool optIn() const { return true; }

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
		if(!optIn())
			return;
		JsonNode magic(JsonPath::builtin("config/newHorizonsMagic"));
		resistanceRulesForTests::optIn(magic);
		magic.setOverrideFlag(true);
		loaded->overrideGameSetting(EGameSettings::MAGIC_NEW_HORIZONS, magic);
	}

	void arena()
	{
		startGame();
		const SecondarySkill command(SecondarySkill::decode("new-horizons:command"));
		int tier = 0;
		for(const auto * perk : {"new-horizons:command.aggressiveCommander", "new-horizons:command.crisisCommand"})
		{
			defenderSideHero->setSecSkillLevel(command, ++tier, ChangeValueMode::ABSOLUTE);
			ASSERT_NO_THROW(defenderSideHero->applyPerkSelection({"new-horizons:command", perk})) << perk;
		}
		startBattle();
		BattleUnitsChanged remove;
		remove.battleID = BattleID(0);
		for(const auto * unit : battle()->battleGetAllUnits(false))
			remove.changedStacks.emplace_back(unit->unitId(), UnitChanges::EOperation::REMOVE);
		gameHandler->sendAndApply(remove);
		target = addStack(BattleSide::DEFENDER, creatureByName("core:pikeman"), BattleHex(11, 5), 1000);
		ASSERT_NE(addStack(BattleSide::ATTACKER, creatureByName("core:pikeman"), BattleHex(1, 1), 1000), nullptr);
		ASSERT_NE(target, nullptr);
		beginCombat();
	}

	void give(BonusType type, int32_t value, BonusSubtypeID subtype = BonusSubtypeID())
	{
		target->addNewBonus(std::make_shared<Bonus>(BonusDuration::ONE_BATTLE, type, BonusSource::OTHER, value, BonusSourceID(), subtype));
	}

	/// Magic Resistance 30 and an active Unbroken Ranks: 40 in all.
	void protect()
	{
		give(BonusType::RESISTANCE, 3000, resistance::subtypeFor(resistance::Kind::MAGIC));
		BattleSetActiveStack active;
		active.battleID = BattleID(0);
		active.stack = target->unitId();
		active.reason = BattleUnitTurnReason::TURN_QUEUE;
		gameHandler->sendAndApply(active);
		ASSERT_TRUE(gameHandler->battles->makePlayerBattleAction(BattleID(0), PlayerColor(1),
			BattleAction::makeHeroCommand(BattleSide::DEFENDER, HeroCommand::BRACE)));
		ASSERT_TRUE(newHorizonsCommand::unbrokenRanks(*battle(), target));
	}
};

class AbilityDamageWithoutResistanceRulesTest : public ResistanceAbilityDamageTest
{
protected:
	bool optIn() const override { return false; }
};

TEST_F(ResistanceAbilityDamageTest, EveryProducerMeetsMagicResistanceOnceAndNothingGroundsIt)
{
	ASSERT_NO_FATAL_FAILURE(arena());
	std::vector<int64_t> open;
	for(const auto & [name, producer] : abilityProducers())
	{
		open.push_back(producer(*battle(), *target));
		ASSERT_GT(open.back(), 0) << name;
	}
	ASSERT_NO_FATAL_FAILURE(protect());
	EXPECT_EQ(resistance::magicResistanceForAbility(*battle(), *target), std::optional<int32_t>(4000));
	give(BonusType::SPELL_GROUNDING, 5);
	size_t index = 0;
	for(const auto & [name, producer] : abilityProducers())
		EXPECT_EQ(producer(*battle(), *target), resistance::applyToDamage(open[index++], 4000)) << name;
}

TEST_F(ResistanceAbilityDamageTest, AnOlderProtectionIsASourceOfMagicResistanceAndNotASecondReduction)
{
	ASSERT_NO_FATAL_FAILURE(arena());
	give(BonusType::RESISTANCE, 3000, resistance::subtypeFor(resistance::Kind::MAGIC));
	give(BonusType::SPELL_DAMAGE_REDUCTION, 10, BonusSubtypeID(SpellSchool::ANY));
	const auto shown = resistance::shownMagicResistance(*battle(), *target);
	ASSERT_EQ(shown, std::optional<int32_t>(4000));
	for(const auto & [name, producer] : abilityProducers())
		EXPECT_EQ(producer(*battle(), *target), 600) << name;
}

TEST_F(ResistanceAbilityDamageTest, TheCopyOfTheAIGivesTheNumberTheBattleDeals)
{
	ASSERT_NO_FATAL_FAILURE(arena());
	ASSERT_NO_FATAL_FAILURE(protect());
	const auto callback = std::make_shared<CPlayerBattleCallback>(battle(), PlayerColor(0));
	AbilitySeamEnvironment environment(gameState());
	const HypotheticBattle predicted(&environment, callback);
	const auto * projected = predicted.battleGetUnitByID(target->unitId());
	ASSERT_NE(projected, nullptr);
	for(const auto & [name, producer] : abilityProducers())
	{
		EXPECT_EQ(producer(predicted, *projected), producer(*battle(), *target)) << name;
		EXPECT_EQ(producer(predicted, *projected), 600) << name;
	}
}

TEST_F(ResistanceAbilityDamageTest, FireImmunityStillStopsFireAndOnlyFire)
{
	ASSERT_NO_FATAL_FAILURE(arena());
	give(BonusType::SPELL_SCHOOL_IMMUNITY, 1, BonusSubtypeID(SpellSchool::FIRE));
	EXPECT_EQ(newHorizonsMagicalAbilityDamage::adjustFireDamage(*battle(), *target, 1000), 0);
	EXPECT_EQ(newHorizonsDemonicGating::hellfireDamage(*battle(), *target, 1000, true), 0);
	EXPECT_EQ(newHorizonsMagicalAbilityDamage::adjustDamage(*battle(), *target, 1000), 1000);
}

TEST_F(AbilityDamageWithoutResistanceRulesTest, NothingAsksForMagicResistanceAndAResistanceBonusChangesNothing)
{
	ASSERT_NO_FATAL_FAILURE(arena());
	EXPECT_FALSE(resistance::magicResistanceForAbility(*battle(), *target));
	std::vector<int64_t> before;
	for(const auto & [name, producer] : abilityProducers())
		before.push_back(producer(*battle(), *target));
	give(BonusType::RESISTANCE, 3000, resistance::subtypeFor(resistance::Kind::MAGIC));
	size_t index = 0;
	for(const auto & [name, producer] : abilityProducers())
		EXPECT_EQ(producer(*battle(), *target), before[index++]) << name;
	EXPECT_EQ(newHorizonsDemonicGating::hellfireDamage(*battle(), *target, 1000, false),
		spells::adjustUnmitigatedMagicalDamage(*target, 1000));
}
