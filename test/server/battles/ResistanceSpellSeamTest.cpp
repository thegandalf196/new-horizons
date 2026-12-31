/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "../../battle/ResistanceTestRules.h"

#include "BattleTestFixture.h"

#include "../../../lib/IGameSettings.h"
#include "../../../lib/battle/resistance/ResistanceCollect.h"
#include "../../../lib/battle/resistance/ResistanceMagicSources.h"
#include "../../../lib/battle/resistance/ResistanceMath.h"
#include "../../../lib/bonuses/Bonus.h"
#include "../../../lib/bonuses/BonusCustomTypes.h"
#include "../../../lib/mapping/CMap.h"
#include "../../../lib/spells/CSpell.h"
#include "../../../lib/spells/CSpellHandler.h"
#include "../../../lib/spells/ISpellMechanics.h"
#include "../../../lib/spells/MagicHitForCast.h"

// The spell seam under the Resistance rules: a hero's spell damage meets the
// target's Magic Resistance once, through resistance::magicHitFor(), and the
// number the forecast, the AI and the applied effect all read
// (Mechanics::adjustEffectValue) is the unprotected number less that share.
// Without the rules magicHitFor() answers nothing and the older fold runs.

class ResistanceSpellSeamTest : public BattleTestFixture, public testing::WithParamInterface<bool>
{
protected:
	CStack * plain = nullptr;
	CStack * protectedStack = nullptr;
	const CStack * grounded = nullptr;

	void mapLoaded(CMap * loaded) override
	{
		BattleTestFixture::mapLoaded(loaded);
		JsonNode rules = LIBRARY->engineSettings()->getValue(EGameSettings::MAGIC_NEW_HORIZONS);
		if(GetParam())
			resistanceRulesForTests::optIn(rules);
		else
			resistanceRulesForTests::optOut(rules);
		loaded->overrideGameSetting(EGameSettings::MAGIC_NEW_HORIZONS, rules);
	}

	void SetUp() override
	{
		BattleTestFixture::SetUp();
		startGame();
		startBattle();
		plain = addStack(BattleSide::DEFENDER, creatureByName("core:pikeman"), BattleHex(rightHex), 100);
		protectedStack = addStack(BattleSide::DEFENDER, creatureByName("core:pikeman"), BattleHex(rightHex + 2 * GameConstants::BFIELD_WIDTH), 100);
		grounded = addStack(BattleSide::DEFENDER, creatureByName("vcmi-test:testSpellGrounded"), BattleHex(rightHex + 4 * GameConstants::BFIELD_WIDTH), 100);
		ASSERT_NE(plain, nullptr);
		ASSERT_NE(protectedStack, nullptr);
		ASSERT_NE(grounded, nullptr);
	}

	static std::shared_ptr<Bonus> seamBonus(BonusType type, int32_t value, BonusSubtypeID subtype = BonusSubtypeID())
	{
		return std::make_shared<Bonus>(BonusDuration::ONE_BATTLE, type, BonusSource::OTHER, value, BonusSourceID(), subtype);
	}

	int64_t dealt(SpellID spell, const CStack * target) const
	{
		spells::BattleCast cast(battle(), attackerSideHero, spells::Mode::HERO, spell.toSpell());
		return spell.toSpell()->battleMechanics(&cast)->adjustEffectValue(target);
	}

	std::optional<resistance::MagicHitRecord> hit(SpellID spell, const CStack * target) const
	{
		return resistance::magicHitFor(*battle(), *spell.toSpell(), attackerSideHero, spells::Mode::HERO, *target);
	}
};

TEST_P(ResistanceSpellSeamTest, TheHelperAnswersOnlyUnderTheRules)
{
	EXPECT_EQ(hit(SpellID::LIGHTNING_BOLT, plain).has_value(), GetParam());
}

TEST_P(ResistanceSpellSeamTest, MagicResistanceIsTheOneReductionOfASpell)
{
	protectedStack->addNewBonus(seamBonus(BonusType::RESISTANCE, 3000, resistance::subtypeFor(resistance::Kind::MAGIC)));
	for(const auto spell : {SpellID(SpellID::ICE_BOLT), SpellID(SpellID::LIGHTNING_BOLT), SpellID(SpellID::IMPLOSION)})
	{
		const auto open = dealt(spell, plain);
		ASSERT_GT(open, 0) << spell.toSpell()->identifier;
		if(GetParam())
		{
			const auto record = hit(spell, protectedStack);
			ASSERT_TRUE(record.has_value());
			EXPECT_EQ(record->usedBasisPoints, 3000);
			EXPECT_EQ(dealt(spell, protectedStack), resistance::applyToDamage(open, 3000)) << spell.toSpell()->identifier;
		}
		else
			EXPECT_EQ(dealt(spell, protectedStack), open) << spell.toSpell()->identifier;
	}
}

