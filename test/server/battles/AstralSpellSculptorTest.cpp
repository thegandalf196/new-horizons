/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "CastleSpecialtyFixture.h"
#include "../../../lib/battle/MetamagicDoubleCast.h"
#include "../../../lib/entities/hero/NewHorizonsAcademySpecialties.h"
#include "../../../lib/spells/CSpell.h"
#include "../../../lib/spells/ISpellMechanics.h"
#include "../../../lib/spells/NewHorizonsMetamagicCore.h"
#include "../../../lib/spells/NewHorizonsMetamagicOverflow.h"
#include "../../SpellPointTestUtils.h"

namespace
{
constexpr auto SCULPTOR_SIDE = BattleSide::ATTACKER;
constexpr auto SCULPTOR_ENEMY = BattleSide::DEFENDER;

/// Astral's Spell Sculptor on the shipped rules, cast through the authoritative battle
/// processor: the retired Metamagic v2 overkill spill and friendly-fire reduction, driven
/// by his level curve instead of a Metamagic rank.
class AstralSpellSculptorTest : public CastleSpecialtyTest
{
protected:
	CStack * own = nullptr;
	CStack * primary = nullptr;
	CStack * secondary = nullptr;
	CStack * distant = nullptr;

	void sculptor(int level = 1, const char * hero = "core:astral")
	{
		ASSERT_NO_FATAL_FAILURE(specialist(hero, level, false));
		ASSERT_NO_FATAL_FAILURE(book(attackerSideHero, SpellID::MAGIC_ARROW, "new-horizons:sorceryMagic"));
		for(const auto spell : {SpellID::FIREBALL, SpellID::LIGHTNING_BOLT})
			attackerSideHero->addSpellToSpellbook(spell);
		setTestSpellPointTotal(attackerSideHero, 1000);
	}

	/// The Pikemen of `primaryCount` stand beside a large stack; a third stack stands far away.
	void board(int primaryCount = 2)
	{
		ASSERT_NO_FATAL_FAILURE(emptyField());
		own = place(SCULPTOR_SIDE, "core:pikeman", BattleHex(2, 5), 50, 1000);
		primary = place(SCULPTOR_ENEMY, "core:pikeman", BattleHex(10, 5), primaryCount, 300);
		secondary = place(SCULPTOR_ENEMY, "core:pikeman", BattleHex(11, 5), 100, 200);
		distant = place(SCULPTOR_ENEMY, "core:pikeman", BattleHex(15, 10), 100, 100);
		ASSERT_TRUE(own && primary && secondary && distant);
		ASSERT_NO_FATAL_FAILURE(beginCombat());
		ASSERT_NO_FATAL_FAILURE(activate(own));
	}

	/// Each mechanics object keeps its cast alive for the rest of the test.
	std::unique_ptr<spells::Mechanics> mechanics(SpellID spell, const CGHeroInstance * hero = nullptr) const
	{
		casts.push_back(std::make_unique<spells::BattleCast>(battle(), hero ? hero : attackerSideHero,
			spells::Mode::HERO, spell.toSpell()));
		return casts.back()->getSpell()->battleMechanics(casts.back().get());
	}

	std::optional<newHorizonsMetamagic::OverflowPreview> preview(SpellID spell, const battle::Unit * target) const
	{
		const auto native = mechanics(spell);
		return newHorizonsMetamagic::previewOverflow(*native, {spells::Destination(target)});
	}

	mutable std::vector<std::unique_ptr<spells::BattleCast>> casts;
};

class SpellSculptorLevels : public AstralSpellSculptorTest, public testing::WithParamInterface<std::pair<int, int>> {};
}

