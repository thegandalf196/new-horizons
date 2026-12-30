/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "ReworkedArtifactFixture.h"
#include "../../OriginalDataRequirement.h"

#include "../../../AI/HorizonsBattleAI/EnchantedAttackChoice.h"
#include "../../../AI/HorizonsBattleAI/HeroActions.h"
#include "../../../lib/GameLibrary.h"
#include "../../../lib/GameSettings.h"
#include "../../../lib/battle/CPlayerBattleCallback.h"
#include "../../../lib/battle/EnchantedAttack.h"
#include "../../../lib/battle/engagement/Engagement.h"
#include "../../../lib/entities/hero/CHeroClassHandler.h"
#include "../../../lib/entities/hero/ChampionClasses.h"
#include "../../../lib/entities/hero/NewHorizonsHeroRules.h"
#include "../../../lib/serializer/CMemorySerializer.h"

/// Champion classes whose passive is something that happens or that the player does, not a changed number.
class ChampionClassAction : public ReworkedArtifactFixture
{
protected:
	static constexpr auto SIDE = BattleSide::ATTACKER;

	static void SetUpTestSuite() { VCMI_TEST_REQUIRE_ORIGINAL_DATA(); }

	static JsonNode heroRules() { return JsonNode(JsonPath::builtin("config/newHorizonsHeroes")); }

	void mapLoaded(CMap * loaded) override
	{
		ReworkedArtifactFixture::mapLoaded(loaded);
		loaded->overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS, heroRules());
	}

	/// The attacking hero is of the base class; an empty id leaves it without a champion class.
	void startAs(const char * heroClass, const char * champion)
	{
		startGame();
		attackerSideHero->replaceCapturedPrimaryGrowthRules(newHorizonsHeroes::resolveHeroRules(heroRules(),
			HeroClassID(HeroClassID::decode(heroClass))));
		attackerSideHero->restoreChampionClass(champion);
		ASSERT_EQ(attackerSideHero->getChampionClass() != nullptr, champion[0] != 0);
		giveArtifact(attackerSideHero, ArtifactID::SPELLBOOK, ArtifactPosition::SPELLBOOK);
		attackerSideHero->addSpellToSpellbook(SpellID::BLESS);
		setTestSpellPointTotal(attackerSideHero, 100);
		startBattle();
	}

	HeroActionAllowanceState::Counts left() const { return battle()->battleHeroActionAllowanceCounts(SIDE); }

	bool request(const BattleAction & action)
	{
		return gameHandler->battles->makePlayerBattleAction(BattleID(0), PlayerColor(0), action);
	}
};

class MarshalOrders : public ChampionClassAction
{
protected:
	const CStack * first = nullptr;
	const CStack * second = nullptr;

	void prepareMarshal(const char * champion = "new-horizons:marshal")
	{
		ASSERT_NO_FATAL_FAILURE(startAs("core:knight", champion));
		first = own("core:swordsman");
		second = own("core:swordsman", 1);
		enemy("core:swordsman");
		beginCombat();
		ASSERT_EQ(battle()->battleGetOwner(battle()->battleActiveUnit()), PlayerColor(0));
	}
};

TEST_F(MarshalOrders, OneOrderEachRoundLeavesTheHeroAction)
{
	ASSERT_NO_FATAL_FAILURE(prepareMarshal());
	ASSERT_TRUE(issue(HeroCommand::FEINT, first));
	EXPECT_EQ(left().heroActions, 1u);
	EXPECT_EQ(left().orderActions, 0u);
	const auto loaded = CMemorySerializer::deepCopy(*battle(), gameState().get());
	EXPECT_EQ(loaded->getHeroActionAllowances(SIDE), battle()->getHeroActionAllowances(SIDE));
	auto bless = heroAction(0);
	bless.spell = SpellID::BLESS;
	ASSERT_TRUE(request(bless)) << "a spell in the same round";
	EXPECT_EQ(left().heroActions, 0u);
	EXPECT_FALSE(battle()->battleCanBeginHeroCommand(SIDE, HeroCommand::STAND_READY));
	EXPECT_FALSE(issue(HeroCommand::STAND_READY, second));
	advanceRound();
	EXPECT_EQ(left().heroActions, 1u);
	EXPECT_EQ(left().orderActions, 1u) << "an unused or used free Order does not add up";
}