TEST_P(ResistanceSpellSeamTest, AnOlderAllSchoolProtectionCountsOnceAndIsCapped)
{
	const auto open = dealt(SpellID::LIGHTNING_BOLT, plain);
	protectedStack->addNewBonus(seamBonus(BonusType::SPELL_DAMAGE_REDUCTION, 80, BonusSubtypeID(SpellSchool::ANY)));
	if(!GetParam())
	{
		EXPECT_EQ(dealt(SpellID::LIGHTNING_BOLT, protectedStack), open * 20 / 100);
		return;
	}
	// 80 is one source of 50 at most; the older fold is not run beside it.
	EXPECT_EQ(hit(SpellID::LIGHTNING_BOLT, protectedStack)->usedBasisPoints, 5000);
	EXPECT_EQ(dealt(SpellID::LIGHTNING_BOLT, protectedStack), resistance::applyToDamage(open, 5000));
}

TEST_P(ResistanceSpellSeamTest, TheOrbTakesMagicResistanceAway)
{
	if(!GetParam())
		GTEST_SKIP() << "the bypass belongs to the Resistance rules";
	const auto open = dealt(SpellID::LIGHTNING_BOLT, plain);
	protectedStack->addNewBonus(seamBonus(BonusType::RESISTANCE, 4000, resistance::subtypeFor(resistance::Kind::MAGIC)));
	ASSERT_LT(dealt(SpellID::LIGHTNING_BOLT, protectedStack), open);
	protectedStack->addNewBonus(seamBonus(BonusType::NEGATE_ALL_NATURAL_IMMUNITIES, 0, BonusCustomSubtype::immunityBattleWide));
	EXPECT_EQ(hit(SpellID::LIGHTNING_BOLT, protectedStack)->usedBasisPoints, 0);
	EXPECT_EQ(dealt(SpellID::LIGHTNING_BOLT, protectedStack), open);
}

TEST_P(ResistanceSpellSeamTest, TheOrbLeavesGroundingInPlace)
{
	if(!GetParam())
		GTEST_SKIP() << "Grounding belongs to the Resistance rules";
	// The Orb takes natural Magic Resistance away; Grounding is not resistance and stays.
	auto * groundedStack = battle()->getStack(static_cast<int>(grounded->unitId()));
	ASSERT_NE(groundedStack, nullptr);
	groundedStack->addNewBonus(seamBonus(BonusType::NEGATE_ALL_NATURAL_IMMUNITIES, 0, BonusCustomSubtype::immunityBattleWide));
	const auto record = hit(SpellID::LIGHTNING_BOLT, grounded);
	ASSERT_TRUE(record.has_value());
	EXPECT_EQ(record->usedBasisPoints, 0);
	EXPECT_TRUE(record->grounded);
	EXPECT_EQ(dealt(SpellID::LIGHTNING_BOLT, grounded), 0);
}

TEST_P(ResistanceSpellSeamTest, GroundingStopsHeroSpellsUpToItsLevel)
{
	// The fixture creature grounds levels 1 and 2.
	for(const auto & spell : LIBRARY->spellh->objects)
	{
		if(!spell || !spell->isCombat() || !spell->isDamage() || !spell->isMagical() || spell->isSpecial() || spell->isCreatureAbility())
			continue;
		const int level = battle()->battleGetSpellLevel(spell->getId());
		const auto open = dealt(spell->getId(), plain);
		if(open <= 0 || level <= 0)
			continue;
		const auto record = hit(spell->getId(), grounded);
		if(GetParam())
		{
			ASSERT_TRUE(record.has_value());
			EXPECT_EQ(record->grounded, level <= 2) << spell->identifier;
			if(level <= 2)
				EXPECT_EQ(dealt(spell->getId(), grounded), 0) << spell->identifier;
		}
		else
			EXPECT_FALSE(record.has_value());
	}
	if(GetParam())
	{
		// A creature's cast of the same spell is nobody's hero spell.
		const auto creatureCast = resistance::magicHitFor(*battle(), *SpellID(SpellID::LIGHTNING_BOLT).toSpell(), plain, spells::Mode::CREATURE_ACTIVE, *grounded);
		ASSERT_TRUE(creatureCast.has_value());
		EXPECT_FALSE(creatureCast->grounded);
	}
}

