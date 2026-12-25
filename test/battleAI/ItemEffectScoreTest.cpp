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

TEST_F(ItemEffectScoreTest, EffectsForOtherCreaturesAreWorthNothing)
{
	ASSERT_NO_FATAL_FAILURE(armyOf("core:swordsman"));
	for(const auto * artifact : {"core:unusedArtifact3", "core:shieldOfTheYawningDead", "core:redDragonFlameTongue",
		"core:bucklerOfTheGnollKing"})
		EXPECT_EQ(score(artifact), 0) << artifact;
	EXPECT_GT(score("core:ogresClubOfHavoc"), 0);
}
