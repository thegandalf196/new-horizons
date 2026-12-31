/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "../server/battles/ReworkedArtifactFixture.h"

#include "../../AI/Nullkiller2/AIUtility.h"

/// How the adventure AI values item effects other than flat attributes.
class ItemEffectScoreTest : public ReworkedArtifactFixture
{
protected:
	void armyOf(const char * creature)
	{
		startGame();
		attackerSideHero->clearSlots();
		attackerSideHero->addToSlot(SlotID(0), creatureByName(creature), 50);
	}

	int64_t score(const char * artifact)
	{
		return NK2AI::getArtifactScoreForHero(attackerSideHero, gameState()->createArtifact(ArtifactID(ArtifactID::decode(artifact))));
	}
};

TEST_F(ItemEffectScoreTest, WeaponsWithoutAttackHaveAValue)
{
	ASSERT_NO_FATAL_FAILURE(armyOf("core:ogre"));
	for(const auto * artifact : {"core:centaurAxe", "core:blackshardOfTheDeadKnight", "core:greaterGnollsFlail",
		"core:ogresClubOfHavoc", "core:unusedArtifact3", "core:shieldOfTheDwarvenLords", "core:crownOfTheSupremeMagi",
		"core:breastplateOfBrimstone", "core:capeOfVelocity", "core:pendantOfHoliness", "core:ambassadorsSash"})
		EXPECT_GT(score(artifact), 0) << artifact;
}

TEST_F(ItemEffectScoreTest, SchoolItemsServeOnlyHeroesOfTheSchool)
{
	ASSERT_NO_FATAL_FAILURE(armyOf("core:swordsman"));
	giveArtifact(attackerSideHero, ArtifactID(ArtifactID::SPELLBOOK), ArtifactPosition::SPELLBOOK);
	const auto learn = [this](const char * skill, int rank)
	{
		attackerSideHero->setSecSkillLevel(SecondarySkill(SecondarySkill::decode(skill)), rank, ChangeValueMode::ABSOLUTE);
	};
	for(const auto * skill : {"new-horizons:chaosMagic", "new-horizons:lightMagic", "new-horizons:havocMagic"})
		learn(skill, MasteryLevel::NONE);
	EXPECT_EQ(score("core:helmOfChaos"), 0);
	EXPECT_EQ(score("core:celestialNecklaceOfBliss"), 0);
	learn("new-horizons:chaosMagic", MasteryLevel::BASIC);
	EXPECT_GT(score("core:helmOfChaos"), 0);
	EXPECT_EQ(score("core:hellstormHelmet"), 0);
	learn("new-horizons:lightMagic", MasteryLevel::BASIC);
	EXPECT_GT(score("core:celestialNecklaceOfBliss"), 0);
	EXPECT_GT(score("core:titansGladius"), 0);
}

TEST_F(ItemEffectScoreTest, EffectsForOtherCreaturesAreWorthNothing)
{
	ASSERT_NO_FATAL_FAILURE(armyOf("core:swordsman"));
	for(const auto * artifact : {"core:unusedArtifact3", "core:shieldOfTheYawningDead", "core:redDragonFlameTongue",
		"core:bucklerOfTheGnollKing"})
		EXPECT_EQ(score(artifact), 0) << artifact;
	EXPECT_GT(score("core:ogresClubOfHavoc"), 0);
}

TEST_F(ItemEffectScoreTest, MovementItemsAreWorthTheirShareOfTheDay)
{
	ASSERT_NO_FATAL_FAILURE(armyOf("core:swordsman"));
	// 30 of about 200 points a day: as much as 300 of 2000 was worth on the original scale.
	EXPECT_GE(score("core:bootsOfSpeed"), 30 * 200);
	EXPECT_EQ(NK2AI::straightStepCost(*attackerSideHero), 10);
}