TEST_F(MarshalOrders, TheHeroActionPaysForASecondOrder)
{
	ASSERT_NO_FATAL_FAILURE(prepareMarshal());
	ASSERT_TRUE(issue(HeroCommand::FEINT, first));
	ASSERT_TRUE(issue(HeroCommand::STAND_READY, second));
	EXPECT_EQ(left().heroActions, 0u);
	EXPECT_FALSE(request(focusFire()));
}

TEST_F(MarshalOrders, AStanceUsesTheHeroActionAndNeverTheFreeOrder)
{
	ASSERT_NO_FATAL_FAILURE(prepareMarshal());
	ASSERT_TRUE(issue(HeroCommand::PRESS_THE_ATTACK));
	EXPECT_EQ(left().heroActions, 0u);
	EXPECT_EQ(left().orderActions, 1u);
	EXPECT_FALSE(battle()->battleCanUseHeroCommand(SIDE, HeroCommand::HOLD_THE_LINE));
	EXPECT_FALSE(issue(HeroCommand::HOLD_THE_LINE));
	EXPECT_TRUE(battle()->battleCanBeginHeroCommand(SIDE, HeroCommand::FEINT));
	EXPECT_TRUE(issue(HeroCommand::FEINT, first));
}

TEST_F(MarshalOrders, OtherKnightsHaveNoFreeOrder)
{
	ASSERT_NO_FATAL_FAILURE(prepareMarshal("new-horizons:paladin"));
	ASSERT_TRUE(issue(HeroCommand::FEINT, first));
	EXPECT_EQ(left().heroActions, 0u);
	EXPECT_FALSE(issue(HeroCommand::STAND_READY, second));
}

TEST_F(MarshalOrders, TheComputerGivesTheFreeOrderFirst)
{
	ASSERT_NO_FATAL_FAILURE(prepareMarshal());
	const CPlayerBattleCallback view(battle(), PlayerColor(0));
	const auto * actor = battle()->battleGetStackByID(battle()->battleActiveUnit()->unitId());
	const auto choice = horizonsCombat::heroAction(view, *actor, BattleAction::makeDefend(actor), true, 0.5);
	ASSERT_TRUE(choice) << "any gain is enough for an Order that costs nothing";
	EXPECT_EQ(choice->actionType, EActionType::HERO_COMMAND);
	EXPECT_FALSE(heroCommands::isStance(choice->command));
	EXPECT_TRUE(horizonsCombat::isFreeOrder(view, *choice));
	ASSERT_TRUE(request(*choice));
	const auto next = horizonsCombat::heroAction(view, *actor, BattleAction::makeDefend(actor), true, 0);
	EXPECT_TRUE(!next || !horizonsCombat::isFreeOrder(view, *next)) << "there is only one";
	EXPECT_EQ(left().heroActions, 1u);
}

class GrovekeeperRoots : public ChampionClassAction
{
protected:
	const CStack * slow = nullptr;
	const CStack * fast = nullptr;
	const CStack * flier = nullptr;

	void prepareGrovekeeper(const char * champion = "new-horizons:grovekeeper")
	{
		ASSERT_NO_FATAL_FAILURE(startAs("core:druid", champion));
		own("core:swordsman");
		slow = enemy("core:pikeman");
		fast = enemy("core:cavalier", 1);
		flier = enemy("core:angel", 2);
		ASSERT_GT(fast->getMovementRange(0), slow->getMovementRange(0));
	}

	/// The enemy stacks that Entangle holds now.
	std::vector<uint32_t> held() const
	{
		std::vector<uint32_t> result;
		for(const auto * unit : battle()->battleGetAllUnits(false))
			if(unit->hasBonus(Selector::type()(BonusType::BIND_EFFECT).And(Selector::sourceTypeSel(BonusSource::SPELL_EFFECT))))
				result.push_back(unit->unitId());
		return result;
	}

