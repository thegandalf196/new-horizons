/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "HeroCommandFixture.h"
#include "../../../lib/battle/MetamagicDoubleCast.h"
#include "../../../lib/battle/NewHorizonsCartEffects.h"
#include "../../../lib/battle/NewHorizonsHeroLuck.h"
#include "../../../lib/bonuses/Bonus.h"
#include "../../../lib/modding/CModHandler.h"
#include "../../../lib/spells/CSpell.h"
#include "../../../lib/spells/NewHorizonsMagic.h"

namespace
{
class CapacitorAcceptedCastTest : public HeroCommandFixture
{
protected:
	static SpellID openingSpell()
	{
		return SpellID(SpellID::decode("new-horizons:guardianSpirit"));
	}
	int erraticRefundPercent = 50;
	bool freeOpeningSpell = false;
	void SetUp() override
	{
		useRevisedOrders = true;
		HeroCommandFixture::SetUp();
		if(!vstd::contains(LIBRARY->modh->getActiveMods(), GameConstants::NEW_HORIZONS_MOD_SCOPE))
			GTEST_SKIP() << "Requires New Horizons content";
	}
	void mapLoaded(CMap * map) override
	{
		HeroCommandFixture::mapLoaded(map);
		map->overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS_PERKS,
			JsonNode(JsonPath::builtin("config/newHorizonsPerks")));
		auto magic = JsonNode(JsonPath::builtin("config/newHorizonsMagic"));
		magic["heroLuck"]["manaRefundPercent"].Integer() = erraticRefundPercent;
		magic["spells"]["new-horizons:guardianSpirit"]["costs"].Vector().assign(4, JsonNode(12));
		magic["spells"]["core:bless"]["costs"].Vector().assign(4, JsonNode(12));
		magic["spells"]["new-horizons:massBless"]["costs"].Vector().assign(4, JsonNode(36));
		map->overrideGameSetting(EGameSettings::MAGIC_NEW_HORIZONS, magic);
		JsonNode chance;
		chance.Vector().assign(4, JsonNode(100));
		map->overrideGameSetting(EGameSettings::COMBAT_GOOD_LUCK_CHANCE, chance);
		map->overrideGameSetting(EGameSettings::COMBAT_LUCK_DICE_SIZE, JsonNode(100));
		map->overrideGameSetting(EGameSettings::COMBAT_LUCK_BIAS, JsonNode(0));
	}
	void prepare()
	{
		startGame();
		// A transferred Academy cart works for another faction's hero. External
		// Basic Metamagic supplies a real second Spell allowance in this round.
		attackerSideHero->setHeroType(HeroTypeID(HeroTypeID::decode(freeOpeningSpell ? "core:gem" : "core:rion")));
		if(freeOpeningSpell)
			attackerSideHero->level = 5; // Sorceress of Enroth makes her first level-two spell free.
		for(const auto skill : {"new-horizons:warMachines", "new-horizons:metamagic"})
			attackerSideHero->setSecSkillLevel(SecondarySkill(SecondarySkill::decode(skill)),
				MasteryLevel::BASIC, ChangeValueMode::ABSOLUTE);
		attackerSideHero->setSecSkillLevel(SecondarySkill(SecondarySkill::decode("new-horizons:warMachines")),
			MasteryLevel::EXPERT, ChangeValueMode::ABSOLUTE);
		// The Capacitor's limit scales with Supply: Expert Quartermaster gives 60.
		attackerSideHero->setSecSkillLevel(SecondarySkill(SecondarySkill::decode("new-horizons:quartermaster")), MasteryLevel::EXPERT, ChangeValueMode::ABSOLUTE);
		const SecondarySkill luck(SecondarySkill::decode("new-horizons:luck"));
		attackerSideHero->setSecSkillLevel(luck, MasteryLevel::BASIC, ChangeValueMode::ABSOLUTE);
		attackerSideHero->applyPerkSelection({"new-horizons:luck", "new-horizons:luck.fortuneSFavor"});
		attackerSideHero->setSecSkillLevel(luck, MasteryLevel::ADVANCED, ChangeValueMode::ABSOLUTE);
		attackerSideHero->applyPerkSelection({"new-horizons:luck", "new-horizons:luck.gambler"});
		attackerSideHero->addNewBonus(std::make_shared<Bonus>(BonusDuration::PERMANENT,
			BonusType::LUCK, BonusSource::OTHER, 1 - attackerSideHero->luckVal(), BonusSourceID()));
		ASSERT_EQ(attackerSideHero->luckVal(), 1);
		ASSERT_TRUE(newHorizonsHeroLuck::hasErraticMana(attackerSideHero));
		giveArtifact(attackerSideHero, ArtifactID(ArtifactID::decode("new-horizons:arcaneCapacitor")), ArtifactPosition::MACH2);
		giveArtifact(attackerSideHero, ArtifactID::SPELLBOOK, ArtifactPosition::SPELLBOOK);
		for(const auto spell : {openingSpell(), SpellID(SpellID::BLESS)}) attackerSideHero->addSpellToSpellbook(spell);
		attackerSideHero->setPrimarySkill(PrimarySkill::KNOWLEDGE, 100, ChangeValueMode::ABSOLUTE);
		attackerSideHero->initializeSpellPoints(100, 0);
		startBattle();
		beginCombat();
		ASSERT_EQ(newHorizonsCartEffects::cartScaling(attackerSideHero), 60);
		ASSERT_EQ(battle()->battleGetOwner(battle()->battleActiveUnit()), PlayerColor(0));
		ASSERT_EQ(battle()->battleGetSpellCost(openingSpell().toSpell(), attackerSideHero), freeOpeningSpell ? 0 : 12);
		ASSERT_EQ(battle()->battleGetSpellCost(SpellID(SpellID::BLESS).toSpell(), attackerSideHero), freeOpeningSpell ? 0 : 12);
	}
	bool cast(SpellID spell)
	{
		BattleAction action;
		action.actionType = EActionType::HERO_SPELL;
		action.side = BattleSide::ATTACKER;
		action.spell = spell;
		action.aimToUnit(battle()->battleActiveUnit());
		return gameHandler->battles->makePlayerBattleAction(BattleID(0), PlayerColor(0), action);
	}
	void expectAccepted(SpellID spell, int cost)
	{
		const auto casts = server.castsOf(spell);
		ASSERT_FALSE(casts.empty());
		const auto & announcement = casts.back().announcement;
		EXPECT_EQ(announcement.paidHeroManaCost, cost);
		if(cost > 0)
		{
			ASSERT_TRUE(announcement.heroLuck);
			EXPECT_TRUE(announcement.heroLuck->has(newHorizonsHeroLuck::Proc::ErraticMana));
		}
	}
};
}

