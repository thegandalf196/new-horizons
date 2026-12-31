/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "HeroCommandFixture.h"

#include "../../../lib/CCreatureHandler.h"
#include "../../../lib/GameLibrary.h"
#include "../../../lib/bonuses/Bonus.h"
#include "../../../lib/bonuses/BonusParameters.h"
#include "../../../lib/bonuses/BonusSelector.h"
#include "../../../lib/constants/StringConstants.h"
#include "../../../lib/modding/CModHandler.h"
#include "../../../lib/spells/CSpell.h"
#include "../../../lib/spells/ISpellMechanics.h"

/// Creatures whose original spells left the current list cast the spells that replaced them.
class NewHorizonsCurrentCreatureSpellsTest : public HeroCommandFixture
{
protected:
	void SetUp() override
	{
		HeroCommandFixture::SetUp();
		if(!vstd::contains(LIBRARY->modh->getActiveMods(), GameConstants::NEW_HORIZONS_MOD_SCOPE))
			GTEST_SKIP() << "Requires the New Horizons content module";
	}

	static SpellID spell(const std::string & key) { return SpellID(SpellID::decode(key)); }

	void activate(const CStack * stack)
	{
		BattleSetActiveStack activation;
		activation.battleID = BattleID(0);
		activation.stack = stack->unitId();
		activation.reason = BattleUnitTurnReason::TURN_QUEUE;
		gameHandler->sendAndApply(activation);
	}

	bool act(const BattleAction & action)
	{
		const auto * active = battle()->battleActiveUnit();
		return active && gameHandler->battles->makePlayerBattleAction(BattleID(0), battle()->sideToPlayer(active->unitSide()), action);
	}

	static TConstBonusListPtr effects(const CStack & stack, SpellID source)
	{
		return stack.getBonuses(Selector::source(BonusSource::SPELL_EFFECT, BonusSourceID(source)));
	}

	std::set<uint32_t> living(BattleSide side)
	{
		std::set<uint32_t> result;
		for(const auto * unit : battle()->battleGetUnitsIf([side](const battle::Unit * unit) { return unit->alive() && unit->unitSide() == side; }))
			result.insert(unit->unitId());
		return result;
	}

	static void grant(CStack * stack, BonusType type, int value = 1)
	{
		stack->addNewBonus(std::make_shared<Bonus>(BonusDuration::ONE_BATTLE, type, BonusSource::OTHER, value, BonusSourceID()));
	}
};

TEST_F(NewHorizonsCurrentCreatureSpellsTest, DragonFlyHitsAddUpFrailty)
{
	startGame();
	startBattle();
	auto * flies = addStack(BattleSide::ATTACKER, creatureByName("core:fireDragonFly"), BattleHex(7, 5), 100);
	auto * enemy = addStack(BattleSide::DEFENDER, creatureByName("core:swordsman"), BattleHex(8, 5), 1000);
	ASSERT_TRUE(flies && enemy);
	grant(flies, BonusType::NO_MORALE);
	grant(flies, BonusType::BLOCKS_RETALIATION);
	beginCombat();
	const auto frailty = spell("new-horizons:frailty");
	for(const int total : {1000, 2000})
	{
		activate(flies);
		ASSERT_TRUE(act(BattleAction::makeMeleeAttack(flies, enemy->getPosition(), flies->getPosition())));
		const auto held = effects(*enemy, frailty);
		ASSERT_EQ(held->size(), 1u);
		ASSERT_TRUE(held->front()->parameters);
		EXPECT_EQ(held->front()->parameters->toNumber(), total) << "each hit takes a tenth of the base Defense";
	}
	EXPECT_TRUE(effects(*enemy, SpellID(SpellID::WEAKNESS))->empty());
}

