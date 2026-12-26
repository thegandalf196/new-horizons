/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "FullGameSnapshotTypes.h"
#include "ReworkedArtifactFixture.h"
#include "../../serializer/UndeadArmyMarks.h"

#include "../../../lib/GameSettings.h"
#include "../../../lib/entities/artifact/CArtifact.h"
#include "../../../lib/mapObjectConstructors/AObjectTypeHandler.h"
#include "../../../lib/mapObjectConstructors/CObjectClassesHandler.h"
#include "../../../lib/serializer/CMemorySerializer.h"
#include "../../../lib/spells/ISpellMechanics.h"

/// Rings, pendants, capes, boots and combined artifacts.
class ReworkedTrinketsTest : public ReworkedArtifactFixture
{
protected:
	std::unique_ptr<spells::Mechanics> cast(const char * spell, const CGHeroInstance * hero, const CStack * target) const
	{
		spells::BattleCast parameters(battle(), hero, spells::Mode::HERO, SpellID(SpellID::decode(spell)).toSpell());
		return parameters.mechanicsForTarget({spells::Destination(target)});
	}

	int rounds(const char * spell, const CStack * target) const
	{
		return cast(spell, attackerSideHero, target)->getEffectDuration();
	}

	bool hits(const char * spell, const CStack * target) const
	{
		return cast(spell, defenderSideHero, target)->isReceptive(target);
	}

	void takeOff(ArtifactPosition slot) { gameHandler->removeArtifact(ArtifactLocation(attackerSideHero->id, slot)); }

	int fromItems(BonusType type) const
	{
		return attackerSideHero->valOfBonuses(Selector::type()(type).And(Selector::sourceTypeSel(BonusSource::ARTIFACT)));
	}
};

TEST_F(ReworkedTrinketsTest, CollarProlongsHelpfulSpells)
{
	ASSERT_NO_FATAL_FAILURE(startBattleWearing("core:collarOfConjuring", ArtifactPosition::NECK));
	const auto * ours = own("core:swordsman");
	const auto * theirs = enemy("core:swordsman");
	const int haste = rounds("core:haste", ours);
	const int bless = rounds("core:bless", ours);
	const int slow = rounds("core:slow", theirs);
	takeOff(ArtifactPosition::NECK);
	EXPECT_EQ(haste, rounds("core:haste", ours) + 1);
	EXPECT_EQ(bless, rounds("core:bless", ours) + 1);
	EXPECT_EQ(slow, rounds("core:slow", theirs));
}

TEST_F(ReworkedTrinketsTest, RingProlongsHarmfulSpells)
{
	ASSERT_NO_FATAL_FAILURE(startBattleWearing("core:ringOfConjuring", ArtifactPosition::RIGHT_RING));
	const auto * ours = own("core:swordsman");
	const auto * theirs = enemy("core:swordsman");
	const int haste = rounds("core:haste", ours);
	const int slow = rounds("core:slow", theirs);
	takeOff(ArtifactPosition::RIGHT_RING);
	EXPECT_EQ(haste, rounds("core:haste", ours));
	EXPECT_EQ(slow, rounds("core:slow", theirs) + 1);
}

TEST_F(ReworkedTrinketsTest, SpiritOfOppressionFrightensBothSides)
{
	ASSERT_NO_FATAL_FAILURE(startBattleWearing("core:spiritOfOppression", ArtifactPosition::MISC1));
	const auto * ours = own("core:swordsman");
	const auto * theirs = enemy("core:swordsman");
	const auto * undead = enemy("core:skeleton", 1);
	const auto morale = [](const CStack * stack)
	{
		return stack->valOfBonuses(Selector::type()(BonusType::MORALE).And(Selector::sourceTypeSel(BonusSource::ARTIFACT)));
	};
	EXPECT_EQ(morale(ours), -3);
	EXPECT_EQ(morale(theirs), -3);
	EXPECT_EQ(undead->moraleVal(), 0);
}

TEST_F(ReworkedTrinketsTest, PendantsStopBothSpells)
{
	const std::vector<std::pair<const char *, std::vector<const char *>>> pendants{
		{"core:pendantOfDispassion", {"core:berserk", "new-horizons:confusion"}},
		{"core:pendantOfSecondSight", {"core:blind", "core:forgetfulness"}},
		{"core:pendantOfHoliness", {"core:curse", "core:sorrow", "new-horizons:massCurse", "new-horizons:massSorrow"}}};
	ASSERT_NO_FATAL_FAILURE(startBattleWearing(pendants.front().first, ArtifactPosition::NECK));
	const auto * shooters = own("core:marksman");
	for(const auto & [pendant, spells] : pendants)
	{
		takeOff(ArtifactPosition::NECK);
		for(const auto * spell : spells)
			EXPECT_TRUE(hits(spell, shooters)) << spell;
		giveArtifact(attackerSideHero, ArtifactID(ArtifactID::decode(pendant)), ArtifactPosition::NECK);
		for(const auto * spell : spells)
			EXPECT_FALSE(hits(spell, shooters)) << spell;
		EXPECT_TRUE(hits("core:slow", shooters));
	}
}