TEST_P(ResistanceSpellSeamTest, DamageACastLeftBehindKeepsItsOriginAndCarriesNoPerks)
{
	const auto & bolt = *SpellID(SpellID::LIGHTNING_BOLT).toSpell();
	protectedStack->addNewBonus(seamBonus(BonusType::RESISTANCE, 3000, resistance::subtypeFor(resistance::Kind::MAGIC)));
	// What a hero's cast records on the effect it leaves; a script may hand the number back as a double.
	JsonNode byHero;
	byHero["sourceHeroCasterId"].Float() = 3;
	JsonNode byNobody;
	byNobody["penetrations"].Vector().emplace_back(20);
	EXPECT_TRUE(resistance::leftByHeroCast(&byHero));
	EXPECT_FALSE(resistance::leftByHeroCast(&byNobody));
	EXPECT_FALSE(resistance::leftByHeroCast(nullptr));
	const auto left = resistance::magicHitForDelayed(*battle(), bolt, &byHero, *protectedStack);
	ASSERT_EQ(left.has_value(), GetParam());
	EXPECT_EQ(resistance::magicHitForCastRemainder(*battle(), bolt, *protectedStack).has_value(), GetParam());
	EXPECT_EQ(resistance::magicHitForShare(*battle(), bolt, *protectedStack).has_value(), GetParam());
	if(!GetParam())
		return;
	EXPECT_EQ(left->usedBasisPoints, 3000);
	EXPECT_EQ(left->hit.origin, resistance::MagicOrigin::HERO_SPELL);
	EXPECT_EQ(left->hit.dealer, nullptr);
	EXPECT_EQ(left->hit.penetrationOfTheHitBasisPoints, 0);
	// What a hero's cast left is still a hero spell of its level; what a creature left is not.
	EXPECT_TRUE(resistance::magicHitForDelayed(*battle(), bolt, &byHero, *grounded)->grounded);
	EXPECT_FALSE(resistance::magicHitForDelayed(*battle(), bolt, &byNobody, *grounded)->grounded);
	EXPECT_FALSE(resistance::magicHitForDelayed(*battle(), bolt, nullptr, *grounded)->grounded);
	EXPECT_TRUE(resistance::magicHitForCastRemainder(*battle(), bolt, *grounded)->grounded);
	// A share of damage already dealt meets nothing again.
	const auto share = resistance::magicHitForShare(*battle(), bolt, *protectedStack);
	EXPECT_EQ(share->usedBasisPoints, 0);
	EXPECT_FALSE(resistance::magicHitForShare(*battle(), bolt, *grounded)->grounded);
	// The record is what CSpell::adjustRawDamage applies, in place of the older stage.
	auto record = *left;
	EXPECT_EQ(bolt.adjustRawDamage(nullptr, protectedStack, 1000, 0, 0, 100, true, true, false, 0, {}, &record), 700);
	EXPECT_EQ(record.prevented, 300);
	EXPECT_EQ(bolt.adjustRawDamage(nullptr, protectedStack, 1000, 0, 0, 100, true, true, false), 1000);
}

TEST_P(ResistanceSpellSeamTest, AMirroredHeroSpellKeepsItsLevelOnTheRecipientPath)
{
	const auto * bolt = SpellID(SpellID::LIGHTNING_BOLT).toSpell();
	spells::BattleCast mirrored(battle(), attackerSideHero, spells::Mode::MAGIC_MIRROR, bolt);
	const auto mechanics = bolt->battleMechanics(&mirrored);
	EXPECT_TRUE(mechanics->isMagicMirror());
	const auto open = mechanics->adjustRecipientDamage(plain, 1000);
	ASSERT_GT(open, 0);
	// Grounded under the rules, as the first cast would have been; untouched without them.
	EXPECT_EQ(mechanics->adjustRecipientDamage(grounded, 1000), GetParam() ? 0 : open);
	spells::BattleCast creature(battle(), plain, spells::Mode::CREATURE_ACTIVE, bolt);
	EXPECT_GT(bolt->battleMechanics(&creature)->adjustRecipientDamage(grounded, 1000), 0);
}

TEST_P(ResistanceSpellSeamTest, TheSourcesTableNamesEveryRowOnce)
{
	std::set<std::string_view> names;
	for(size_t index = 0; index < static_cast<size_t>(resistance::MagicSource::COUNT); ++index)
	{
		const auto & entry = resistance::row(static_cast<resistance::MagicSource>(index));
		EXPECT_EQ(static_cast<size_t>(entry.id), index);
		EXPECT_TRUE(names.insert(entry.name).second) << entry.name;
	}
	EXPECT_EQ(resistance::magicSituationalBasisPoints(*battle(), *plain), 0);
}

TEST_P(ResistanceSpellSeamTest, PrintsTheCostOfTheHelperPerHit)
{
	if(!std::getenv("NH_SPELL_SEAM_COST"))
		GTEST_SKIP() << "set NH_SPELL_SEAM_COST to time the helper and the whole adjustment";
	protectedStack->addNewBonus(seamBonus(BonusType::RESISTANCE, 3000, resistance::subtypeFor(resistance::Kind::MAGIC)));
	const auto * spell = SpellID(SpellID::LIGHTNING_BOLT).toSpell();
	spells::BattleCast cast(battle(), attackerSideHero, spells::Mode::HERO, spell);
	const auto mechanics = spell->battleMechanics(&cast);
	constexpr int rounds = 200000;
	int64_t sink = 0;
	const auto timed = [&sink](auto && call)
	{
		const auto start = std::chrono::steady_clock::now();
		for(int round = 0; round < rounds; ++round)
			sink += call();
		return std::chrono::duration<double, std::nano>(std::chrono::steady_clock::now() - start).count() / rounds;
	};
	const double helper = timed([&] { return hit(SpellID::LIGHTNING_BOLT, protectedStack) ? 1 : 0; });
	const double whole = timed([&] { return mechanics->adjustEffectValue(protectedStack); });
	std::cout << "NH_SPELL_SEAM_COST rules=" << GetParam() << " helper_ns=" << helper << " adjustEffectValue_ns=" << whole << " sink=" << sink << std::endl;
}

INSTANTIATE_TEST_SUITE_P(WithAndWithoutTheResistanceRules, ResistanceSpellSeamTest, testing::Bool());