	using Ids = std::vector<uint32_t>;
};

TEST_F(GrovekeeperRoots, EachRoundTheFastestWalkingEnemyIsHeldForThatRound)
{
	ASSERT_NO_FATAL_FAILURE(prepareGrovekeeper());
	const auto mana = attackerSideHero->getManaAvailable();
	beginCombat();
	EXPECT_EQ(held(), Ids{fast->unitId()}) << "not the flier";
	EXPECT_EQ(fast->getMovementRange(0), 0u);
	EXPECT_EQ(attackerSideHero->getManaAvailable(), mana);
	EXPECT_EQ(left().heroActions, 1u);
	EXPECT_EQ(battle()->battleCastSpells(SIDE), 0);
	EXPECT_NE(battle()->getWisdomCombatState(SIDE).lastCastRound, battle()->getRound()) << "no spell of the hero's own action";
	const auto round = battle()->getRound();
	endRound();
	ASSERT_EQ(battle()->getRound(), round + 1);
	EXPECT_EQ(held(), Ids{fast->unitId()}) << "again in the next round";
	attackerSideHero->restoreChampionClass("");
	battle()->nodeHasChanged();
	endRound();
	EXPECT_TRUE(held().empty()) << "each time for one round";
}

TEST_F(GrovekeeperRoots, AnImmuneStackIsLeftOutAndTheStrongerOfEqualsIsTaken)
{
	ASSERT_NO_FATAL_FAILURE(prepareGrovekeeper());
	battle()->getStack(fast->unitId())->addNewBonus(std::make_shared<Bonus>(BonusDuration::ONE_BATTLE, BonusType::SPELL_IMMUNITY,
		BonusSource::OTHER, 1, BonusSourceID(), BonusSubtypeID(SpellID(SpellID::decode("new-horizons:entangle")))));
	auto * stronger = enemy("core:halberdier", 3);
	battle()->getStack(slow->unitId())->addNewBonus(std::make_shared<Bonus>(BonusDuration::ONE_BATTLE, BonusType::STACKS_SPEED,
		BonusSource::OTHER, static_cast<int>(stronger->getMovementRange(0)) - static_cast<int>(slow->getMovementRange(0)), BonusSourceID()));
	battle()->nodeHasChanged();
	ASSERT_EQ(slow->getMovementRange(0), stronger->getMovementRange(0));
	beginCombat();
	EXPECT_EQ(held(), Ids{stronger->unitId()});
}

TEST_F(GrovekeeperRoots, OtherDruidsHoldNobody)
{
	ASSERT_NO_FATAL_FAILURE(prepareGrovekeeper("new-horizons:archdruid"));
	beginCombat();
	EXPECT_TRUE(held().empty());
}

class SwordmageAttacks : public ChampionClassAction
{
protected:
	static constexpr int FIELD_HEX = 5 * GameConstants::BFIELD_WIDTH + 7;

	CStack * attacker = nullptr;
	CStack * target = nullptr;

	/// Every blow deals its most, so that damage can be compared to the point.
	static void withoutChance(CStack * stack)
	{
		stack->addNewBonus(std::make_shared<Bonus>(BonusDuration::ONE_BATTLE, BonusType::ALWAYS_MAXIMUM_DAMAGE, BonusSource::OTHER, 0, BonusSourceID()));
		stack->addNewBonus(std::make_shared<Bonus>(BonusDuration::ONE_BATTLE, BonusType::NO_LUCK, BonusSource::OTHER, 1, BonusSourceID()));
		stack->addNewBonus(std::make_shared<Bonus>(BonusDuration::ONE_BATTLE, BonusType::NO_MORALE, BonusSource::OTHER, 1, BonusSourceID()));
	}

	void prepareSwordmage(const char * creature = "core:swordsman", int distance = 1, const char * champion = "new-horizons:swordmage")
	{
		ASSERT_NO_FATAL_FAILURE(startAs("core:alchemist", champion));
		attacker = fieldStack(SIDE, creatureByName(creature), BattleHex(FIELD_HEX));
		target = fieldStack(BattleSide::DEFENDER, creatureByName("core:stoneGolem"), BattleHex(FIELD_HEX + distance));
		withoutChance(attacker);
		withoutChance(target);
		battle()->nodeHasChanged();
		beginCombat();
		ASSERT_EQ(battle()->battleActiveUnit()->unitId(), attacker->unitId());
	}

