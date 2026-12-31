/*
 * CreatureCasterStrengthTest.cpp, part of VCMI engine
 * License: GNU General Public License v2.0 or later; see license.txt.
 */
#include "StdInc.h"
#include "BattleTestFixture.h"
#include "../../../lib/GameLibrary.h"
#include "../../../lib/GameSettings.h"
#include "../../../lib/mapping/CMap.h"
#include "../../../lib/modding/CModHandler.h"
#include "../../../lib/spells/CSpell.h"
#include "../../../server/CGameHandler.h"
#include "../../../server/battles/BattleProcessor.h"

/// The attribute scale of heroes does not touch creatures: ten Faerie Dragons have a spell power of 50,
/// which is the strength of a hero with 25 Spell Power.
class CreatureCasterStrengthTest : public BattleTestFixture
{
protected:
	static constexpr int DRAGONS = 10;
	static constexpr int TARGETS = 100000;

	void SetUp() override
	{
		BattleTestFixture::SetUp();
		if(!vstd::contains(LIBRARY->modh->getActiveMods(), GameConstants::NEW_HORIZONS_MOD_SCOPE))
			GTEST_SKIP() << "Requires the New Horizons module";
	}

	void mapLoaded(CMap * map) override
	{
		BattleTestFixture::mapLoaded(map);
		JsonNode rules(JsonPath::builtin("config/newHorizonsMagic"));
		rules.setOverrideFlag(true);
		map->overrideGameSetting(EGameSettings::MAGIC_NEW_HORIZONS, rules);
	}

	/// Creatures of one health point that one cast of the spell destroys.
	int64_t damageOf(SpellID spell)
	{
		startGame();
		startBattle();
		BattleUnitsChanged remove;
		remove.battleID = BattleID(0);
		for(const auto * unit : battle()->battleGetAllUnits(false))
			remove.changedStacks.emplace_back(unit->unitId(), UnitChanges::EOperation::REMOVE);
		gameHandler->sendAndApply(remove);
		auto * caster = addStack(BattleSide::ATTACKER, creatureByName("core:fairieDragon"), BattleHex(4, 5), DRAGONS);
		const auto * target = addStack(BattleSide::DEFENDER, creatureByName("core:peasant"), BattleHex(11, 5), TARGETS);
		caster->addNewBonus(std::make_shared<Bonus>(BonusDuration::ONE_BATTLE, BonusType::STACKS_INITIATIVE_BASE,
			BonusSource::OTHER, 1000, BonusSourceID(), BonusSubtypeID(), BonusValueType::BASE_NUMBER));
		beginCombat();
		EXPECT_EQ(caster->getEffectPower(spell.toSpell()), 5 * DRAGONS);
		EXPECT_EQ(caster->getEffectPowerDivisor(spell.toSpell()), 1);
		battle::Target destination;
		destination.emplace_back(target);
		const auto action = BattleAction::makeCreatureSpellcast(caster, destination, spell);
		EXPECT_TRUE(gameHandler->battles->makePlayerBattleAction(BattleID(0), PlayerColor(0), action));
		return TARGETS - target->getAvailableHealth();
	}
};

/// Magic Arrow has a rule of its own that reads a creature's spell power as a rating.
TEST_F(CreatureCasterStrengthTest, MagicArrow)
{
	EXPECT_EQ(damageOf(SpellID::MAGIC_ARROW), 20 + 50);
}

TEST_F(CreatureCasterStrengthTest, LightningBolt)
{
	EXPECT_EQ(damageOf(SpellID::LIGHTNING_BOLT), 20 + 15 * 50);
}

TEST_F(CreatureCasterStrengthTest, MeteorShower)
{
	EXPECT_EQ(damageOf(SpellID::METEOR_SHOWER), 110 + 15 * 50);
}

TEST_F(CreatureCasterStrengthTest, TheHeroNumbersOfAnUnevenSpellRoundByLessThanATenth)
{
	EXPECT_EQ(damageOf(SpellID::FIREBALL), 25 + 15 * 50 / 2); // 425 before the small attributes
}