TEST_F(CapacitorAcceptedCastTest, UsesRealizedErraticNetOncePerRoundThroughAcceptedDoubleCast)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	ASSERT_TRUE(cast(openingSpell()));
	expectAccepted(openingSpell(), 12);
	// Erratic refunds 6 of the paid 12; Capacitor refunds half the remaining 6.
	EXPECT_EQ(attackerSideHero->getManaAvailable(), 97);
	EXPECT_EQ(battle()->getCartEffectState(BattleSide::ATTACKER).capacitorRound, battle()->getRound());
	ASSERT_TRUE(metamagicDoubleCast::offerGranted(battle()->getHeroActionAllowances(BattleSide::ATTACKER)));
	ASSERT_TRUE(cast(SpellID::BLESS));
	expectAccepted(SpellID::BLESS, 12);
	EXPECT_EQ(attackerSideHero->getManaAvailable(), 91); // Only Erratic refunds the second paid cast.
	advanceRound();
	ASSERT_TRUE(cast(openingSpell()));
	EXPECT_EQ(attackerSideHero->getManaAvailable(), 88);
}
TEST_F(CapacitorAcceptedCastTest, FullyRefundedFirstPaidCastStillConsumesRoundAllowance)
{
	erraticRefundPercent = 100;
	ASSERT_NO_FATAL_FAILURE(prepare());
	ASSERT_TRUE(cast(openingSpell()));
	expectAccepted(openingSpell(), 12);
	EXPECT_EQ(attackerSideHero->getManaAvailable(), 100);
	EXPECT_EQ(battle()->getCartEffectState(BattleSide::ATTACKER).capacitorRound, battle()->getRound());
	ASSERT_TRUE(cast(SpellID::BLESS));
	expectAccepted(SpellID::BLESS, 12);
	EXPECT_EQ(attackerSideHero->getManaAvailable(), 100);
}
TEST_F(CapacitorAcceptedCastTest, AcceptedFreeCastLeavesAllowanceForPaidFollowUp)
{
	freeOpeningSpell = true;
	ASSERT_NO_FATAL_FAILURE(prepare());
	const auto unused = battle()->getCartEffectState(BattleSide::ATTACKER).capacitorRound;
	ASSERT_TRUE(cast(openingSpell()));
	expectAccepted(openingSpell(), 0);
	EXPECT_EQ(attackerSideHero->getManaAvailable(), 100);
	EXPECT_EQ(battle()->getCartEffectState(BattleSide::ATTACKER).capacitorRound, unused);
	ASSERT_EQ(battle()->battleGetSpellCost(SpellID(SpellID::BLESS).toSpell(), attackerSideHero), 12);
	ASSERT_TRUE(cast(SpellID::BLESS));
	expectAccepted(SpellID::BLESS, 12);
	EXPECT_EQ(attackerSideHero->getManaAvailable(), 97);
	EXPECT_EQ(battle()->getCartEffectState(BattleSide::ATTACKER).capacitorRound, battle()->getRound());
}
TEST_F(CapacitorAcceptedCastTest, MixedPoolRefundPreservesOriginalNormalPermanentAndTemporarySources)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	attackerSideHero->initializeSpellPoints(4, 8);
	battle()->getSide(BattleSide::ATTACKER).temporaryBufferRemaining = 4;
	ASSERT_TRUE(cast(openingSpell()));
	expectAccepted(openingSpell(), 12);
	// Paid normal4/permanent4/temporary4. Erratic returns normal4/permanent2;
	// Capacitor returns temporary3 from the still-outstanding original payment.
	EXPECT_EQ(attackerSideHero->getNormalSpellPoints(), 4);
	EXPECT_EQ(attackerSideHero->getBufferSpellPoints(), 5);
	EXPECT_EQ(battle()->getTemporaryBufferRemaining(BattleSide::ATTACKER), 3);
	EXPECT_EQ(attackerSideHero->getManaAvailable(), 9);
}
TEST_F(CapacitorAcceptedCastTest, BufferAboveMaximumUsesPreCastBalanceWithoutCreatingNormalMana)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	const auto maximum = attackerSideHero->manaLimit();
	attackerSideHero->initializeSpellPoints(maximum, 20);
	battle()->getSide(BattleSide::ATTACKER).temporaryBufferRemaining = 4;
	const auto before = attackerSideHero->getManaAvailable();
	ASSERT_GT(before, maximum);
	ASSERT_TRUE(cast(openingSpell()));
	expectAccepted(openingSpell(), 12);
	EXPECT_EQ(attackerSideHero->getNormalSpellPoints(), maximum);
	EXPECT_EQ(attackerSideHero->getBufferSpellPoints(), 17);
	EXPECT_EQ(battle()->getTemporaryBufferRemaining(BattleSide::ATTACKER), 3);
	EXPECT_EQ(attackerSideHero->getManaAvailable(), before - 3);
	EXPECT_GT(attackerSideHero->getManaAvailable(), maximum);
	EXPECT_LE(attackerSideHero->getManaAvailable(), before);
}
