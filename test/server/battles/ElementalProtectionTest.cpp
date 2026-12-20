/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "ResistanceHostileEffectsFixture.h"

#include "../../../lib/battle/resistance/ResistanceBonusBridge.h"
#include "../../../lib/battle/resistance/ResistanceCollect.h"
#include "../../../lib/spells/ISpellMechanics.h"
#include "../../../lib/spells/ElementalResistanceRows.h"
#include "../../../lib/spells/IncomingMagicalDamage.h"
#include "../../../lib/spells/MassSpellForecast.h"
#include "../../../lib/spells/NewHorizonsMagic.h"

// Element protection under the Resistance rules: a protection against an
// element is a resistance against that element's damage alone, and of it and
// the Magic Resistance only the highest counts; immunity and weakness stay apart. Armageddon deals Fire damage and
// pierces immunities: an immune stack meets the cap instead.

class ElementalProtectionTest : public ResistanceHostileEffectsTest
{
protected:
	CStack * cabir = nullptr;

	void prepareCabir(int32_t count = 1000)
	{
		equipCaster = [](CGHeroInstance & hero)
		{
			for(const auto spell : {SpellID::ICE_BOLT, SpellID::ARMAGEDDON, SpellID::MAGIC_ARROW})
				hero.addSpellToSpellbook(spell);
		};
		prepare(SpellID::FIREBALL, 0);
		cabir = addStack(BattleSide::DEFENDER, creatureByName("core:gremlin"), BattleHex(5, 5), count);
		ASSERT_NE(cabir, nullptr);
	}

	/// Damage of a raw 1000 of this spell on the unit, through the one Magic Resistance seam.
	int64_t dealtOf(SpellID spellId, const CStack & unit, int32_t * used = nullptr) const
	{
		const auto * spell = spellId.toSpell();
		auto hit = resistance::magicHitFor(*battle(), *spell, attackerSideHero, spells::Mode::HERO, unit);
		EXPECT_TRUE(hit.has_value());
		if(!hit)
			return -1;
		if(used)
			*used = hit->usedBasisPoints;
		return spell->adjustRawDamage(attackerSideHero, &unit, 1000, 0, 0, 100, false, false, false, 0, {}, &*hit);
	}

	void grantMagicResistance(CStack & unit, int32_t basisPoints) const
	{
		unit.addNewBonus(std::make_shared<Bonus>(BonusDuration::PERMANENT, BonusType::RESISTANCE, BonusSource::OTHER,
			basisPoints, BonusSourceID(), resistance::subtypeFor(resistance::Kind::MAGIC)));
	}

	static constexpr int32_t CAP = resistance::EFFECTIVE_CAP_BASIS_POINTS;

	/// Armageddon's raw 1000 on a stack whose Magic Resistance (its element
	/// protection included) is this, from the spell's own penetration in data.
	/// A pierced immunity counts as the cap.
	static int64_t armageddonOn(int32_t magicResistanceBasisPoints, bool refusesPenetration = false)
	{
		const int64_t penetration = refusesPenetration ? 0
			: int64_t{SpellID(SpellID::ARMAGEDDON).toSpell()->getMagicPenetration()} * 100;
		const auto capped = std::min<int64_t>(magicResistanceBasisPoints, CAP);
		return resistance::applyToDamage(1000, static_cast<int32_t>(std::max<int64_t>(0, capped - penetration)));
	}

	int32_t shownOf(const CStack & unit) const
	{
		return resistance::shownMagicResistance(*battle(), unit).value_or(0);
	}

	bool armageddonReaches(const CStack & unit) const
	{
		const auto * spell = SpellID(SpellID::ARMAGEDDON).toSpell();
		spells::BattleCast cast(battle(), attackerSideHero, spells::Mode::HERO, spell);
		return spell->battleMechanics(&cast)->isReceptive(&unit);
	}

	/// The marker every Paradox Shield (Shield of Chaos) leaves: it refuses penetration.
	static void giveParadoxShield(CStack & unit)
	{
		auto marker = std::make_shared<Bonus>(BonusDuration::PERMANENT, BonusType::PHYSICAL_DAMAGE_REDUCTION_BASIS_POINTS,
			BonusSource::SPELL_EFFECT, 1, BonusSourceID(SpellID(SpellID::decode("new-horizons:shieldOfChaos"))));
		marker->stacking = std::string(resistance::PARADOX_SHIELD_STACKING);
		unit.addNewBonus(marker);
	}

	static const elementalResistance::Row & rowOf(const std::array<elementalResistance::Row, 4> & rows, SpellDamageElement element)
	{
		return *std::find_if(rows.begin(), rows.end(), [element](const auto & row) { return row.element == element; });
	}
};

