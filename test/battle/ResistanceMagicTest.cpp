/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "ResistanceTestRules.h"

#include "../mock/mock_BonusBearer.h"
#include "../../lib/battle/resistance/ResistanceMagic.h"
#include "../../lib/battle/resistance/ResistanceMagicBridge.h"
#include "../../lib/battle/resistance/ResistanceMath.h"
#include "../../lib/spells/MagicHitForCast.h"

// The resolver of a magical hit under the Resistance rules, on plain bonus
// bearers: sum, cap, penetration and its cap, bypass, Spell Grounding and the
// bridge from the older magical protection bonuses. Needs no game data.

namespace
{
std::shared_ptr<Bonus> magicTestBonus(BonusType type, int32_t value, BonusSubtypeID subtype = BonusSubtypeID(),
	BonusValueType valueType = BonusValueType::ADDITIVE_VALUE)
{
	auto bonus = std::make_shared<Bonus>(BonusDuration::PERMANENT, type, BonusSource::OTHER, value, BonusSourceID(), subtype);
	bonus->valType = valueType;
	return bonus;
}

std::shared_ptr<Bonus> magicTestResistance(int32_t basisPoints)
{
	return magicTestBonus(BonusType::RESISTANCE, basisPoints, resistance::subtypeFor(resistance::Kind::MAGIC));
}

resistance::Rules magicTestRules(int32_t cap = 2500)
{
	resistance::Rules rules;
	rules.penetrationCapBasisPoints = cap;
	return rules;
}

resistance::MagicHit magicTestHit(const IBonusBearer & target, const IBonusBearer * dealer = nullptr)
{
	resistance::MagicHit hit;
	hit.target = &target;
	hit.dealer = dealer;
	return hit;
}
}

TEST(ResistanceMagicTest, SourcesAddUpAndOnlyTheResultIsCapped)
{
	BonusBearerMock target;
	EXPECT_EQ(resistance::usedForMagicHit(magicTestRules(), magicTestHit(target)), 0);
	target.addNewBonus(magicTestResistance(1500));
	EXPECT_EQ(resistance::usedForMagicHit(magicTestRules(), magicTestHit(target)), 1500);
	target.addNewBonus(magicTestResistance(2500));
	EXPECT_EQ(resistance::usedForMagicHit(magicTestRules(), magicTestHit(target)), 4000);
	target.addNewBonus(magicTestResistance(4000));
	EXPECT_EQ(resistance::usedForMagicHit(magicTestRules(), magicTestHit(target)), 5000);
	// Melee Resistance is another statistic.
	BonusBearerMock melee;
	melee.addNewBonus(magicTestBonus(BonusType::RESISTANCE, 3000, resistance::subtypeFor(resistance::Kind::MELEE)));
	EXPECT_EQ(resistance::usedForMagicHit(magicTestRules(), magicTestHit(melee)), 0);
	// The battlefield's rows count before the cap.
	auto withRows = magicTestHit(target);
	withRows.situationalBasisPoints = -4000;
	EXPECT_EQ(resistance::usedForMagicHit(magicTestRules(), withRows), 4000);
}

TEST(ResistanceMagicTest, PenetrationIsTakenAfterTheCapAndIsItselfCapped)
{
	BonusBearerMock target;
	target.addNewBonus(magicTestResistance(8000));
	BonusBearerMock dealer;
	dealer.addNewBonus(magicTestBonus(BonusType::RESISTANCE_PENETRATION, 1000, resistance::subtypeFor(resistance::Kind::MAGIC)));
	auto hit = magicTestHit(target, &dealer);
	EXPECT_EQ(resistance::usedForMagicHit(magicTestRules(), hit), 4000);
	hit.penetrationOfTheHitBasisPoints = 500;
	EXPECT_EQ(resistance::usedForMagicHit(magicTestRules(), hit), 3500);
	hit.penetrationOfTheHitBasisPoints = 9000;
	EXPECT_EQ(resistance::usedForMagicHit(magicTestRules(), hit), 2500);
	EXPECT_EQ(resistance::usedForMagicHit(magicTestRules(0), hit), 5000);
	// Penetration of another kind does not pierce Magic Resistance.
	BonusBearerMock archer;
	archer.addNewBonus(magicTestBonus(BonusType::RESISTANCE_PENETRATION, 2000, resistance::subtypeFor(resistance::Kind::RANGED)));
	EXPECT_EQ(resistance::usedForMagicHit(magicTestRules(), magicTestHit(target, &archer)), 5000);
	// It never makes a target vulnerable.
	BonusBearerMock bare;
	auto bareHit = magicTestHit(bare, &dealer);
	bareHit.penetrationOfTheHitBasisPoints = 2000;
	EXPECT_EQ(resistance::usedForMagicHit(magicTestRules(), bareHit), 0);
}