TEST_P(SpellSculptorLevels, OverkillSpillsItsLevelShareToTheNearestOtherEnemyAndPreviewEqualsLive)
{
	const auto [level, percent] = GetParam();
	ASSERT_NO_FATAL_FAILURE(sculptor(level));
	EXPECT_EQ(newHorizonsHeroes::spellSculptorPercent(attackerSideHero), percent);
	ASSERT_NO_FATAL_FAILURE(board());
	const auto plan = preview(SpellID::MAGIC_ARROW, primary);
	ASSERT_TRUE(plan) << "A killing Magic Arrow spills";
	EXPECT_EQ(plan->recipient, secondary->unitId()) << "The adjacent stack, not the distant one";
	EXPECT_EQ(plan->primaryHealthBefore, 20);
	ASSERT_GT(plan->postShieldPrimaryDamage, 20);
	EXPECT_EQ(plan->rawSpill, (plan->postShieldPrimaryDamage - 20) * percent / 100);
	EXPECT_EQ(plan->rawSpill, newHorizonsMetamagic::overflowDamage(plan->postShieldPrimaryDamage, 20, percent));
	ASSERT_GT(plan->damageIfLands, 0);
	EXPECT_TRUE(plan->additionalRecipients.empty()) << "One recipient, no recursion";
	const auto secondaryHealth = secondary->getAvailableHealth();
	const auto distantHealth = distant->getAvailableHealth();
	ASSERT_TRUE(submit(spellAt(SCULPTOR_SIDE, SpellID::MAGIC_ARROW, primary)));
	EXPECT_FALSE(primary->alive());
	EXPECT_EQ(secondaryHealth - secondary->getAvailableHealth(), plan->damageIfLands) << "The hover preview equals live";
	EXPECT_EQ(distant->getAvailableHealth(), distantHealth);
}
INSTANTIATE_TEST_SUITE_P(LevelCurve, SpellSculptorLevels,
	testing::Values(std::pair{1, 10}, std::pair{10, 28}, std::pair{21, 50}, std::pair{30, 50}));

TEST_F(AstralSpellSculptorTest, NoOverkillNoSpill)
{
	ASSERT_NO_FATAL_FAILURE(sculptor(21));
	ASSERT_NO_FATAL_FAILURE(board(1000));
	EXPECT_FALSE(preview(SpellID::MAGIC_ARROW, primary)) << "The target survives";
	const auto secondaryHealth = secondary->getAvailableHealth();
	ASSERT_TRUE(submit(spellAt(SCULPTOR_SIDE, SpellID::MAGIC_ARROW, primary)));
	EXPECT_TRUE(primary->alive());
	EXPECT_EQ(secondary->getAvailableHealth(), secondaryHealth);
}

TEST_F(AstralSpellSculptorTest, OtherHeroesAndEarlierCapturesDoNotSpill)
{
	ASSERT_NO_FATAL_FAILURE(sculptor(21, "core:serena"));
	EXPECT_EQ(newHorizonsHeroes::spellSculptorPercent(attackerSideHero), 0);
	ASSERT_NO_FATAL_FAILURE(board());
	EXPECT_FALSE(preview(SpellID::MAGIC_ARROW, primary));
	const auto secondaryHealth = secondary->getAvailableHealth();
	ASSERT_TRUE(submit(spellAt(SCULPTOR_SIDE, SpellID::MAGIC_ARROW, primary)));
	EXPECT_FALSE(primary->alive());
	EXPECT_EQ(secondary->getAvailableHealth(), secondaryHealth);
}

TEST_F(AstralSpellSculptorTest, HistoricalCaptureAstralDoesNotSculpt)
{
	stripped = {"spellSculptor"};
	ASSERT_NO_FATAL_FAILURE(sculptor(21));
	EXPECT_EQ(newHorizonsHeroes::spellSculptorPercent(attackerSideHero), 0);
	ASSERT_NO_FATAL_FAILURE(board());
	EXPECT_FALSE(preview(SpellID::MAGIC_ARROW, primary));
}