TEST_F(ElementalProtectionTest, CabirFireDamageMeetsHalfMagicResistanceAndStaysHalvedWithMore)
{
	ASSERT_NO_FATAL_FAILURE(prepareCabir());
	int32_t used = -1;
	EXPECT_EQ(dealtOf(SpellID::FIREBALL, *plain), 1000);
	EXPECT_EQ(dealtOf(SpellID::FIREBALL, *cabir, &used), 500);
	EXPECT_EQ(used, 5000);
	// Armageddon meets the Fire protection like any Fire spell.
	EXPECT_EQ(dealtOf(SpellID::ARMAGEDDON, *cabir), armageddonOn(5000));
	// Damage of no element meets the plain Magic Resistance.
	EXPECT_EQ(dealtOf(SpellID::MAGIC_ARROW, *cabir, &used), 1000);
	EXPECT_EQ(used, 0);

	// +15 from an artifact: the highest of 15 and 50 counts, still half.
	grantMagicResistance(*cabir, 1500);
	EXPECT_EQ(dealtOf(SpellID::FIREBALL, *cabir, &used), 500);
	EXPECT_EQ(used, 5000);
	EXPECT_EQ(dealtOf(SpellID::MAGIC_ARROW, *cabir), 850);
	// The value the creature displays is its Magic Resistance alone.
	EXPECT_EQ(resistance::shownMagicResistance(*battle(), *cabir), std::optional<int32_t>(1500));
}

TEST_F(ElementalProtectionTest, OnlyTheHighestResistanceCountsNeverTheSum)
{
	ASSERT_NO_FATAL_FAILURE(prepareCabir());
	// Fire protection 25 and Magic Resistance 15: 25 against Fire, not 40.
	plain->addNewBonus(std::make_shared<Bonus>(BonusDuration::PERMANENT, BonusType::ELEMENTAL_SPELL_DAMAGE_RECEIVED,
		BonusSource::OTHER, -25, BonusSourceID(), BonusSubtypeID(BonusCustomSubtype(static_cast<int32_t>(SpellDamageElement::FIRE)))));
	grantMagicResistance(*plain, 1500);
	int32_t used = -1;
	EXPECT_EQ(dealtOf(SpellID::FIREBALL, *plain, &used), 750);
	EXPECT_EQ(used, 2500);
	EXPECT_EQ(dealtOf(SpellID::MAGIC_ARROW, *plain, &used), 850);
	EXPECT_EQ(used, 1500);
	// A higher Magic Resistance wins over the protection.
	grantMagicResistance(*plain, 2000);
	EXPECT_EQ(dealtOf(SpellID::FIREBALL, *plain, &used), 650);
	EXPECT_EQ(used, 3500);
	// The breakdown names the protection only when it is the one that counts.
	const auto * fireball = SpellID(SpellID::FIREBALL).toSpell();
	auto hit = resistance::magicHitFor(*battle(), *fireball, attackerSideHero, spells::Mode::HERO, *cabir);
	ASSERT_TRUE(hit.has_value());
	const auto breakdown = resistance::forMagicHit(battle()->getBattle()->getMagicRules(), hit->hit);
	ASSERT_TRUE(breakdown.has_value());
	EXPECT_EQ(breakdown->usedBasisPoints, 5000);
	EXPECT_EQ(breakdown->effectiveBasisPoints, 5000);
}

TEST_F(ElementalProtectionTest, CabirTakesAQuarterMoreWaterDamage)
{
	ASSERT_NO_FATAL_FAILURE(prepareCabir());
	EXPECT_EQ(dealtOf(SpellID::ICE_BOLT, *plain), 1000);
	EXPECT_EQ(dealtOf(SpellID::ICE_BOLT, *cabir), 1250);
	// A weakness is not Resistance: Magic Resistance reduces, the weakness raises.
	grantMagicResistance(*cabir, 2000);
	EXPECT_EQ(dealtOf(SpellID::ICE_BOLT, *cabir), 1000);
}

