/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "ReworkedArtifactFixture.h"

#include "../../../lib/bonuses/ItemEffects.h"
#include "../../../lib/texts/CGeneralTextHandler.h"

/// The list of item effects in the creature window.
class ItemEffectsTest : public ReworkedArtifactFixture
{
protected:
	static std::string effectOf(const CStack * stack, const char * artifact)
	{
		for(const auto & entry : itemEffects::onCreature(*stack))
			if(entry.artifact == ArtifactID(ArtifactID::decode(artifact)))
				return entry.text;
		return {};
	}
};

TEST_F(ItemEffectsTest, HiddenBonusOfAnItemIsListed)
{
	ASSERT_NO_FATAL_FAILURE(startBattleWearing("core:centaurAxe", ArtifactPosition::RIGHT_HAND));
	EXPECT_EQ(effectOf(own("core:swordsman"), "core:centaurAxe"), "+2% melee damage for each hex moved");
	EXPECT_EQ(effectOf(enemy("core:swordsman"), "core:centaurAxe"), "");
}

TEST_F(ItemEffectsTest, EachItemStatesItsOwnShare)
{
	ASSERT_NO_FATAL_FAILURE(startBattleWearing("core:lionsShieldOfCourage", ArtifactPosition::LEFT_HAND));
	giveArtifact(attackerSideHero, ArtifactID(ArtifactID::decode("core:scalesOfTheGreaterBasilisk")), ArtifactPosition::TORSO);
	const auto * ours = own("core:swordsman");
	EXPECT_EQ(effectOf(ours, "core:lionsShieldOfCourage"), "+2 Morale\n+10% Melee Resistance");
	EXPECT_NE(effectOf(ours, "core:scalesOfTheGreaterBasilisk").find("+10% Melee Resistance"), std::string::npos);
	EXPECT_NE(effectOf(ours, "core:scalesOfTheGreaterBasilisk").find("Immune to"), std::string::npos);
	EXPECT_EQ(effectOf(own("core:skeleton", 1), "core:lionsShieldOfCourage"), "+10% Melee Resistance") << "Undead have no Morale";
}

TEST_F(ItemEffectsTest, RangedEffectsAreListedForShootersOnly)
{
	ASSERT_NO_FATAL_FAILURE(startBattleWearing("core:angelFeatherArrows", ArtifactPosition::MISC1));
	EXPECT_EQ(effectOf(own("core:marksman"), "core:angelFeatherArrows"), "Ignores 20% of the target's Defense (ranged attacks)");
	EXPECT_EQ(effectOf(own("core:swordsman", 1), "core:angelFeatherArrows"), "");
	auto * barred = own("core:orc", 2);
	EXPECT_NE(effectOf(barred, "core:angelFeatherArrows"), "");
	barred->addNewBonus(std::make_shared<Bonus>(BonusDuration::PERMANENT, BonusType::CANNOT_SHOOT, BonusSource::OTHER, 1, BonusSourceID()));
	EXPECT_EQ(effectOf(barred, "core:angelFeatherArrows"), "") << "as the Orcs of Jabarkas";
}

TEST_F(ItemEffectsTest, AnEffectOfDefendingIsListedBeforehand)
{
	ASSERT_NO_FATAL_FAILURE(startBattleWearing("core:shieldOfTheDwarvenLords", ArtifactPosition::LEFT_HAND));
	auto * ours = own("core:swordsman");
	EXPECT_EQ(effectOf(ours, "core:shieldOfTheDwarvenLords"), "+15% Melee Resistance while Defending");
	EXPECT_FALSE(ours->hasBonusOfType(BonusType::UNIT_DEFENDING)) << "asking changes nothing";
	ours->addNewBonus(std::make_shared<Bonus>(BonusDuration::STACK_GETS_TURN, BonusType::UNIT_DEFENDING,
		BonusSource::OTHER, 0, BonusSourceID()));
	EXPECT_EQ(effectOf(ours, "core:shieldOfTheDwarvenLords"), "+15% Melee Resistance");
}