TEST(ResistanceMagicTest, AHitThatBypassesResistanceMeetsNoneWhateverTheCap)
{
	BonusBearerMock target;
	target.addNewBonus(magicTestResistance(5000));
	auto hit = magicTestHit(target);
	hit.bypassesResistance = true;
	EXPECT_EQ(resistance::usedForMagicHit(magicTestRules(0), hit), 0);
	EXPECT_EQ(resistance::usedForMagicHit(magicTestRules(), hit), 0);
}

TEST(ResistanceMagicTest, SpellGroundingStopsHeroSpellsUpToItsLevelOnly)
{
	BonusBearerMock target;
	target.addNewBonus(magicTestBonus(BonusType::SPELL_GROUNDING, 2));
	auto hit = magicTestHit(target);
	hit.origin = resistance::MagicOrigin::HERO_SPELL;
	for(const auto & [level, grounded] : {std::pair{1, true}, std::pair{2, true}, std::pair{3, false}, std::pair{0, false}})
	{
		hit.spellLevel = level;
		EXPECT_EQ(resistance::groundsMagicHit(hit), grounded) << level;
	}
	hit.spellLevel = 1;
	for(const auto origin : {resistance::MagicOrigin::CREATURE_SPELL, resistance::MagicOrigin::CREATURE_ABILITY, resistance::MagicOrigin::MAGIC_SHOT,
		resistance::MagicOrigin::PERIODIC, resistance::MagicOrigin::REFLECTED})
	{
		hit.origin = origin;
		EXPECT_FALSE(resistance::groundsMagicHit(hit)) << static_cast<int>(origin);
	}
	BonusBearerMock bare;
	auto bareHit = magicTestHit(bare);
	bareHit.origin = resistance::MagicOrigin::HERO_SPELL;
	bareHit.spellLevel = 1;
	EXPECT_FALSE(resistance::groundsMagicHit(bareHit));
}

TEST(ResistanceMagicTest, OfSeveralGroundingSourcesTheLargestAppliesNeverTheSum)
{
	BonusBearerMock target;
	target.addNewBonus(magicTestBonus(BonusType::SPELL_GROUNDING, 2));
	target.addNewBonus(magicTestBonus(BonusType::SPELL_GROUNDING, 1));
	ASSERT_EQ(target.valOfBonuses(BonusType::SPELL_GROUNDING), 3);
	auto hit = magicTestHit(target);
	hit.origin = resistance::MagicOrigin::HERO_SPELL;
	hit.spellLevel = 2;
	EXPECT_TRUE(resistance::groundsMagicHit(hit));
	hit.spellLevel = 3;
	EXPECT_FALSE(resistance::groundsMagicHit(hit));
	// Grounding does not depend on Resistance being bypassed.
	hit.spellLevel = 2;
	hit.bypassesResistance = true;
	EXPECT_TRUE(resistance::groundsMagicHit(hit));
	// Only a hit named to pass Grounding does, and it says nothing about Resistance.
	hit.passesGrounding = true;
	EXPECT_FALSE(resistance::groundsMagicHit(hit));
	hit.bypassesResistance = false;
	EXPECT_FALSE(resistance::groundsMagicHit(hit));
}