TEST_F(ElementalProtectionTest, CabirFireballForecastIsWhatLands)
{
	ASSERT_NO_FATAL_FAILURE(prepareCabir());
	const auto * fireball = SpellID(SpellID::FIREBALL).toSpell();
	const auto forecast = battle()->getSpellEffectValue(fireball, attackerSideHero, spells::Mode::HERO, cabir->getPosition());
	const auto plainForecast = battle()->getSpellEffectValue(fireball, attackerSideHero, spells::Mode::HERO, plain->getPosition());
	ASSERT_NE(forecast, nullptr);
	ASSERT_NE(plainForecast, nullptr);
	ASSERT_LT(plainForecast->hpDelta, 0);
	EXPECT_EQ(-forecast->hpDelta, resistance::applyToDamage(-plainForecast->hpDelta, 5000));
	const auto before = cabir->getAvailableHealth();
	ASSERT_TRUE(castOn(attackerSideHero, SpellID::FIREBALL, cabir));
	EXPECT_EQ(before - cabir->getAvailableHealth(), -forecast->hpDelta);
}

TEST_F(ElementalProtectionTest, ArmageddonMeetsTheFireFamilyAtTheCapAndHurtsTheWeakMore)
{
	ASSERT_NO_FATAL_FAILURE(prepareCabir());
	const auto * efreet = addStack(BattleSide::DEFENDER, creatureByName("core:efreet"), BattleHex(3, 9), 10);
	const auto * phoenix = addStack(BattleSide::DEFENDER, creatureByName("core:phoenix"), BattleHex(3, 3), 10);
	const auto * water = addStack(BattleSide::DEFENDER, creatureByName("core:waterElemental"), BattleHex(9, 9), 10);
	ASSERT_NE(efreet, nullptr);
	ASSERT_NE(phoenix, nullptr);
	ASSERT_NE(water, nullptr);
	EXPECT_EQ(SpellID(SpellID::ARMAGEDDON).toSpell()->getDamageElement(), SpellDamageElement::FIRE);
	EXPECT_TRUE(SpellID(SpellID::ARMAGEDDON).toSpell()->piercesImmunities());
	// Its description opens with its traits.
	const auto text = newHorizonsMagic::spellDescriptionForHero(attackerSideHero, SpellID(SpellID::ARMAGEDDON).toSpell(), 3);
	EXPECT_EQ(text.rfind("Pierces Immunities.", 0), 0u) << text;
	EXPECT_EQ(text.find("Magic Penetration ("), std::string::npos) << text;
	// Immunity to Fire does not stop it; Magic Resistance and a weakness to Fire still count.
	EXPECT_EQ(dealtOf(SpellID::ARMAGEDDON, *efreet), armageddonOn(CAP));
	EXPECT_EQ(dealtOf(SpellID::ARMAGEDDON, *phoenix), armageddonOn(CAP));
	EXPECT_GT(dealtOf(SpellID::ARMAGEDDON, *efreet), 0);
	EXPECT_EQ(dealtOf(SpellID::ARMAGEDDON, *water), 2 * armageddonOn(shownOf(*water)));
	// Fireball has no such traits: the Fire family stays immune to it.
	EXPECT_EQ(dealtOf(SpellID::FIREBALL, *efreet), 0);
}

TEST_F(ElementalProtectionTest, ArmageddonPiercesDragonGolemAndElementalImmunities)
{
	ASSERT_NO_FATAL_FAILURE(prepareCabir());
	auto * dragon = addStack(BattleSide::DEFENDER, creatureByName("core:blackDragon"), BattleHex(3, 9), 5);
	auto * golem = addStack(BattleSide::DEFENDER, creatureByName("core:goldGolem"), BattleHex(3, 3), 10);
	auto * fire = addStack(BattleSide::DEFENDER, creatureByName("core:fireElemental"), BattleHex(9, 9), 10);
	ASSERT_NE(dragon, nullptr);
	ASSERT_NE(golem, nullptr);
	ASSERT_NE(fire, nullptr);
	const auto * fireball = SpellID(SpellID::FIREBALL).toSpell();
	spells::BattleCast fireballCast(battle(), attackerSideHero, spells::Mode::HERO, fireball);
	EXPECT_FALSE(fireball->battleMechanics(&fireballCast)->isReceptive(dragon));
	// The Fire Elemental can be aimed at by Fireball and takes nothing from it.
	EXPECT_EQ(dealtOf(SpellID::FIREBALL, *fire), 0);
	for(const auto * unit : {dragon, golem, fire})
		EXPECT_TRUE(armageddonReaches(*unit)) << unit->unitType()->getJsonKey();
	// The dragon's level immunity and the elemental's Fire immunity are
	// pierced; the golem is not immune to a level-5 spell, only resistant.
	EXPECT_EQ(dealtOf(SpellID::ARMAGEDDON, *dragon), armageddonOn(CAP));
	EXPECT_EQ(dealtOf(SpellID::ARMAGEDDON, *fire), armageddonOn(CAP));
	EXPECT_EQ(dealtOf(SpellID::ARMAGEDDON, *golem), armageddonOn(shownOf(*golem)));
	EXPECT_EQ(dealtOf(SpellID::ARMAGEDDON, *plain), armageddonOn(0));

	// The cast lands what the projection shows, on every one of them.
	const auto * armageddon = SpellID(SpellID::ARMAGEDDON).toSpell();
	const auto forecast = massSpellForecast(*battle(), *armageddon, *attackerSideHero, spells::Mode::HERO, BattleSide::ATTACKER);
	ASSERT_TRUE(forecast.has_value());
	int64_t before = 0;
	for(const auto * unit : battle()->battleGetAllUnits())
		if(unit->unitSide() == BattleSide::DEFENDER)
			before += unit->getAvailableHealth();
	const auto dragonBefore = dragon->getAvailableHealth();
	const auto fireBefore = fire->getAvailableHealth();
	ASSERT_TRUE(castAgainAt(SpellID::ARMAGEDDON, spells::Target{}));
	int64_t after = 0;
	for(const auto * unit : battle()->battleGetAllUnits())
		if(unit->unitSide() == BattleSide::DEFENDER)
			after += unit->getAvailableHealth();
	EXPECT_EQ(before - after, forecast->enemyDamage);
	EXPECT_LT(dragon->getAvailableHealth(), dragonBefore);
	EXPECT_LT(fire->getAvailableHealth(), fireBefore);
}

