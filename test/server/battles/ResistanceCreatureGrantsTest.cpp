/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "../../battle/ResistanceTestRules.h"

#include "BattleTestFixture.h"

#include "../../../lib/entities/artifact/CArtifact.h"
#include "../../../lib/battle/resistance/ResistanceCollect.h"
#include "../../../lib/CStack.h"
#include "../../../lib/GameLibrary.h"
#include "../../../lib/IGameSettings.h"
#include "../../../lib/battle/BattleInfo.h"
#include "../../../lib/battle/NewHorizonsMagicalAbilityDamage.h"
#include "../../../lib/spells/MagicHitForCast.h"
#include "../../../lib/bonuses/Bonus.h"
#include "../../../lib/bonuses/BonusList.h"
#include "../../../lib/json/JsonNode.h"
#include "../../../lib/mapping/CMap.h"
#include "../../../lib/modding/CModHandler.h"
#include "../../../lib/spells/CSpellHandler.h"
#include "../../../lib/spells/IncomingMagicalDamage.h"
#include "../../../lib/spells/ISpellMechanics.h"
#include "../../../lib/spells/SpellBonusProvenance.h"
#include "../../../lib/spells/effects/Effect.h"
#include "../../../lib/spells/CSpell.h"

// The natural Resistances of creatures and artifacts as the shipped data grants
// them under the Resistance rules: each value is the final one of the balance
// sheet, read back as the battle shows it.

class ResistanceCreatureGrantsTest : public BattleTestFixture
{
protected:
	int nextHex = 2 * GameConstants::BFIELD_WIDTH + 5;

	void mapLoaded(CMap * loaded) override
	{
		TinyMapGameTest::mapLoaded(loaded);
		JsonNode magic(JsonPath::builtin("config/newHorizonsMagic"));
		resistanceRulesForTests::optIn(magic);
		loaded->overrideGameSetting(EGameSettings::MAGIC_NEW_HORIZONS, magic);
	}

	void SetUp() override
	{
		BattleTestFixture::SetUp();
		if(!vstd::contains(LIBRARY->modh->getActiveMods(), GameConstants::NEW_HORIZONS_MOD_SCOPE))
			GTEST_SKIP() << "Requires shipped New Horizons content";
		startGame();
		startBattle();
	}

	const CStack * place(const char * creature)
	{
		nextHex += 2;
		return addStack(BattleSide::DEFENDER, creatureByName(creature), BattleHex(nextHex), 1);
	}

	int32_t shownMagic(const char * creature)
	{
		const auto * unit = place(creature);
		EXPECT_NE(unit, nullptr) << creature;
		return unit ? resistance::shownMagicResistance(*battle(), *unit).value_or(-1) : -1;
	}

	static int grounding(const battle::Unit & unit)
	{
		return unit.valOfBonuses(BonusType::SPELL_GROUNDING);
	}

	bool receptive(SpellID spell, const battle::Unit & unit) const
	{
		spells::BattleCast cast(battle(), attackerSideHero, spells::Mode::HERO, spell.toSpell());
		return spell.toSpell()->battleMechanics(&cast)->isReceptive(&unit);
	}
};

TEST_F(ResistanceCreatureGrantsTest, GolemsWispsDwarvesAndTheDragonCarryTheirSheetValues)
{
	// core:ironGolem is the creature shown as the Stone Golem, core:stoneGolem the Iron Golem.
	const std::vector<std::tuple<const char *, int32_t, int>> rows{
		{"core:ironGolem", 4000, 0}, {"core:stoneGolem", 5000, 1}, {"core:goldGolem", 5000, 2},
		{"core:diamondGolem", 5000, 3}, {"new-horizons:wisp", 5000, 2}, {"new-horizons:wispUpgrade", 5000, 3},
		{"core:dwarf", 2500, 0}, {"core:battleDwarf", 3500, 0}, {"core:crystalDragon", 2500, 0},
		{"core:gremlin", 0, 0}, {"core:masterGremlin", 0, 0}};
	for(const auto & [creature, basisPoints, level] : rows)
	{
		const auto * unit = place(creature);
		ASSERT_NE(unit, nullptr) << creature;
		EXPECT_EQ(resistance::shownMagicResistance(*battle(), *unit), std::optional<int32_t>(basisPoints)) << creature;
		EXPECT_EQ(grounding(*unit), level) << creature;
		// No older protection is left beside the grant to count it twice.
		for(const auto type : {BonusType::MAGIC_RESISTANCE, BonusType::SPELL_DAMAGE_REDUCTION,
				BonusType::SPELL_DAMAGE_REDUCTION_BASIS_POINTS, BonusType::ELEMENTAL_SPELL_DAMAGE_RECEIVED})
			EXPECT_FALSE(unit->hasBonusOfType(type)) << creature;
	}
}