TEST_F(AstralSpellSculptorTest, NearestTargetTiesGoToTheLowerUnitId)
{
	using newHorizonsMetamagic::OverflowCandidate;
	const BattleHexArray origin{BattleHex(10, 5)};
	const std::array<OverflowCandidate, 4> pool{{
		{9, BattleHexArray{BattleHex(12, 5)}, true},
		{4, BattleHexArray{BattleHex(8, 5)}, true},
		{2, BattleHexArray{BattleHex(11, 5)}, false}, // Nearest, but neither living nor hostile.
		{6, BattleHexArray{BattleHex(14, 5)}, true}}};
	ASSERT_EQ(BattleHex::getDistance(BattleHex(10, 5), BattleHex(12, 5)), BattleHex::getDistance(BattleHex(10, 5), BattleHex(8, 5)));
	EXPECT_EQ(newHorizonsMetamagic::nearestOverflowEnemy(1, origin, pool), 4u);
	// On the battlefield: two enemies at the same distance from the destroyed stack.
	ASSERT_NO_FATAL_FAILURE(sculptor(21));
	ASSERT_NO_FATAL_FAILURE(emptyField());
	own = place(SCULPTOR_SIDE, "core:pikeman", BattleHex(2, 5), 50, 1000);
	primary = place(SCULPTOR_ENEMY, "core:pikeman", BattleHex(10, 5), 2, 300);
	auto * later = place(SCULPTOR_ENEMY, "core:pikeman", BattleHex(12, 5), 100, 200);
	auto * earlier = place(SCULPTOR_ENEMY, "core:pikeman", BattleHex(8, 5), 100, 100);
	ASSERT_TRUE(own && primary && later && earlier);
	ASSERT_NO_FATAL_FAILURE(beginCombat());
	ASSERT_NO_FATAL_FAILURE(activate(own));
	const auto plan = preview(SpellID::MAGIC_ARROW, primary);
	ASSERT_TRUE(plan);
	EXPECT_EQ(plan->recipient, std::min(later->unitId(), earlier->unitId()));
}

TEST_F(AstralSpellSculptorTest, OwnAreaSpellsHarmHisCreaturesLessButEnemySpellsDoNot)
{
	ASSERT_NO_FATAL_FAILURE(sculptor(10));
	ASSERT_NO_FATAL_FAILURE(emptyField());
	own = place(SCULPTOR_SIDE, "core:pikeman", BattleHex(8, 5), 100, 1000);
	primary = place(SCULPTOR_ENEMY, "core:pikeman", BattleHex(9, 5), 100, 300);
	ASSERT_TRUE(own && primary);
	ASSERT_NO_FATAL_FAILURE(beginCombat());
	ASSERT_NO_FATAL_FAILURE(activate(own));
	const auto fireball = mechanics(SpellID::FIREBALL);
	EXPECT_EQ(newHorizonsMetamagic::recipientDamagePercent(*fireball, own), 72) << "28% less at level 10";
	EXPECT_EQ(newHorizonsMetamagic::recipientDamagePercent(*fireball, primary), 100) << "Enemies take ordinary damage";
	const auto reduced = fireball->adjustEffectValue(own);
	const auto hostile = fireball->adjustEffectValue(primary);
	EXPECT_EQ(newHorizonsMetamagic::recipientDamagePercent(*mechanics(SpellID::MAGIC_ARROW), own), 100)
		<< "Single-target spells are not area spells";
	// The same blast cast by a hero without the specialty, and by the enemy hero.
	attackerSideHero->setHeroType(HeroTypeID(HeroTypeID::decode("core:serena")));
	const auto plain = mechanics(SpellID::FIREBALL);
	const auto ordinary = plain->adjustEffectValue(own);
	const auto ordinaryHostile = plain->adjustEffectValue(primary);
	attackerSideHero->setHeroType(HeroTypeID(HeroTypeID::decode("core:astral")));
	ASSERT_GT(ordinary, 0);
	EXPECT_EQ(reduced, newHorizonsMetamagic::retainedFriendlyDamage(ordinary, 72));
	EXPECT_EQ(hostile, ordinaryHostile) << "Enemies take ordinary damage";
	defenderSideHero->addSpellToSpellbook(SpellID::FIREBALL);
	const auto enemyFireball = mechanics(SpellID::FIREBALL, defenderSideHero);
	EXPECT_EQ(newHorizonsMetamagic::recipientDamagePercent(*enemyFireball, own), 100) << "Enemy spells are unchanged";
	EXPECT_EQ(newHorizonsMetamagic::recipientDamagePercent(*enemyFireball, primary), 100);
	// Live: the authoritative blast centred on his own stack.
	const auto ownHealth = own->getAvailableHealth();
	const auto enemyHealth = primary->getAvailableHealth();
	ASSERT_TRUE(submit(spellAtHex(SCULPTOR_SIDE, SpellID::FIREBALL, BattleHex(8, 5))));
	EXPECT_EQ(ownHealth - own->getAvailableHealth(), reduced);
	EXPECT_EQ(enemyHealth - primary->getAvailableHealth(), hostile);
}