TEST_F(ElementalProtectionTest, AParadoxShieldKeepsItsMagicResistanceAgainstArmageddon)
{
	ASSERT_NO_FATAL_FAILURE(prepareCabir());
	grantMagicResistance(*plain, 2000);
	EXPECT_EQ(dealtOf(SpellID::ARMAGEDDON, *plain), armageddonOn(2000));
	giveParadoxShield(*plain);
	giveParadoxShield(*cabir);
	EXPECT_EQ(dealtOf(SpellID::ARMAGEDDON, *plain), armageddonOn(2000, true));
	EXPECT_EQ(armageddonOn(2000, true), 800);
	// The shielded Cabir keeps its Fire protection as Magic Resistance.
	EXPECT_EQ(dealtOf(SpellID::ARMAGEDDON, *cabir), armageddonOn(5000, true));
}

TEST_F(ElementalProtectionTest, PanelRowsShowProtectionImmunityAndWeakness)
{
	ASSERT_NO_FATAL_FAILURE(prepareCabir());
	using elementalResistance::Standing;
	const auto rowsOf = [this](const char * name) { return elementalResistance::rowsFor(*creatureByName(name).toCreature()); };
	const auto cabirRows = rowsOf("core:gremlin");
	EXPECT_EQ(cabirRows[0].element, SpellDamageElement::WATER);
	EXPECT_EQ(cabirRows[3].element, SpellDamageElement::EARTH);
	EXPECT_EQ(rowOf(cabirRows, SpellDamageElement::FIRE).standing, Standing::PROTECTION);
	EXPECT_EQ(rowOf(cabirRows, SpellDamageElement::FIRE).percent, 50);
	EXPECT_EQ(rowOf(cabirRows, SpellDamageElement::WATER).standing, Standing::WEAKNESS);
	EXPECT_EQ(rowOf(cabirRows, SpellDamageElement::WATER).percent, 25);
	EXPECT_TRUE(rowOf(cabirRows, SpellDamageElement::WATER).weakSpells.empty());
	EXPECT_EQ(rowOf(cabirRows, SpellDamageElement::AIR).standing, Standing::NONE);

	const auto fire = rowsOf("core:fireElemental");
	EXPECT_EQ(rowOf(fire, SpellDamageElement::FIRE).standing, Standing::IMMUNE);
	EXPECT_EQ(rowOf(fire, SpellDamageElement::WATER).standing, Standing::WEAKNESS);
	EXPECT_EQ(rowOf(fire, SpellDamageElement::WATER).percent, 100);
	EXPECT_FALSE(rowOf(fire, SpellDamageElement::WATER).weakSpells.empty());
	EXPECT_EQ(rowOf(fire, SpellDamageElement::EARTH).standing, Standing::NONE);

	// The Storm Elemental's weakness to Armageddon alone is not a Fire weakness.
	const auto storm = rowsOf("core:stormElemental");
	EXPECT_EQ(rowOf(storm, SpellDamageElement::EARTH).standing, Standing::IMMUNE);
	EXPECT_EQ(rowOf(storm, SpellDamageElement::AIR).standing, Standing::WEAKNESS);
	EXPECT_EQ(rowOf(storm, SpellDamageElement::FIRE).standing, Standing::NONE);

	for(const auto & row : rowsOf("core:pikeman"))
		EXPECT_EQ(row.standing, Standing::NONE);
}