TEST_F(NewHorizonsCurrentCreatureSpellsTest, EveryEnchanterSpellReachesTheWholeSide)
{
	startGame();
	startBattle();
	auto * enchanter = addStack(BattleSide::ATTACKER, creatureByName("core:enchanter"), BattleHex(2, 2), 10);
	auto * ally = addStack(BattleSide::ATTACKER, creatureByName("core:swordsman"), BattleHex(2, 5), 10);
	auto * enemy = addStack(BattleSide::DEFENDER, creatureByName("core:swordsman"), BattleHex(14, 5), 10);
	auto * otherEnemy = addStack(BattleSide::DEFENDER, creatureByName("core:crusader"), BattleHex(14, 8), 10);
	ASSERT_TRUE(enchanter && ally && enemy && otherEnemy);
	grant(enchanter, BonusType::CASTS, 200);
	beginCombat();

	const std::map<SpellID, BattleSide> expected{
		{spell("new-horizons:holyArmor"), BattleSide::ATTACKER}, {SpellID(SpellID::BLESS), BattleSide::ATTACKER},
		{spell("new-horizons:frailty"), BattleSide::DEFENDER}, {SpellID(SpellID::SLOW), BattleSide::DEFENDER}};
	std::set<SpellID> seen;
	size_t read = 0;
	for(int step = 0; step < 2000 && seen.size() < expected.size(); ++step)
	{
		for(; read < server.casts.size(); ++read)
		{
			const auto & cast = server.casts[read].announcement;
			const auto row = expected.find(cast.spellID);
			ASSERT_NE(row, expected.end()) << cast.spellID.toSpell()->getJsonKey();
			EXPECT_EQ(std::set<uint32_t>(cast.affectedCres.begin(), cast.affectedCres.end()), living(row->second))
				<< cast.spellID.toSpell()->getJsonKey();
			seen.insert(cast.spellID);
		}
		// Only the choice of the spell is under test, not the rounds between two casts.
		battle()->getSide(BattleSide::ATTACKER).enchanterCounter = 0;
		const auto * active = battle()->battleActiveUnit();
		ASSERT_NE(active, nullptr);
		ASSERT_TRUE(act(BattleAction::makeDefend(active)));
	}
	EXPECT_EQ(seen.size(), expected.size());
	EXPECT_FALSE(effects(*ally, spell("new-horizons:holyArmor"))->empty() && effects(*ally, SpellID(SpellID::BLESS))->empty());
	EXPECT_FALSE(effects(*otherEnemy, spell("new-horizons:frailty"))->empty()) << "Frailty lasts for the battle";
}

TEST_F(NewHorizonsCurrentCreatureSpellsTest, UpgradedElementalsCastHolyArmorOnAnAlly)
{
	startGame();
	startBattle();
	auto * enemy = addStack(BattleSide::DEFENDER, creatureByName("core:swordsman"), BattleHex(14, 5), 10);
	ASSERT_TRUE(enemy);
	std::vector<std::pair<CStack *, CStack *>> pairs;
	int row = 1;
	for(const auto * name : {"core:stormElemental", "core:iceElemental", "core:energyElemental", "core:magmaElemental"})
	{
		pairs.emplace_back(addStack(BattleSide::ATTACKER, creatureByName(name), BattleHex(3, row), 10),
			addStack(BattleSide::ATTACKER, creatureByName("core:swordsman"), BattleHex(5, row), 10));
		row += 2;
	}
	beginCombat();
	const auto holyArmor = spell("new-horizons:holyArmor");
	for(const auto & [elemental, ally] : pairs)
	{
		ASSERT_TRUE(elemental && ally);
		SCOPED_TRACE(elemental->creatureId().toCreature()->getJsonKey());
		activate(elemental);
		ASSERT_TRUE(act(BattleAction::makeCreatureSpellcast(elemental, {spells::Destination(ally)}, holyArmor)));
		const auto held = effects(*ally, holyArmor);
		ASSERT_EQ(held->size(), 1u);
		EXPECT_EQ(held->front()->type, BonusType::SPELL_DAMAGE_REDUCTION);
		EXPECT_GE(held->front()->val, 25);
		EXPECT_LE(held->front()->val, 40);
	}
}
