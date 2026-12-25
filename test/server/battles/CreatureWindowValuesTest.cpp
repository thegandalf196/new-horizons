/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "HeroCommandFixture.h"

#include "../../../lib/CBonusTypeHandler.h"
#include "../../../lib/GameConstants.h"
#include "../../../lib/modding/CModHandler.h"

/// Numbers and texts that the creature window takes from the library.
class CreatureWindowValuesTest : public HeroCommandFixture
{
protected:
	void SetUp() override
	{
		HeroCommandFixture::SetUp();
		if(!vstd::contains(LIBRARY->modh->getActiveMods(), GameConstants::NEW_HORIZONS_MOD_SCOPE))
			GTEST_SKIP() << "Requires the New Horizons content module";
	}

	/// What the window says about a bonus of the worn item on this stack.
	static std::string textOf(const CStack * stack, BonusType type)
	{
		std::string result;
		for(const auto bonuses = stack->getBonuses(Selector::type()(type)); const auto & bonus : *bonuses)
			result += LIBRARY->bth->bonusToString(bonus, stack);
		return result;
	}
};

TEST_F(CreatureWindowValuesTest, ArmyInitiativeIncludesPointsFromSkills)
{
	startGame();
	const auto slot = attackerSideHero->getFreeSlot();
	ASSERT_TRUE(slot.validSlot());
	attackerSideHero->addToSlot(slot, creatureByName("core:marksman"), 10);
	const auto * shooters = attackerSideHero->getStackPtr(slot);
	const int before = shooters->getInitiative();
	attackerSideHero->setSecSkillLevel(SecondarySkill(SecondarySkill::decode("new-horizons:sylvanLuck")), MasteryLevel::ADVANCED, ChangeValueMode::ABSOLUTE);
	EXPECT_EQ(shooters->getInitiative(), before + 2);
}

TEST_F(CreatureWindowValuesTest, ElementDamageOfAnOrbIsStatedOnlyForCreaturesThatCastIt)
{
	startGame();
	giveArtifact(attackerSideHero, ArtifactID(ArtifactID::decode("core:orbOfTempestuousFire")), ArtifactPosition::MISC1);
	startBattle();
	const auto * swordsman = addStack(BattleSide::ATTACKER, creatureByName("core:swordsman"), BattleHex(leftHex), 10);
	const auto * dragon = addStack(BattleSide::ATTACKER, creatureByName("core:fairieDragon"), BattleHex(leftHex - 4 * GameConstants::BFIELD_WIDTH), 10);
	ASSERT_EQ(swordsman->valOfBonuses(BonusType::ELEMENTAL_SPELL_DAMAGE), 25) << "the bonus itself reaches the whole army";
	EXPECT_EQ(textOf(swordsman, BonusType::ELEMENTAL_SPELL_DAMAGE), "");
	EXPECT_NE(textOf(dragon, BonusType::ELEMENTAL_SPELL_DAMAGE).find("Fire spells: +25%"), std::string::npos)
		<< textOf(dragon, BonusType::ELEMENTAL_SPELL_DAMAGE);
}