TEST_F(ReworkedTrinketsTest, PendantOfNegativityHalvesAirSpells)
{
	ASSERT_NO_FATAL_FAILURE(startBattleWearing("core:pendantOfNegativity", ArtifactPosition::NECK));
	const auto * ours = own("core:swordsman");
	const auto * theirs = enemy("core:swordsman");
	EXPECT_EQ(spellDamage("core:lightningBolt", defenderSideHero, ours), 500);
	EXPECT_EQ(spellDamage("core:lightningBolt", attackerSideHero, ours), 500);
	EXPECT_EQ(spellDamage("core:lightningBolt", attackerSideHero, theirs), 1000);
	EXPECT_EQ(spellDamage("core:fireball", defenderSideHero, ours), 1000);
	EXPECT_TRUE(hits("core:lightningBolt", ours));
}

TEST_F(ReworkedTrinketsTest, CartOfOreServesTheSiege)
{
	ASSERT_NO_FATAL_FAILURE(startBattleWearing("core:inexhaustibleCartOfOre", ArtifactPosition::MISC1));
	EXPECT_EQ(fromItems(BonusType::GENERATE_RESOURCE), 2);
	EXPECT_EQ(fromItems(BonusType::SIEGE_RATING), 10);
}

TEST_F(ReworkedTrinketsTest, ACartFromAnOlderSaveBringsTheAmountOfToday)
{
	startGame();
	giveArtifact(attackerSideHero, ArtifactID(ArtifactID::decode("core:inexhaustibleCartOfLumber")), ArtifactPosition::MISC1);
	auto * cart = gameState()->getMap().getArtifactInstance(attackerSideHero->getArt(ArtifactPosition::MISC1)->getId());
	const auto stored = cart->getExportedBonusList().getFirst(Selector::type()(BonusType::GENERATE_RESOURCE));
	ASSERT_NE(stored, nullptr);
	stored->val = 1;
	historicalWorldTest::dropUndeadArmyMarks(*gameState());
	for(const auto version : {ESerializationVersion::NEW_HORIZONS_OUTFITS, ESerializationVersion::CURRENT})
	{
		SCOPED_TRACE(static_cast<int>(version));
		CMemorySerializer memory;
		memory.oser.version = version;
		memory.oser & *gameState();
		CGameState restored;
		restored.preInit(LIBRARY);
		restored.loadReplaySnapshot(ReplayPayload{memory.extractBuffer(), version});
		const auto * loaded = restored.getHero(attackerSideHero->id);
		ASSERT_NE(loaded, nullptr);
		const int today = loaded->valOfBonuses(Selector::type()(BonusType::GENERATE_RESOURCE).And(Selector::sourceTypeSel(BonusSource::ARTIFACT)));
		EXPECT_EQ(today, version == ESerializationVersion::CURRENT ? 1 : 2);
	}
}

TEST_F(ReworkedTrinketsTest, AnUndeadArmyFromAnOlderSaveCountsForTheBoots)
{
	startGame();
	attackerSideHero->clearSlots();
	attackerSideHero->setCreature(SlotID(0), CreatureID(CreatureID::SKELETON), 10);
	ASSERT_TRUE(attackerSideHero->hasBonusOfType(BonusType::UNDEAD_ARMY));
	historicalWorldTest::dropUndeadArmyMarks(*gameState());
	CMemorySerializer memory;
	memory.oser.version = ESerializationVersion::NEW_HORIZONS_OUTFITS;
	memory.oser & *gameState();
	CGameState restored;
	restored.preInit(LIBRARY);
	restored.loadReplaySnapshot(ReplayPayload{memory.extractBuffer(), ESerializationVersion::NEW_HORIZONS_OUTFITS});
	EXPECT_TRUE(restored.getHero(attackerSideHero->id)->hasBonusOfType(BonusType::UNDEAD_ARMY));
	EXPECT_FALSE(restored.getHero(defenderSideHero->id)->hasBonusOfType(BonusType::UNDEAD_ARMY));
}