TEST(ResistanceMagicTest, TheOlderMagicalProtectionsAreBridgedWhenTheyCoverEverySchool)
{
	BonusBearerMock golem;
	golem.addNewBonus(magicTestBonus(BonusType::SPELL_DAMAGE_REDUCTION, 40, BonusSubtypeID(SpellSchool::ANY)));
	EXPECT_EQ(resistance::magicBridgedBasisPoints(golem), 4000);
	EXPECT_EQ(resistance::usedForMagicHit(magicTestRules(), magicTestHit(golem)), 4000);
	golem.addNewBonus(magicTestBonus(BonusType::SPELL_DAMAGE_REDUCTION_BASIS_POINTS, 750, BonusSubtypeID(SpellSchool::ANY)));
	EXPECT_EQ(resistance::magicBridgedBasisPoints(golem), 4750);
	golem.addNewBonus(magicTestResistance(1000));
	EXPECT_EQ(resistance::usedForMagicHit(magicTestRules(), magicTestHit(golem)), 5000);

	BonusBearerMock dwarf;
	dwarf.addNewBonus(magicTestBonus(BonusType::MAGIC_RESISTANCE, 25));
	EXPECT_EQ(resistance::usedForMagicHit(magicTestRules(), magicTestHit(dwarf)), 2500);

	// One school only is not one statistic for all magical damage.
	BonusBearerMock fireWarded;
	fireWarded.addNewBonus(magicTestBonus(BonusType::SPELL_DAMAGE_REDUCTION, 50, BonusSubtypeID(SpellSchool::FIRE)));
	EXPECT_EQ(resistance::magicBridgedBasisPoints(fireWarded), 0);
	EXPECT_FALSE(resistance::magicBridged(*magicTestBonus(BonusType::SPELL_DAMAGE_REDUCTION, 50, BonusSubtypeID(SpellSchool::FIRE))));

	// One bonus never gives more than the cap, a negative or percent-to-base one nothing.
	EXPECT_EQ(resistance::magicBridgedValue(*magicTestBonus(BonusType::SPELL_DAMAGE_REDUCTION, 100, BonusSubtypeID(SpellSchool::ANY))), 5000);
	EXPECT_EQ(resistance::magicBridgedValue(*magicTestBonus(BonusType::MAGIC_RESISTANCE, -10)), 0);
	EXPECT_EQ(resistance::magicBridgedValue(*magicTestBonus(BonusType::MAGIC_RESISTANCE, 10, BonusSubtypeID(), BonusValueType::PERCENT_TO_ALL)), 0);
	EXPECT_EQ(resistance::magicBridgedValue(*magicTestBonus(BonusType::GENERAL_DAMAGE_REDUCTION, 30)), 0);

	// Of the values that claim "the largest only" the largest counts once.
	BonusBearerMock screened;
	for(const int value : {1500, 3000, 2000})
		screened.addNewBonus(magicTestBonus(BonusType::SPELL_DAMAGE_REDUCTION_BASIS_POINTS, value, BonusSubtypeID(SpellSchool::ANY), BonusValueType::INDEPENDENT_MAX));
	screened.addNewBonus(magicTestBonus(BonusType::MAGIC_RESISTANCE, 10));
	EXPECT_EQ(resistance::magicBridgedBasisPoints(screened), 4000);
	std::vector<resistance::Source> sources;
	resistance::appendMagicBridgedSources(screened, sources);
	ASSERT_EQ(sources.size(), 2u);
	EXPECT_EQ(resistance::rawBasisPoints(sources), 4000);
}