// The seam rule for any spell that pierces immunities, independent of
// Armageddon's own penetration: an immune target meets the cap less the
// penetration; a merely resistant one meets its own Magic Resistance.
class PiercedImmunitySeamTest : public ElementalProtectionTest
{
protected:
	resistance::MagicHit piercing(const CStack & target, int32_t level, SpellDamageElement element) const
	{
		resistance::MagicHit hit;
		hit.target = &target;
		hit.origin = resistance::MagicOrigin::HERO_SPELL;
		hit.spellLevel = level;
		hit.element = element;
		hit.piercesImmunities = true;
		hit.passesGrounding = true;
		return hit;
	}

	int32_t usedOf(const resistance::MagicHit & hit) const
	{
		return resistance::usedForMagicHit(battle()->getBattle()->getMagicRules(), hit).value_or(-1);
	}
};

TEST_F(PiercedImmunitySeamTest, AnImmuneTargetMeetsTheCapAndAResistantOneItsOwn)
{
	ASSERT_NO_FATAL_FAILURE(prepareCabir());
	auto * dragon = addStack(BattleSide::DEFENDER, creatureByName("core:blackDragon"), BattleHex(3, 9), 5);
	auto * fire = addStack(BattleSide::DEFENDER, creatureByName("core:fireElemental"), BattleHex(3, 3), 10);
	auto * dwarf = addStack(BattleSide::DEFENDER, creatureByName("core:battleDwarf"), BattleHex(9, 9), 10);
	ASSERT_NE(dragon, nullptr);
	ASSERT_NE(fire, nullptr);
	ASSERT_NE(dwarf, nullptr);

	const auto dragonHit = piercing(*dragon, 5, SpellDamageElement::NONE);
	EXPECT_TRUE(resistance::piercesAnImmunity(dragonHit));
	EXPECT_EQ(usedOf(dragonHit), CAP);
	// Fire damage on the Fire Elemental: the cap, not its own 15.
	const auto fireHit = piercing(*fire, 1, SpellDamageElement::FIRE);
	EXPECT_TRUE(resistance::piercesAnImmunity(fireHit));
	EXPECT_EQ(usedOf(fireHit), CAP);
	EXPECT_NE(shownOf(*fire), CAP);
	// Damage of another element finds no immunity: its own Magic Resistance.
	EXPECT_EQ(usedOf(piercing(*fire, 1, SpellDamageElement::WATER)), shownOf(*fire));
	// A Battle Dwarf has no immunity to pierce: its 35 stays.
	const auto dwarfHit = piercing(*dwarf, 1, SpellDamageElement::NONE);
	EXPECT_FALSE(resistance::piercesAnImmunity(dwarfHit));
	EXPECT_EQ(usedOf(dwarfHit), shownOf(*dwarf));
	EXPECT_GT(shownOf(*dwarf), 0);
	// Without the trait the dragon's immunity is not a Magic Resistance at all.
	auto plainHit = dragonHit;
	plainHit.piercesImmunities = false;
	EXPECT_FALSE(resistance::piercesAnImmunity(plainHit));
}

TEST_F(PiercedImmunitySeamTest, PenetrationLowersThePiercedCapUnlessRefused)
{
	ASSERT_NO_FATAL_FAILURE(prepareCabir());
	auto * dragon = addStack(BattleSide::DEFENDER, creatureByName("core:blackDragon"), BattleHex(3, 9), 5);
	ASSERT_NE(dragon, nullptr);
	const auto rules = resistance::Rules::fromCapturedRules(battle()->getBattle()->getMagicRules());
	ASSERT_GT(rules.penetrationCapBasisPoints, 0);
	// The hero's 25 points are limited by the rules' cap on what a dealer adds.
	auto hit = piercing(*dragon, 5, SpellDamageElement::NONE);
	hit.penetrationOfTheHitBasisPoints = 2500;
	EXPECT_EQ(usedOf(hit), CAP - std::min(2500, rules.penetrationCapBasisPoints));
	// The spell's own penetration adds beyond that cap.
	hit.spellPenetrationBasisPoints = 1000;
	EXPECT_EQ(usedOf(hit), std::max(0, CAP - std::min(2500, rules.penetrationCapBasisPoints) - 1000));
	// A target that refuses penetration keeps the whole cap.
	giveParadoxShield(*dragon);
	EXPECT_EQ(usedOf(hit), CAP);
}