	BattleAction strike(bool enchanted) const
	{
		auto action = BattleAction::makeMeleeAttack(attacker, target, attacker->getPosition());
		action.enchantedAttack = enchanted;
		return action;
	}

	int64_t blow(const CStack * from, const CStack * to, bool ranged, int enchantment, bool retaliation = false) const
	{
		BattleAttackInfo info(from, to, 0, ranged);
		info.enchantedDamagePercent = enchantment;
		info.retaliation = retaliation;
		return battle()->calculateDmgRange(info).damage.max;
	}

	static int64_t lost(const CStack * stack) { return stack->getTotalHealth() - stack->getAvailableHealth(); }
};

TEST_F(SwordmageAttacks, TheManaPriceIsHalfTheLevelRoundedUp)
{
	ASSERT_NO_FATAL_FAILURE(startAs("core:alchemist", "new-horizons:swordmage"));
	const std::vector<std::pair<const char *, int>> prices{{"core:pikeman", 1}, {"core:archer", 1}, {"core:griffin", 2},
		{"core:swordsman", 2}, {"core:monk", 3}, {"core:cavalier", 3}, {"core:angel", 4}};
	for(const auto & [creature, price] : prices)
		EXPECT_EQ(enchantedAttack::manaCost(*own(creature)), price) << creature;
}

TEST_F(SwordmageAttacks, AnEnchantedAttackDealsMoreForManaAndTheAnswerIsPlain)
{
	ASSERT_NO_FATAL_FAILURE(prepareSwordmage());
	ASSERT_EQ(enchantedAttack::damagePercent(*battle(), attacker), 20);
	const auto plain = blow(attacker, target, false, 0);
	const auto enchanted = blow(attacker, target, false, 20);
	ASSERT_GT(enchanted, plain);
	EXPECT_EQ(blow(attacker, target, false, 20, true), blow(attacker, target, false, 0, true)) << "never a retaliation";
	const CPlayerBattleCallback view(battle(), PlayerColor(0));
	BattleAttackInfo hovered(attacker, target, 0, false);
	hovered.enchantedDamagePercent = 20;
	const auto shown = battle::engagement::estimateMelee(view, hovered);
	ASSERT_TRUE(request(strike(true)));
	EXPECT_EQ(lost(target), enchanted);
	EXPECT_EQ(shown.dealt.damage.max, enchanted) << "the forecast the player sees";
	EXPECT_EQ(shown.taken.damage.max, lost(attacker));
	EXPECT_GT(lost(attacker), 0) << "the target answered";
	EXPECT_EQ(attackerSideHero->getManaAvailable(), 98);
}

TEST_F(SwordmageAttacks, ItAddsToOtherBonusesOfTheDamage)
{
	ASSERT_NO_FATAL_FAILURE(prepareSwordmage());
	const auto alone = blow(attacker, target, false, 20) - blow(attacker, target, false, 0);
	attacker->addNewBonus(std::make_shared<Bonus>(BonusDuration::ONE_BATTLE, BonusType::GENERAL_DAMAGE_PREMY, BonusSource::OTHER, 80, BonusSourceID()));
	battle()->nodeHasChanged();
	EXPECT_NEAR(blow(attacker, target, false, 20) - blow(attacker, target, false, 0), alone, 2);
}

TEST_F(SwordmageAttacks, APlainAttackCostsNothing)
{
	ASSERT_NO_FATAL_FAILURE(prepareSwordmage());
	const auto plain = blow(attacker, target, false, 0);
	ASSERT_TRUE(request(strike(false)));
	EXPECT_EQ(lost(target), plain);
	EXPECT_EQ(attackerSideHero->getManaAvailable(), 100);
}