TEST(ResistanceMagicTest, ApplyingAHitFillsTheRecordAndLeavesNoMinimumOfOne)
{
	JsonNode rules;
	rules["rulesetVersion"].Integer() = 3;
	resistanceRulesForTests::optIn(rules);
	BonusBearerMock target;
	target.addNewBonus(magicTestResistance(5000));
	target.addNewBonus(magicTestBonus(BonusType::SPELL_GROUNDING, 1));

	// Rules that do not opt in: nothing happens and the record says so.
	resistance::MagicHitRecord untouched;
	untouched.hit = magicTestHit(target);
	EXPECT_EQ(resistance::applyMagicHit(JsonNode(), untouched, 100), 100);
	EXPECT_EQ(untouched.usedBasisPoints, -1);
	EXPECT_EQ(untouched.prevented, 0);
	EXPECT_FALSE(resistance::usedForMagicHit(JsonNode(), untouched.hit).has_value());
	EXPECT_FALSE(resistance::forMagicHit(JsonNode(), untouched.hit).has_value());

	if(!resistance::rulesActive(rules))
		GTEST_SKIP() << "the minimal rules document is not an active ruleset here";
	resistance::MagicHitRecord record;
	record.hit = magicTestHit(target);
	// The remainder is rounded down, as resistance::applyToDamage does for every kind.
	EXPECT_EQ(resistance::applyMagicHit(rules, record, 101), 50);
	EXPECT_EQ(record.usedBasisPoints, 5000);
	EXPECT_EQ(record.prevented, 51);
	EXPECT_FALSE(record.grounded);
	EXPECT_EQ(resistance::applyMagicHit(rules, record, 1), 0);
	EXPECT_EQ(resistance::applyMagicHit(rules, record, 2), 1);
	EXPECT_EQ(resistance::applyMagicHit(rules, record, 0), 0);

	resistance::MagicHitRecord grounded;
	grounded.hit = magicTestHit(target);
	grounded.hit.origin = resistance::MagicOrigin::HERO_SPELL;
	grounded.hit.spellLevel = 1;
	EXPECT_EQ(resistance::applyMagicHit(rules, grounded, 300), 0);
	EXPECT_TRUE(grounded.grounded);
	EXPECT_EQ(grounded.prevented, 300);
	EXPECT_EQ(grounded.usedBasisPoints, 5000);

	// The explained breakdown and the value agree.
	BonusBearerMock dealer;
	dealer.addNewBonus(magicTestBonus(BonusType::RESISTANCE_PENETRATION, 1000, resistance::subtypeFor(resistance::Kind::MAGIC)));
	auto pierced = magicTestHit(target, &dealer);
	pierced.penetrationOfTheHitBasisPoints = 500;
	const auto breakdown = resistance::forMagicHit(rules, pierced);
	ASSERT_TRUE(breakdown.has_value());
	EXPECT_EQ(breakdown->effectiveBasisPoints, 5000);
	EXPECT_EQ(breakdown->usedBasisPoints, 3500);
	EXPECT_EQ(resistance::usedForMagicHit(rules, pierced), 3500);
	pierced.bypassesResistance = true;
	EXPECT_EQ(resistance::forMagicHit(rules, pierced)->usedBasisPoints, 0);
	EXPECT_EQ(resistance::usedForMagicHit(rules, pierced), 0);

	// With bridged, "largest only" and battlefield sources the two still agree.
	BonusBearerMock mixed;
	mixed.addNewBonus(magicTestResistance(500));
	mixed.addNewBonus(magicTestBonus(BonusType::MAGIC_RESISTANCE, 10));
	for(const int value : {700, 1200})
		mixed.addNewBonus(magicTestBonus(BonusType::SPELL_DAMAGE_REDUCTION_BASIS_POINTS, value, BonusSubtypeID(SpellSchool::ANY), BonusValueType::INDEPENDENT_MAX));
	for(const int64_t rows : {int64_t{0}, int64_t{800}, int64_t{-600}, int64_t{20000}, int64_t{-20000}})
	{
		auto hit = magicTestHit(mixed, &dealer);
		hit.situationalBasisPoints = rows;
		const auto explained = resistance::forMagicHit(rules, hit);
		ASSERT_TRUE(explained.has_value());
		EXPECT_EQ(explained->usedBasisPoints, resistance::usedForMagicHit(rules, hit)) << rows;
		EXPECT_EQ(explained->rawBasisPoints, 500 + 1000 + 1200 + rows) << rows;
	}
}

TEST(ResistanceMagicTest, AResolvedRecordIsAppliedAsItStandsAndAddsUpWhatItKeptOut)
{
	JsonNode rules;
	rules["rulesetVersion"].Integer() = 3;
	resistanceRulesForTests::optIn(rules);
	BonusBearerMock target;
	target.addNewBonus(magicTestResistance(3000));
	target.addNewBonus(magicTestBonus(BonusType::SPELL_GROUNDING, 2));

	// Without the rules there is no record, and a record nobody resolved changes nothing.
	EXPECT_FALSE(resistance::resolveMagicHit(JsonNode(), magicTestHit(target)).has_value());
	resistance::MagicHitRecord unresolved;
	unresolved.hit = magicTestHit(target);
	EXPECT_EQ(resistance::applyResolvedMagicHit(unresolved, 100), 100);
	EXPECT_EQ(unresolved.prevented, 0);

	if(!resistance::rulesActive(rules))
		GTEST_SKIP() << "the minimal rules document is not an active ruleset here";
	// The seam resolves once per recipient and applies the record to the damage it has by then.
	auto record = resistance::resolveMagicHit(rules, magicTestHit(target));
	ASSERT_TRUE(record.has_value());
	EXPECT_EQ(record->usedBasisPoints, 3000);
	EXPECT_FALSE(record->grounded);
	EXPECT_EQ(record->prevented, 0);
	EXPECT_EQ(resistance::applyResolvedMagicHit(*record, 100), 70);
	EXPECT_EQ(resistance::applyResolvedMagicHit(*record, 10), 7);
	EXPECT_EQ(record->prevented, 33);
	// The same answer as resolving and applying in one call.
	resistance::MagicHitRecord whole;
	whole.hit = magicTestHit(target);
	EXPECT_EQ(resistance::applyMagicHit(rules, whole, 100), 70);
	EXPECT_EQ(whole.usedBasisPoints, record->usedBasisPoints);

	// Grounding is decided when the hit is resolved: a hero spell of a grounded level deals nothing.
	auto heroSpell = magicTestHit(target);
	heroSpell.origin = resistance::MagicOrigin::HERO_SPELL;
	heroSpell.spellLevel = 2;
	auto grounded = resistance::resolveMagicHit(rules, heroSpell);
	ASSERT_TRUE(grounded.has_value());
	EXPECT_TRUE(grounded->grounded);
	EXPECT_EQ(resistance::applyResolvedMagicHit(*grounded, 500), 0);
	EXPECT_EQ(grounded->prevented, 500);
	heroSpell.spellLevel = 3;
	EXPECT_FALSE(resistance::resolveMagicHit(rules, heroSpell)->grounded);
	// A full bypass leaves the damage and still grounds.
	heroSpell.spellLevel = 2;
	heroSpell.bypassesResistance = true;
	auto bypassing = resistance::resolveMagicHit(rules, heroSpell);
	EXPECT_EQ(bypassing->usedBasisPoints, 0);
	EXPECT_TRUE(bypassing->grounded);
	heroSpell.spellLevel = 3;
	auto open = resistance::resolveMagicHit(rules, heroSpell);
	EXPECT_EQ(resistance::applyResolvedMagicHit(*open, 500), 500);
}