TEST_F(ItemEffectsTest, SpellElementsAreListedForCreaturesThatCastThem)
{
	ASSERT_NO_FATAL_FAILURE(startBattleWearing("core:thunderHelmet", ArtifactPosition::HEAD));
	EXPECT_EQ(effectOf(own("core:fairieDragon"), "core:thunderHelmet"), "+15% damage with Air spells");
	EXPECT_EQ(effectOf(own("core:swordsman", 1), "core:thunderHelmet"), "");
}

TEST_F(ItemEffectsTest, InitiativeOfOneItemIsStatedOnce)
{
	ASSERT_NO_FATAL_FAILURE(startBattleWearing("core:capeOfVelocity", ArtifactPosition::SHOULDERS));
	EXPECT_EQ(effectOf(own("core:mage"), "core:capeOfVelocity"), "+1 Speed\n+2 Initiative") << "Initiative of its own";
	EXPECT_EQ(effectOf(own("core:genie", 1), "core:capeOfVelocity"), "+1 Speed\n+2 Initiative") << "Initiative copied from Speed";
}

TEST_F(ItemEffectsTest, ImmunitiesOfOneItemShareALine)
{
	ASSERT_NO_FATAL_FAILURE(startBattleWearing("core:pendantOfHoliness", ArtifactPosition::NECK));
	const auto text = effectOf(own("core:swordsman"), "core:pendantOfHoliness");
	EXPECT_EQ(text.find('\n'), std::string::npos) << text;
	EXPECT_EQ(text.find("Immune to"), 0) << text;
	EXPECT_NE(text.find("Curse"), std::string::npos) << text;
	EXPECT_NE(text.find("Sorrow"), std::string::npos) << text;
}

TEST_F(ItemEffectsTest, InitiativeInTheArmyIsTheOneOfTheBattle)
{
	startGame();
	const auto slot = attackerSideHero->getFreeSlot();
	ASSERT_TRUE(slot.validSlot());
	attackerSideHero->addToSlot(slot, creatureByName("core:marksman"), 10);
	const auto * shooters = attackerSideHero->getStackPtr(slot);
	const int before = shooters->getInitiative();
	giveArtifact(attackerSideHero, ArtifactID(ArtifactID::decode("core:bowstringOfTheUnicornsMane")), ArtifactPosition::MISC1);
	EXPECT_EQ(shooters->getInitiative(), before + 2);
}

TEST_F(ItemEffectsTest, ItemsOfTheEnemyAreListedWhereTheyAct)
{
	ASSERT_NO_FATAL_FAILURE(startBattleWearing("core:shieldOfTheDamned", ArtifactPosition::LEFT_HAND));
	EXPECT_EQ(effectOf(own("core:swordsman"), "core:shieldOfTheDamned"), "+5% Melee Resistance");
	EXPECT_EQ(effectOf(enemy("core:swordsman"), "core:shieldOfTheDamned"), "-1 Morale");
}

TEST_F(ItemEffectsTest, ShareOfAnAttributeIsStatedForTheHero)
{
	startGame();
	const auto change = [this](const char * artifact)
	{
		return itemEffects::ownAttributeChange(*attackerSideHero, ArtifactID(ArtifactID::decode(artifact)));
	};
	attackerSideHero->setPrimarySkill(PrimarySkill::ATTACK, 30, ChangeValueMode::ABSOLUTE);
	const auto attack = LIBRARY->generaltexth->translate("core.jktext.1");
	EXPECT_EQ(change("core:sentinelsShield"), "-3 " + attack);
	const int before = attackerSideHero->getPrimSkillLevel(PrimarySkill::ATTACK);
	giveArtifact(attackerSideHero, ArtifactID(ArtifactID::decode("core:sentinelsShield")), ArtifactPosition::LEFT_HAND);
	EXPECT_EQ(attackerSideHero->getPrimSkillLevel(PrimarySkill::ATTACK), before - 3);
	EXPECT_EQ(change("core:sentinelsShield"), "-3 " + attack) << "the same when worn";
	EXPECT_EQ(change("core:centaurAxe"), "");
}