TEST_F(AstralSpellSculptorTest, EachCastOfADoubleCastSpillsOnce)
{
	ASSERT_NO_FATAL_FAILURE(sculptor(21));
	attackerSideHero->setSecSkillLevel(SecondarySkill(SecondarySkill::decode("new-horizons:metamagic")),
		MasteryLevel::BASIC, ChangeValueMode::ABSOLUTE);
	ASSERT_GT(metamagicDoubleCast::maximumUses(attackerSideHero), 0);
	ASSERT_NO_FATAL_FAILURE(emptyField());
	own = place(SCULPTOR_SIDE, "core:pikeman", BattleHex(2, 5), 50, 1000);
	primary = place(SCULPTOR_ENEMY, "core:pikeman", BattleHex(10, 2), 2, 300);
	secondary = place(SCULPTOR_ENEMY, "core:pikeman", BattleHex(11, 2), 100, 200);
	auto * second = place(SCULPTOR_ENEMY, "core:pikeman", BattleHex(10, 8), 2, 150);
	auto * secondSpill = place(SCULPTOR_ENEMY, "core:pikeman", BattleHex(11, 8), 100, 100);
	ASSERT_TRUE(own && primary && secondary && second && secondSpill);
	ASSERT_NO_FATAL_FAILURE(beginCombat());
	ASSERT_NO_FATAL_FAILURE(activate(own));
	const auto first = preview(SpellID::MAGIC_ARROW, primary);
	ASSERT_TRUE(first);
	ASSERT_EQ(first->recipient, secondary->unitId());
	const auto firstHealth = secondary->getAvailableHealth();
	const auto secondHealth = secondSpill->getAvailableHealth();
	ASSERT_TRUE(submit(spellAt(SCULPTOR_SIDE, SpellID::MAGIC_ARROW, primary)));
	EXPECT_EQ(firstHealth - secondary->getAvailableHealth(), first->damageIfLands);
	EXPECT_EQ(secondSpill->getAvailableHealth(), secondHealth);
	ASSERT_TRUE(metamagicDoubleCast::offerGranted(battle()->getHeroActionAllowances(SCULPTOR_SIDE)));
	const auto followUp = preview(SpellID::LIGHTNING_BOLT, second);
	ASSERT_TRUE(followUp) << "The follow-up cast has its own spill";
	ASSERT_EQ(followUp->recipient, secondSpill->unitId());
	ASSERT_TRUE(submit(spellAt(SCULPTOR_SIDE, SpellID::LIGHTNING_BOLT, second)));
	EXPECT_FALSE(second->alive());
	EXPECT_EQ(secondHealth - secondSpill->getAvailableHealth(), followUp->damageIfLands);
	EXPECT_EQ(firstHealth - secondary->getAvailableHealth(), first->damageIfLands) << "No second spill on the first stack";
}