TEST_F(ResistanceCreatureGrantsTest, LivingArmorHoldsHalfMeleeAndRangedAndStaysVulnerableToMagic)
{
	const auto * armor = place("new-horizons:livingArmor");
	ASSERT_NE(armor, nullptr);
	EXPECT_EQ(armor->valOfBonuses(BonusType::RESISTANCE, resistance::subtypeFor(resistance::Kind::MELEE)), 5000);
	EXPECT_EQ(armor->valOfBonuses(BonusType::RESISTANCE, resistance::subtypeFor(resistance::Kind::RANGED)), 5000);
	EXPECT_FALSE(armor->hasBonusOfType(BonusType::PHYSICAL_DAMAGE_REDUCTION_BASIS_POINTS));
	EXPECT_EQ(armor->valOfBonuses(BonusType::MORE_DAMAGE_FROM_SPELL), 100);
}

TEST_F(ResistanceCreatureGrantsTest, TheThreeArtifactsGrantFiveTenAndFifteen)
{
	const std::vector<std::pair<const char *, int32_t>> rows{
		{"core:garnitureOfInterference", 500}, {"core:surcoatOfCounterpoise", 1000}, {"core:bootsOfPolarity", 1500}};
	for(const auto & [name, basisPoints] : rows)
	{
		const auto * artifact = ArtifactID(ArtifactID::decode(name)).toArtifact();
		ASSERT_NE(artifact, nullptr) << name;
		const auto grants = artifact->getBonusesOfType(BonusType::RESISTANCE, resistance::subtypeFor(resistance::Kind::MAGIC));
		ASSERT_EQ(grants->size(), 1) << name;
		EXPECT_EQ(grants->front()->val, basisPoints) << name;
		EXPECT_EQ(grants->front()->valType, BonusValueType::ADDITIVE_VALUE) << name;
		EXPECT_FALSE(artifact->hasBonusOfType(BonusType::MAGIC_RESISTANCE)) << name;
	}
}

TEST_F(ResistanceCreatureGrantsTest, EachElementalFamilyTakesNoDamageOfItsElement)
{
	const std::vector<std::pair<const char *, SpellDamageElement>> rows{
		{"core:waterElemental", SpellDamageElement::WATER}, {"core:iceElemental", SpellDamageElement::WATER},
		{"core:fireElemental", SpellDamageElement::FIRE}, {"core:energyElemental", SpellDamageElement::FIRE},
		{"core:firebird", SpellDamageElement::FIRE}, {"core:phoenix", SpellDamageElement::FIRE},
		{"core:efreet", SpellDamageElement::FIRE}, {"core:efreetSultan", SpellDamageElement::FIRE},
		{"core:earthElemental", SpellDamageElement::AIR}, {"core:magmaElemental", SpellDamageElement::AIR},
		{"core:airElemental", SpellDamageElement::EARTH}, {"core:stormElemental", SpellDamageElement::EARTH}};
	for(const auto & [creature, element] : rows)
	{
		const auto * unit = place(creature);
		ASSERT_NE(unit, nullptr) << creature;
		EXPECT_TRUE(spells::immuneToElementDamage(*unit, element)) << creature;
		EXPECT_EQ(spells::applyIncomingElementalDamageModifier(*unit, element, 1000), 0) << creature;
		for(const auto other : {SpellDamageElement::WATER, SpellDamageElement::FIRE, SpellDamageElement::AIR, SpellDamageElement::EARTH})
			if(other != element)
				EXPECT_FALSE(spells::immuneToElementDamage(*unit, other)) << creature;
	}
}

TEST_F(ResistanceCreatureGrantsTest, TheFireFamilyIsImmuneToFireDamageOnlyAndHoldsFifteenMagicResistance)
{
	for(const auto * creature : {"core:fireElemental", "core:energyElemental", "core:firebird", "core:phoenix",
		"core:efreet", "core:efreetSultan"})
	{
		const auto * unit = place(creature);
		ASSERT_NE(unit, nullptr) << creature;
		EXPECT_FALSE(unit->hasBonusOfType(BonusType::SPELL_SCHOOL_IMMUNITY)) << creature;
		EXPECT_EQ(resistance::shownMagicResistance(*battle(), *unit), std::optional<int32_t>(1500)) << creature;
		// No per-spell immunity is left: the Fire damage spells reach them and
		// their element deals nothing, while Armageddon, which carries no element,
		// deals its damage reduced by Magic Resistance.
		for(const auto spell : {SpellID::FIREBALL, SpellID::INFERNO, SpellID::ARMAGEDDON})
			EXPECT_TRUE(receptive(SpellID(spell), *unit)) << creature << " " << SpellID(spell).toSpell()->getJsonKey();
		EXPECT_TRUE(spells::immuneToElementDamage(*unit, SpellID(SpellID::FIREBALL).toSpell()->getDamageElement())) << creature;
		EXPECT_FALSE(spells::immuneToElementDamage(*unit, SpellID(SpellID::ARMAGEDDON).toSpell()->getDamageElement())) << creature;
		// Hostile effects of the Fire school reach them like anyone else.
		EXPECT_TRUE(receptive(SpellID(SpellID::CURSE), *unit)) << creature;
		// Burn, Hellforge and the other Fire abilities still pass them by.
		EXPECT_TRUE(newHorizonsMagicalAbilityDamage::fireImmune(*unit)) << creature;
	}
}

