/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "../../battle/ResistanceTestRules.h"

#include "BattleTestFixture.h"

#include "../../../lib/IGameSettings.h"
#include "../../../lib/battle/BattleAttackInfo.h"
#include "../../../lib/battle/BattleInfo.h"
#include "../../../lib/bonuses/Bonus.h"
#include "../../../lib/bonuses/BonusTypeFormats.h"
#include "../../../lib/bonuses/OwnedBonusPayloads.h"
#include "../../../lib/mapping/CMap.h"
#include "../../../lib/serializer/CMemorySerializer.h"
#include "../../../lib/spells/CSpell.h"

// The MAGIC_SHOT and SPELL_GROUNDING bonus types of save format 1207: fixture
// creatures carry them from their JSON abilities, the current format keeps
// them and an older writer refuses them. No attack reads either type yet and
// CSpell::adjustRawDamage reads neither without a resolved hit record, so a
// bearer takes the same blows and the same raw adjustment with and without
// the Resistance rules. ResistanceSpellSeamTest covers Grounding at the seam.

class MagicShotGroundingBonusTest : public BattleTestFixture, public testing::WithParamInterface<bool>
{
protected:
	const CStack * shooter = nullptr;
	const CStack * grounded = nullptr;
	CStack * plainShooter = nullptr;
	CStack * plain = nullptr;

	void mapLoaded(CMap * loaded) override
	{
		BattleTestFixture::mapLoaded(loaded);
		if(!GetParam())
			return;
		JsonNode rules = LIBRARY->engineSettings()->getValue(EGameSettings::MAGIC_NEW_HORIZONS);
		resistanceRulesForTests::optIn(rules);
		loaded->overrideGameSetting(EGameSettings::MAGIC_NEW_HORIZONS, rules);
	}

	void SetUp() override
	{
		BattleTestFixture::SetUp();
		startGame();
		startBattle();
		shooter = addStack(BattleSide::ATTACKER, creatureByName("vcmi-test:testMagicShooter"), BattleHex(leftHex), 10);
		plainShooter = addStack(BattleSide::ATTACKER, creatureByName("core:archer"), BattleHex(leftHex + 2 * GameConstants::BFIELD_WIDTH), 10);
		grounded = addStack(BattleSide::DEFENDER, creatureByName("vcmi-test:testSpellGrounded"), BattleHex(rightHex), 10);
		plain = addStack(BattleSide::DEFENDER, creatureByName("core:pikeman"), BattleHex(rightHex + 2 * GameConstants::BFIELD_WIDTH), 10);
		ASSERT_NE(shooter, nullptr);
		ASSERT_NE(plainShooter, nullptr);
		ASSERT_NE(grounded, nullptr);
		ASSERT_NE(plain, nullptr);
	}

	static std::shared_ptr<Bonus> marker(BonusType type, int32_t value)
	{
		return std::make_shared<Bonus>(BonusDuration::ONE_BATTLE, type, BonusSource::OTHER, value, BonusSourceID());
	}

	DamageRange shot(const CStack * from, const CStack * to) const
	{
		return battle()->calculateDmgRange(BattleAttackInfo(from, to, 0, true)).damage;
	}

	int64_t spellDamage(SpellID spell, const CStack * target) const
	{
		return spell.toSpell()->adjustRawDamage(attackerSideHero, target, 1000);
	}
};

TEST_P(MagicShotGroundingBonusTest, JsonAbilitiesGrantBothTypes)
{
	EXPECT_TRUE(shooter->hasBonusOfType(BonusType::MAGIC_SHOT));
	EXPECT_FALSE(plainShooter->hasBonusOfType(BonusType::MAGIC_SHOT));
	EXPECT_EQ(grounded->valOfBonuses(BonusType::SPELL_GROUNDING), 2);
	EXPECT_EQ(plain->valOfBonuses(BonusType::SPELL_GROUNDING), 0);
}