TEST(ResistanceMagicTest, OnlyAHeroSpellIsGroundedWhateverElseReturnsOrPassesOnDamage)
{
	BonusBearerMock target;
	target.addNewBonus(magicTestBonus(BonusType::SPELL_GROUNDING, 5));
	auto hit = magicTestHit(target);
	hit.spellLevel = 2;
	for(const auto origin : {resistance::MagicOrigin::CREATURE_SPELL, resistance::MagicOrigin::CREATURE_ABILITY, resistance::MagicOrigin::MAGIC_SHOT,
		resistance::MagicOrigin::PERIODIC, resistance::MagicOrigin::REFLECTED, resistance::MagicOrigin::TRANSFERRED})
	{
		hit.origin = origin;
		EXPECT_FALSE(resistance::groundsMagicHit(hit)) << static_cast<int>(origin);
	}
	hit.origin = resistance::MagicOrigin::HERO_SPELL;
	EXPECT_TRUE(resistance::groundsMagicHit(hit));
}

TEST(ResistanceMagicTest, DelayedDamageIsAHeroSpellOnlyWhenItsEffectRecordedAHeroCast)
{
	JsonNode byHero;
	byHero["sourceHeroCasterId"].Integer() = 7;
	JsonNode byScript;
	byScript["sourceHeroCasterId"].Float() = 7;
	JsonNode byNobody;
	byNobody["penetrations"].Vector().emplace_back(20);
	JsonNode malformed;
	malformed["sourceHeroCasterId"].String() = "7";
	EXPECT_TRUE(resistance::leftByHeroCast(&byHero));
	EXPECT_TRUE(resistance::leftByHeroCast(&byScript));
	EXPECT_FALSE(resistance::leftByHeroCast(&byNobody));
	EXPECT_FALSE(resistance::leftByHeroCast(&malformed));
	const JsonNode empty;
	EXPECT_FALSE(resistance::leftByHeroCast(&empty));
	EXPECT_FALSE(resistance::leftByHeroCast(nullptr));
}

TEST(ResistanceMagicTest, TheShownMagicResistanceIsWhatAHitWithoutPenetrationMeets)
{
	JsonNode rules;
	rules["rulesetVersion"].Integer() = 3;
	resistanceRulesForTests::optIn(rules);
	BonusBearerMock target;
	target.addNewBonus(magicTestResistance(3000));
	EXPECT_FALSE(resistance::shownMagicResistance(JsonNode(), target).has_value());
	if(!resistance::rulesActive(rules))
		GTEST_SKIP() << "the minimal rules document is not an active ruleset here";
	EXPECT_EQ(resistance::shownMagicResistance(rules, target), std::optional<int32_t>(3000));
	EXPECT_EQ(resistance::shownMagicResistance(rules, target, 1000), std::optional<int32_t>(4000));
	EXPECT_EQ(resistance::shownMagicResistance(rules, target, 9000), std::optional<int32_t>(5000));
}