TEST_F(ResistanceCreatureGrantsTest, ClancysUnicornsGiveTheirAuraTwentyFive)
{
	const auto * unicorn = addStack(BattleSide::DEFENDER, creatureByName("core:unicorn"), BattleHex(5, 8), 1);
	const auto * pikemen = addStack(BattleSide::DEFENDER, creatureByName("core:pikeman"), BattleHex(5, 7), 1);
	ASSERT_NE(unicorn, nullptr);
	ASSERT_NE(pikemen, nullptr);
	ASSERT_TRUE(vstd::contains(battle()->battleAdjacentUnits(pikemen), unicorn));
	EXPECT_EQ(resistance::shownMagicResistance(*battle(), *pikemen), std::optional<int32_t>(1500));
	// Unicorn Sanctuary: +10 to the aura of this hero's Unicorns.
	Bonus sanctuary(BonusDuration::PERMANENT, BonusType::SPELL_RESISTANCE_AURA, BonusSource::HERO_SPECIAL, 10,
		BonusSourceID(HeroTypeID(HeroTypeID::decode("core:clancy"))));
	sanctuary.valType = BonusValueType::ADDITIVE_VALUE;
	battle()->addUnitBonus(unicorn->unitId(), {sanctuary});
	EXPECT_EQ(resistance::shownMagicResistance(*battle(), *pikemen), std::optional<int32_t>(2500));
	// The bearer is not covered by its own aura.
	EXPECT_EQ(resistance::shownMagicResistance(*battle(), *unicorn), std::optional<int32_t>(0));
}

TEST_F(ResistanceCreatureGrantsTest, BrittleShrinksWithTheMagicResistanceOfItsTarget)
{
	const auto * pikemen = place("core:pikeman");
	const auto * stoneShell = place("core:ironGolem");
	const auto * gilded = place("core:goldGolem");
	ASSERT_TRUE(pikemen && stoneShell && gilded);
	const auto owner = attackerSideHero->getOwner();
	// 15% extra physical damage, held in permille: 0, 40 and 50 Magic Resistance.
	EXPECT_EQ(spells::resistedMarkPercent(*battle(), *pikemen, owner, "brittle", 150), 150);
	EXPECT_EQ(spells::resistedMarkPercent(*battle(), *stoneShell, owner, "brittle", 150), 90);
	EXPECT_EQ(spells::resistedMarkPercent(*battle(), *gilded, owner, "brittle", 150), 75);
	// A friendly mark is not a hostile effect.
	EXPECT_EQ(spells::resistedMarkPercent(*battle(), *gilded, battle()->battleGetOwner(gilded), "brittle", 150), 150);
}

TEST_F(ResistanceCreatureGrantsTest, NoElementalFamilyKeepsAPerSpellImmunity)
{
	for(const auto * creature : {"core:airElemental", "core:stormElemental", "core:waterElemental", "core:iceElemental",
		"core:fireElemental", "core:energyElemental", "core:earthElemental", "core:magmaElemental",
		"core:firebird", "core:phoenix", "core:efreet", "core:efreetSultan"})
	{
		const auto * unit = place(creature);
		ASSERT_NE(unit, nullptr) << creature;
		EXPECT_FALSE(unit->hasBonusOfType(BonusType::SPELL_IMMUNITY)) << creature;
	}
	EXPECT_TRUE(receptive(SpellID(SpellID::METEOR_SHOWER), *place("core:stormElemental")));
	EXPECT_TRUE(receptive(SpellID(SpellID::LIGHTNING_BOLT), *place("core:magmaElemental")));
	EXPECT_TRUE(receptive(SpellID(SpellID::FROST_RING), *place("core:iceElemental")));
}

TEST_F(ResistanceCreatureGrantsTest, FireballOnAFireElementalDealsNothingToItButHurtsItsNeighbours)
{
	const int centre = 6 * GameConstants::BFIELD_WIDTH + 8;
	const auto * elemental = addStack(BattleSide::DEFENDER, creatureByName("core:fireElemental"), BattleHex(centre), 10);
	ASSERT_NE(elemental, nullptr);
	const auto * fireball = SpellID(SpellID::FIREBALL).toSpell();
	// Alone under the blast: the projection the AI and the hover read is zero.
	EXPECT_EQ(battle()->getSpellEffectValue(fireball, attackerSideHero, spells::Mode::HERO, BattleHex(centre))->hpDelta, 0);
	const auto * pikemen = addStack(BattleSide::DEFENDER, creatureByName("core:pikeman"), BattleHex(centre + 1), 10);
	ASSERT_NE(pikemen, nullptr);
	EXPECT_LT(battle()->getSpellEffectValue(fireball, attackerSideHero, spells::Mode::HERO, BattleHex(centre))->hpDelta, 0);
}