TEST_F(SwordmageAttacks, EveryShotOfAVolleyIsEnchantedForOnePrice)
{
	ASSERT_NO_FATAL_FAILURE(prepareSwordmage("core:marksman", 4));
	const auto enchanted = blow(attacker, target, true, 20);
	ASSERT_GT(enchanted, blow(attacker, target, true, 0));
	auto shot = BattleAction::makeShotAttack(attacker, target);
	shot.enchantedAttack = true;
	ASSERT_TRUE(request(shot));
	EXPECT_EQ(lost(target), 2 * enchanted);
	EXPECT_EQ(attackerSideHero->getManaAvailable(), 99);
}

TEST_F(SwordmageAttacks, TooLittleManaIsRefusedAndNothingHappens)
{
	ASSERT_NO_FATAL_FAILURE(prepareSwordmage());
	setTestSpellPointTotal(attackerSideHero, 1);
	EXPECT_EQ(enchantedAttack::damagePercent(*battle(), attacker), 0);
	EXPECT_FALSE(request(strike(true)));
	EXPECT_EQ(lost(target), 0);
	EXPECT_EQ(attackerSideHero->getManaAvailable(), 1);
	EXPECT_TRUE(request(strike(false)));
}

TEST_F(SwordmageAttacks, OnlyAnAttackOfASwordmagesCreatureIsAccepted)
{
	ASSERT_NO_FATAL_FAILURE(prepareSwordmage("core:swordsman", 1, "new-horizons:artificer"));
	EXPECT_EQ(enchantedAttack::damagePercent(*battle(), attacker), 0);
	EXPECT_FALSE(request(strike(true)));
	EXPECT_EQ(lost(target), 0);
	attackerSideHero->restoreChampionClass("new-horizons:swordmage");
	battle()->nodeHasChanged();
	auto hold = BattleAction::makeDefend(attacker);
	hold.enchantedAttack = true;
	EXPECT_FALSE(request(hold)) << "not an attack";
	EXPECT_TRUE(request(strike(true)));
}

TEST_F(SwordmageAttacks, ItsCreaturesAnswerPlainly)
{
	ASSERT_NO_FATAL_FAILURE(startAs("core:alchemist", "new-horizons:swordmage"));
	attacker = fieldStack(SIDE, creatureByName("core:stoneGolem"), BattleHex(FIELD_HEX));
	target = fieldStack(BattleSide::DEFENDER, creatureByName("core:swordsman"), BattleHex(FIELD_HEX + 1));
	withoutChance(attacker);
	withoutChance(target);
	battle()->nodeHasChanged();
	beginCombat();
	if(battle()->battleActiveUnit()->unitId() == attacker->unitId())
	{
		ASSERT_TRUE(request(BattleAction::makeWait(attacker)));
	}
	ASSERT_EQ(battle()->battleActiveUnit()->unitId(), target->unitId());
	ASSERT_TRUE(gameHandler->battles->makePlayerBattleAction(BattleID(0), PlayerColor(1),
		BattleAction::makeMeleeAttack(target, attacker, target->getPosition())));
	EXPECT_EQ(lost(target), blow(attacker, target, false, 0, true));
	EXPECT_EQ(attackerSideHero->getManaAvailable(), 100);
}

TEST_F(SwordmageAttacks, TheComputerPaysOnlyForDamageThatIsWorthIt)
{
	ASSERT_NO_FATAL_FAILURE(prepareSwordmage());
	const CPlayerBattleCallback view(battle(), PlayerColor(0));
	EXPECT_TRUE(horizonsCombat::withEnchantment(view, *attacker, strike(false)).enchantedAttack);
	EXPECT_FALSE(horizonsCombat::withEnchantment(view, *attacker, BattleAction::makeDefend(attacker)).enchantedAttack);
	int64_t wound = target->getTotalHealth() - 1;
	target->damage(wound);
	EXPECT_FALSE(horizonsCombat::withEnchantment(view, *attacker, strike(false)).enchantedAttack) << "it dies without that";
	setTestSpellPointTotal(attackerSideHero, 1);
	EXPECT_FALSE(horizonsCombat::withEnchantment(view, *attacker, strike(false)).enchantedAttack);
}