TEST_P(MagicShotGroundingBonusTest, TheShotOfABearerIsMagicalAndTheBareDamageSeamReadsNoGrounding)
{
	const auto meleeBefore = battle()->calculateDmgRange(BattleAttackInfo(plainShooter, plain, 0, false)).damage;
	ASSERT_TRUE(BattleAttackInfo(plainShooter, plain, 0, true).physicalDamage);
	plainShooter->addNewBonus(marker(BonusType::MAGIC_SHOT, 0));
	ASSERT_TRUE(plainShooter->hasBonusOfType(BonusType::MAGIC_SHOT));
	// With or without the Resistance rules the shot is magical and the blow is not.
	EXPECT_FALSE(BattleAttackInfo(plainShooter, plain, 0, true).physicalDamage);
	EXPECT_TRUE(BattleAttackInfo(plainShooter, plain, 0, true).magicShot);
	EXPECT_TRUE(BattleAttackInfo(shooter, plain, 0, true).magicShot);
	EXPECT_TRUE(BattleAttackInfo(plainShooter, plain, 0, false).physicalDamage);
	EXPECT_EQ(battle()->calculateDmgRange(BattleAttackInfo(plainShooter, plain, 0, false)).damage.max, meleeBefore.max);

	for(const auto spell : {SpellID(SpellID::MAGIC_ARROW), SpellID(SpellID::LIGHTNING_BOLT), SpellID(SpellID::IMPLOSION)})
	{
		const auto before = spellDamage(spell, plain);
		EXPECT_EQ(spellDamage(spell, grounded), before) << spell.toSpell()->identifier;
		plain->addNewBonus(marker(BonusType::SPELL_GROUNDING, 5));
		EXPECT_EQ(spellDamage(spell, plain), before) << spell.toSpell()->identifier;
		plain->removeBonusesRecursive(Selector::type()(BonusType::SPELL_GROUNDING));
	}
}

TEST_P(MagicShotGroundingBonusTest, TheCurrentFormatKeepsThemAndOlderWritersRefuseThem)
{
	EXPECT_EQ(bonusTypeFormats::first(BonusType::MAGIC_SHOT), ESerializationVersion::NEW_HORIZONS_MAGIC_SHOT_AND_GROUNDING);
	EXPECT_EQ(bonusTypeFormats::first(BonusType::SPELL_GROUNDING), ESerializationVersion::NEW_HORIZONS_MAGIC_SHOT_AND_GROUNDING);
	EXPECT_EQ(bonusTypeFormats::first(BonusType::RESISTANCE), ESerializationVersion::NEW_HORIZONS_RESISTANCE);
	for(const auto type : {BonusType::MAGIC_SHOT, BonusType::SPELL_GROUNDING})
	{
		const auto bonus = marker(type, 3);
		EXPECT_NO_THROW(ownedBonusPayloads::copy({bonus}));
		for(const auto older : {ESerializationVersion::NEW_HORIZONS_RESISTANCE, ESerializationVersion::NEW_HORIZONS_REINFORCED_MACHINES})
		{
			CMemorySerializer old;
			old.oser.version = older;
			EXPECT_THROW(bonus->serialize(old.oser), std::runtime_error);
		}
		CMemorySerializer current;
		current.oser & *bonus;
		Bonus restored;
		current.iser & restored;
		EXPECT_EQ(restored.type, type);
		EXPECT_EQ(restored.val, 3);
	}
	// The older Resistance types are still written in the format that introduced them.
	CMemorySerializer resistanceFormat;
	resistanceFormat.oser.version = ESerializationVersion::NEW_HORIZONS_RESISTANCE;
	EXPECT_NO_THROW(marker(BonusType::RESISTANCE, 1000)->serialize(resistanceFormat.oser));
}

TEST_P(MagicShotGroundingBonusTest, ABattleSavedInProgressKeepsBothBonuses)
{
	plain->addNewBonus(marker(BonusType::SPELL_GROUNDING, 3));
	plainShooter->addNewBonus(marker(BonusType::MAGIC_SHOT, 0));
	CMemorySerializer stream;
	stream.oser & *battle();
	BattleInfo restored(gameState().get());
	stream.iser & restored;
	// The restored stacks are read by their own lists: the copy is not attached to a game.
	const auto carries = [&restored](const CStack * original, BonusType type, int32_t value)
	{
		const auto * stack = restored.getStack(static_cast<int>(original->unitId()), false);
		if(!stack)
			return false;
		for(const auto & bonus : stack->getExportedBonusList())
			if(bonus->type == type && bonus->val == value)
				return true;
		return false;
	};
	EXPECT_TRUE(carries(plain, BonusType::SPELL_GROUNDING, 3));
	EXPECT_TRUE(carries(plainShooter, BonusType::MAGIC_SHOT, 0));
	EXPECT_FALSE(carries(plain, BonusType::MAGIC_SHOT, 0));
}

INSTANTIATE_TEST_SUITE_P(WithAndWithoutTheResistanceRules, MagicShotGroundingBonusTest, testing::Bool());