TEST_F(ReworkedTrinketsTest, StatesmansMedalLowersThePriceOfSurrender)
{
	ASSERT_NO_FATAL_FAILURE(startBattleWearing("core:statesmansMedal", ArtifactPosition::NECK));
	own("core:swordsman");
	const auto price = [this] { return battle()->battleGetSurrenderCost(attackerSideHero->getOwner()); };
	const int lower = price();
	takeOff(ArtifactPosition::NECK);
	ASSERT_GT(price(), 0);
	EXPECT_NEAR(100.0 * lower / price(), 70, 0.5);
}

TEST_F(ReworkedTrinketsTest, AmbassadorsSashMakesTheArmyLookStronger)
{
	startGame();
	const auto strength = attackerSideHero->getArmyStrength();
	ASSERT_GT(strength, 0);
	EXPECT_EQ(attackerSideHero->getArmyStrengthPerceivedByOthers(), strength);
	giveArtifact(attackerSideHero, ArtifactID(ArtifactID::decode("core:ambassadorsSash")), ArtifactPosition::SHOULDERS);
	EXPECT_EQ(attackerSideHero->getArmyStrength(), strength);
	EXPECT_EQ(attackerSideHero->getArmyStrengthPerceivedByOthers(), strength * 125 / 100);
}

TEST_F(ReworkedTrinketsTest, ArmageddonsBladeIsAWeaponForACaster)
{
	startGame();
	const SpellID armageddon(SpellID::ARMAGEDDON);
	const auto attribute = [this](PrimarySkill skill) { return attackerSideHero->getPrimSkillLevel(skill); };
	const auto spellPower = attribute(PrimarySkill::SPELL_POWER);
	const auto attack = attribute(PrimarySkill::ATTACK);
	const auto knowledge = attribute(PrimarySkill::KNOWLEDGE);
	giveArtifact(attackerSideHero, ArtifactID(ArtifactID::ARMAGEDDONS_BLADE), ArtifactPosition::RIGHT_HAND);
	EXPECT_EQ(attribute(PrimarySkill::SPELL_POWER), spellPower + 15);
	EXPECT_EQ(attribute(PrimarySkill::ATTACK), attack);
	EXPECT_EQ(attribute(PrimarySkill::KNOWLEDGE), knowledge);
	attackerSideHero->setSecSkillLevel(SecondarySkill(SecondarySkill::decode("new-horizons:havocMagic")), MasteryLevel::EXPERT, ChangeValueMode::ABSOLUTE);
	EXPECT_TRUE(attackerSideHero->canCastThisSpell(armageddon.toSpell()));
	EXPECT_EQ(attackerSideHero->getEffectLevel(armageddon.toSpell()), MasteryLevel::EXPERT);
}

TEST_F(ReworkedTrinketsTest, AngelicAllianceOpensWithBless)
{
	ASSERT_NO_FATAL_FAILURE(startBattleWearing("core:angelicAlliance", ArtifactPosition::RIGHT_HAND));
	const auto * ours = own("core:swordsman");
	const auto * theirs = enemy("core:swordsman");
	beginCombat();
	const auto bless = Selector::source(BonusSource::SPELL_EFFECT, BonusSourceID(SpellID(SpellID::BLESS)));
	const auto effects = ours->getBonuses(bless);
	ASSERT_FALSE(effects->empty());
	for(const auto & effect : *effects)
		EXPECT_EQ(effect->turnsRemain, 3);
	EXPECT_FALSE(theirs->hasBonus(bless));
}

TEST_F(ReworkedTrinketsTest, IronfistServesTheStronghold)
{
	const auto * ironfist = ArtifactID(ArtifactID::decode("core:unusedArtifact3")).toArtifact();
	ASSERT_NE(ironfist, nullptr);
	EXPECT_EQ(ironfist->aClass, EArtifactClass::ART_MINOR);
	EXPECT_FALSE(LIBRARY->objtypeh->getHandlerFor(Obj::ARTIFACT, ironfist->getIndex())->getTemplates().empty());
	ASSERT_NO_FATAL_FAILURE(startBattleWearing("core:unusedArtifact3", ArtifactPosition::RIGHT_HAND));
	const auto * ogres = own("core:ogre");
	const auto * theirOgres = enemy("core:ogre");
	const auto * angels = own("core:archangel", 2);
	const auto * theirAngels = enemy("core:archangel", 2);
	const auto * men = own("core:swordsman", 1);
	const auto * theirMen = enemy("core:swordsman", 1);
	// Damage bonuses add up, so the share is measured where the blow has no Attack advantage.
	EXPECT_NEAR(percentMore(damage(ogres, theirAngels), damage(theirOgres, angels)), 10, 0.5);
	EXPECT_EQ(damage(men, theirMen), damage(theirMen, men));
}
