/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "CastleSpecialtyFixture.h"
#include "../../../AI/HorizonsBattleAI/HeroActions.h"
#include "../../../lib/battle/CPlayerBattleCallback.h"
#include "../../../lib/battle/CUnitState.h"
#include "../../../lib/battle/resistance/ResistanceCollect.h"
#include "../../../lib/battle/resistance/ResistanceMath.h"
#include "../../../lib/entities/hero/LentPerks.h"
#include "../../../lib/spells/CSpell.h"
#include "../../../lib/spells/ISpellMechanics.h"
#include "../../../lib/spells/NewHorizonsMagic.h"
#include "../../../lib/spells/NewHorizonsMetamagicOverflow.h"
#include "../../../lib/spells/SecondarySpellHits.h"
#include "../../SpellPointTestUtils.h"

namespace
{
constexpr auto ARROW_SIDE = BattleSide::ATTACKER;
constexpr auto ARROW_ENEMY = BattleSide::DEFENDER;
constexpr auto ARROW_SKILL = "new-horizons:sorceryMagic";
constexpr auto TWIN_ARROW = "new-horizons:sorceryMagic.twinArrow";
const SpellID ARROW_SPELL(SpellID::MAGIC_ARROW);

/// Magic Arrow and its perk on the shipped rules, cast through the authoritative battle processor.
class MagicArrowTwinArrowTest : public CastleSpecialtyTest
{
protected:
	CStack * own = nullptr;
	CStack * target = nullptr;
	CStack * nearest = nullptr;
	CStack * distant = nullptr;
	mutable std::vector<std::unique_ptr<spells::BattleCast>> casts;

	void caster(bool twin, const char * hero = "core:serena", int level = 1)
	{
		ASSERT_NO_FATAL_FAILURE(specialist(hero, level, false));
		attackerSideHero->removeAllSpells();
		ASSERT_NO_FATAL_FAILURE(book(attackerSideHero, ARROW_SPELL, ARROW_SKILL));
		attackerSideHero->addSpellToSpellbook(SpellID::ICE_BOLT);
		attackerSideHero->addSpellToSpellbook(SpellID::LIGHTNING_BOLT);
		attackerSideHero->setSecSkillLevel(SecondarySkill(SecondarySkill::decode(ARROW_SKILL)), MasteryLevel::BASIC, ChangeValueMode::ABSOLUTE);
		if(twin && !attackerSideHero->hasActivePerk(ARROW_SKILL, TWIN_ARROW))
			attackerSideHero->applyPerkSelection({ARROW_SKILL, TWIN_ARROW});
		setTestSpellPointTotal(attackerSideHero, 1000);
	}

	void board(int targetCount = 1000, const char * nearestCreature = "core:pikeman")
	{
		ASSERT_NO_FATAL_FAILURE(emptyField());
		own = place(ARROW_SIDE, "core:pikeman", BattleHex(2, 5), 50, 1000);
		target = place(ARROW_ENEMY, "core:pikeman", BattleHex(10, 5), targetCount, 300);
		nearest = place(ARROW_ENEMY, nearestCreature, BattleHex(12, 5), 1000, 200);
		distant = place(ARROW_ENEMY, "core:pikeman", BattleHex(15, 10), 1000, 100);
		ASSERT_TRUE(own && target && nearest && distant);
		ASSERT_NO_FATAL_FAILURE(beginCombat());
		ASSERT_NO_FATAL_FAILURE(activate(own));
	}

	std::unique_ptr<spells::Mechanics> mechanics(SpellID spell = ARROW_SPELL, spells::Mode mode = spells::Mode::HERO) const
	{
		casts.push_back(std::make_unique<spells::BattleCast>(battle(), attackerSideHero, mode, spell.toSpell()));
		return casts.back()->getSpell()->battleMechanics(casts.back().get());
	}

	std::optional<secondarySpellHits::SecondHit> forecast(SpellID spell = ARROW_SPELL) const
	{
		const auto native = mechanics(spell);
		return secondarySpellHits::forecast(*native, {spells::Destination(target)});
	}

	void resistant(CStack * unit, int basisPoints)
	{
		effect(unit, Bonus(BonusDuration::ONE_BATTLE, BonusType::RESISTANCE, BonusSource::OTHER, basisPoints,
			BonusSourceID(), resistance::subtypeFor(resistance::Kind::MAGIC)));
	}

	bool shoot(SpellID spell = ARROW_SPELL)
	{
		return submit(spellAt(ARROW_SIDE, spell, target));
	}
};
}

TEST_F(MagicArrowTwinArrowTest, CostsHalfOfIceBoltAndDealsThreeFifthsOfItsDamage)
{
	ASSERT_NO_FATAL_FAILURE(caster(false));
	attackerSideHero->setSecSkillLevel(SecondarySkill(SecondarySkill::decode(ARROW_SKILL)), MasteryLevel::NONE, ChangeValueMode::ABSOLUTE);
	ASSERT_NO_FATAL_FAILURE(board());
	for(const auto & [power, arrow, ice, lightning] : {std::tuple{1, 39, 65, 50}, std::tuple{5, 87, 145, 170}, std::tuple{10, 147, 245, 320}})
	{
		attackerSideHero->setPrimarySkill(PrimarySkill::SPELL_POWER, power, ChangeValueMode::ABSOLUTE);
		EXPECT_EQ(mechanics()->getEffectValue(), arrow) << power;
		EXPECT_EQ(mechanics(SpellID::ICE_BOLT)->getEffectValue(), ice) << power;
		EXPECT_EQ(mechanics(SpellID::LIGHTNING_BOLT)->getEffectValue(), lightning) << power;
	}
	ASSERT_EQ(battle()->battleGetSpellCost(SpellID(SpellID::ICE_BOLT).toSpell(), attackerSideHero), 9);
	const auto mana = attackerSideHero->getManaAvailable();
	const auto health = target->getAvailableHealth();
	ASSERT_TRUE(shoot());
	EXPECT_EQ(mana - attackerSideHero->getManaAvailable(), 6) << "one price";
	EXPECT_EQ(health - target->getAvailableHealth(), 147);
}

TEST_F(MagicArrowTwinArrowTest, IgnoresMagicResistanceButNoImmunityOrGrounding)
{
	ASSERT_NO_FATAL_FAILURE(caster(false));
	ASSERT_NO_FATAL_FAILURE(board());
	const auto open = mechanics()->adjustEffectValue(target);
	const auto openIce = mechanics(SpellID::ICE_BOLT)->adjustEffectValue(target);
	resistant(target, 4000);
	EXPECT_EQ(mechanics()->adjustEffectValue(target), open);
	EXPECT_EQ(mechanics(SpellID::ICE_BOLT)->adjustEffectValue(target), resistance::applyToDamage(openIce, 4000));
	const auto health = target->getAvailableHealth();
	ASSERT_TRUE(shoot());
	EXPECT_EQ(health - target->getAvailableHealth(), open);
	effect(target, Bonus(BonusDuration::ONE_BATTLE, BonusType::SPELL_GROUNDING, BonusSource::OTHER, 1, BonusSourceID()));
	EXPECT_EQ(mechanics()->adjustEffectValue(target), 0) << "Spell Grounding holds";
	effect(nearest, Bonus(BonusDuration::ONE_BATTLE, BonusType::LEVEL_SPELL_IMMUNITY, BonusSource::OTHER, 1, BonusSourceID()));
	EXPECT_FALSE(mechanics()->isReceptive(nearest)) << "an immunity to the level of the spell holds";
}

TEST_F(MagicArrowTwinArrowTest, TheRetiredOverchargeMarkerIsRefused)
{
	JsonNode rules(JsonPath::builtin("config/newHorizonsMagic"));
	EXPECT_NO_THROW(newHorizonsMagic::validateRules(rules));
	rules["spells"]["core:magicArrow"]["magicArrow"]["version"].Integer() = 1;
	EXPECT_THROW(newHorizonsMagic::validateRules(rules), std::runtime_error);
}

TEST_F(MagicArrowTwinArrowTest, TheSecondArrowHitsTheNearestEnemyForHalfAndTheForecastEqualsTheHit)
{
	ASSERT_NO_FATAL_FAILURE(caster(true));
	ASSERT_NO_FATAL_FAILURE(board());
	resistant(nearest, 5000);
	const auto whole = mechanics()->adjustEffectValue(nearest);
	const auto second = forecast();
	ASSERT_TRUE(second);
	EXPECT_EQ(second->recipient, nearest->unitId());
	EXPECT_EQ(second->damage, whole / 2) << "Magic Resistance does not reduce it";
	EXPECT_FALSE(forecast(SpellID::ICE_BOLT)) << "Magic Arrow only";
	const auto health = nearest->getAvailableHealth();
	const auto away = distant->getAvailableHealth();
	const auto count = nearest->getCount();
	const auto mana = attackerSideHero->getManaAvailable();
	const auto castsBefore = battle()->getCastSpells(ARROW_SIDE);
	ASSERT_TRUE(shoot());
	EXPECT_EQ(health - nearest->getAvailableHealth(), second->damage);
	EXPECT_EQ(count - nearest->getCount(), second->killed);
	EXPECT_EQ(distant->getAvailableHealth(), away) << "no third arrow";
	EXPECT_EQ(battle()->getCastSpells(ARROW_SIDE), castsBefore + 1) << "the second arrow is no cast";
	EXPECT_EQ(mana - attackerSideHero->getManaAvailable(), 6);
}

TEST_F(MagicArrowTwinArrowTest, WithoutThePerkOrAHeroesOwnCastThereIsNoSecondArrow)
{
	ASSERT_NO_FATAL_FAILURE(caster(false));
	ASSERT_NO_FATAL_FAILURE(board());
	EXPECT_FALSE(forecast());
	const auto health = nearest->getAvailableHealth();
	ASSERT_TRUE(shoot());
	EXPECT_EQ(nearest->getAvailableHealth(), health);
	attackerSideHero->applyPerkSelection({ARROW_SKILL, TWIN_ARROW});
	EXPECT_EQ(secondarySpellHits::percent(*mechanics()), 50);
	for(const auto mode : {spells::Mode::MAGIC_MIRROR, spells::Mode::PASSIVE, spells::Mode::SPELL_LIKE_ATTACK})
		EXPECT_EQ(secondarySpellHits::percent(*mechanics(ARROW_SPELL, mode)), 0);
}

TEST_F(MagicArrowTwinArrowTest, ALentTwinArrowWorksLikeAChosenOne)
{
	ASSERT_NO_FATAL_FAILURE(caster(false));
	Bonus lent(BonusDuration::PERMANENT, BonusType::LENT_PERK, BonusSource::ARTIFACT, 1, BonusSourceID(ArtifactID(ArtifactID::SPELLBOOK)));
	lent.stacking = TWIN_ARROW;
	attackerSideHero->addNewBonus(std::make_shared<Bonus>(lent));
	ASSERT_TRUE(attackerSideHero->hasActivePerk(ARROW_SKILL, TWIN_ARROW));
	ASSERT_NO_FATAL_FAILURE(board());
	EXPECT_EQ(secondarySpellHits::percent(*mechanics()), 50);
	attackerSideHero->applyPerkSelection({ARROW_SKILL, TWIN_ARROW});
	EXPECT_EQ(secondarySpellHits::percent(*mechanics()), 50) << "chosen and lent do not add up";
}

TEST_F(MagicArrowTwinArrowTest, EqualDistanceGoesToTheLowerUnitIdAndALoneTargetGetsOneArrow)
{
	ASSERT_NO_FATAL_FAILURE(caster(true));
	ASSERT_NO_FATAL_FAILURE(emptyField());
	own = place(ARROW_SIDE, "core:pikeman", BattleHex(9, 5), 50, 1000);
	target = place(ARROW_ENEMY, "core:pikeman", BattleHex(10, 5), 1000, 300);
	ASSERT_TRUE(own && target);
	ASSERT_NO_FATAL_FAILURE(beginCombat());
	ASSERT_NO_FATAL_FAILURE(activate(own));
	EXPECT_FALSE(forecast()) << "the caster's own stack is no second target";
	auto * first = place(ARROW_ENEMY, "core:pikeman", BattleHex(12, 5), 1000, 200);
	auto * second = place(ARROW_ENEMY, "core:pikeman", BattleHex(8, 5), 1000, 100);
	ASSERT_TRUE(first && second);
	const auto hit = forecast();
	ASSERT_TRUE(hit);
	EXPECT_EQ(hit->recipient, std::min(first->unitId(), second->unitId()));
}

TEST_F(MagicArrowTwinArrowTest, AnImmuneNearestEnemyTakesNothingAndNoOtherIsChosen)
{
	ASSERT_NO_FATAL_FAILURE(caster(true));
	ASSERT_NO_FATAL_FAILURE(board());
	effect(nearest, Bonus(BonusDuration::ONE_BATTLE, BonusType::LEVEL_SPELL_IMMUNITY, BonusSource::OTHER, 1, BonusSourceID()));
	EXPECT_FALSE(forecast());
	const auto health = nearest->getAvailableHealth();
	const auto away = distant->getAvailableHealth();
	ASSERT_TRUE(shoot());
	EXPECT_EQ(nearest->getAvailableHealth(), health);
	EXPECT_EQ(distant->getAvailableHealth(), away);
}

TEST_F(MagicArrowTwinArrowTest, AstralsSpillAndSecondArrowLandOnTheSameStackAndOnlyTheSpillMeetsResistance)
{
	ASSERT_NO_FATAL_FAILURE(caster(true, "core:astral", 21));
	ASSERT_NO_FATAL_FAILURE(board(2));
	const auto spillInTheOpen = newHorizonsMetamagic::previewOverflow(*mechanics(), {spells::Destination(target)});
	ASSERT_TRUE(spillInTheOpen);
	resistant(nearest, 5000);
	const auto second = forecast();
	const auto spill = newHorizonsMetamagic::previewOverflow(*mechanics(), {spells::Destination(target)});
	ASSERT_TRUE(second && spill);
	EXPECT_EQ(second->recipient, nearest->unitId());
	EXPECT_EQ(spill->recipient, nearest->unitId());
	EXPECT_EQ(spill->rawSpill, spillInTheOpen->rawSpill);
	EXPECT_EQ(spill->defendedSecondaryDamage, resistance::applyToDamage(spillInTheOpen->defendedSecondaryDamage, 5000));
	const auto health = nearest->getAvailableHealth();
	const auto away = distant->getAvailableHealth();
	ASSERT_TRUE(shoot());
	EXPECT_FALSE(target->alive());
	EXPECT_EQ(health - nearest->getAvailableHealth(), second->damage + spill->damageIfLands);
	EXPECT_EQ(distant->getAvailableHealth(), away);
}

TEST_F(MagicArrowTwinArrowTest, ASecondArrowThatKillsDoesNotSpillAndTheSpillGoesToTheNextStack)
{
	ASSERT_NO_FATAL_FAILURE(caster(true, "core:astral", 21));
	ASSERT_NO_FATAL_FAILURE(emptyField());
	own = place(ARROW_SIDE, "core:pikeman", BattleHex(2, 5), 50, 1000);
	target = place(ARROW_ENEMY, "core:pikeman", BattleHex(10, 5), 2, 300);
	nearest = place(ARROW_ENEMY, "core:peasant", BattleHex(12, 5), 1, 200);
	distant = place(ARROW_ENEMY, "core:pikeman", BattleHex(15, 10), 1000, 100);
	ASSERT_TRUE(own && target && nearest && distant);
	ASSERT_NO_FATAL_FAILURE(beginCombat());
	ASSERT_NO_FATAL_FAILURE(activate(own));
	const auto second = forecast();
	ASSERT_TRUE(second && second->destroyed);
	EXPECT_EQ(second->damage, 1) << "the overkill of the second arrow is lost";
	const auto spill = newHorizonsMetamagic::previewOverflow(*mechanics(), {spells::Destination(target)});
	ASSERT_TRUE(spill);
	EXPECT_EQ(spill->recipient, distant->unitId());
	const auto away = distant->getAvailableHealth();
	ASSERT_TRUE(shoot());
	EXPECT_FALSE(target->alive());
	EXPECT_FALSE(nearest->alive());
	EXPECT_EQ(away - distant->getAvailableHealth(), spill->damageIfLands) << "only the spill of the first arrow";
}

TEST_F(MagicArrowTwinArrowTest, FaerieDragonsKeepTheirOwnMagicArrowAndNeverStrikeASecondTarget)
{
	ASSERT_NO_FATAL_FAILURE(caster(true)); // The hero's Twin Arrow is not the dragons'.
	ASSERT_NO_FATAL_FAILURE(board());
	resistant(target, 5000);
	for(const auto & [count, arrow, lightning] : {std::tuple{1, 25, 95}, std::tuple{10, 70, 770}, std::tuple{50, 270, 3770}})
	{
		auto * dragons = place(ARROW_SIDE, "core:fairieDragon", BattleHex(4, 1), count, 900);
		ASSERT_NE(dragons, nullptr);
		ASSERT_NO_FATAL_FAILURE(activate(dragons));
		spells::BattleCast bolt(battle(), dragons, spells::Mode::CREATURE_ACTIVE, SpellID(SpellID::LIGHTNING_BOLT).toSpell());
		EXPECT_EQ(bolt.getSpell()->battleMechanics(&bolt)->getEffectValue(), lightning) << count;
		spells::BattleCast cast(battle(), dragons, spells::Mode::CREATURE_ACTIVE, ARROW_SPELL.toSpell());
		const auto native = ARROW_SPELL.toSpell()->battleMechanics(&cast);
		EXPECT_EQ(native->getEffectValue(), arrow) << count;
		EXPECT_EQ(native->adjustEffectValue(target), arrow) << count;
		EXPECT_FALSE(secondarySpellHits::forecast(*native, {spells::Destination(target)}));

		const auto targetHealth = target->getAvailableHealth();
		const auto nearestHealth = nearest->getAvailableHealth();
		ASSERT_TRUE(submit(BattleAction::makeCreatureSpellcast(dragons, {battle::Destination(target)}, ARROW_SPELL)));
		EXPECT_EQ(targetHealth - target->getAvailableHealth(), arrow) << count;
		EXPECT_EQ(nearest->getAvailableHealth(), nearestHealth) << count;
		BattleUnitsChanged remove;
		remove.battleID = BattleID(0);
		remove.changedStacks.emplace_back(dragons->unitId(), UnitChanges::EOperation::REMOVE);
		gameHandler->sendAndApply(remove);
	}
}

TEST_F(MagicArrowTwinArrowTest, TheBattleAIValuesACreaturesArrowAtTheDamageItDeals)
{
	ASSERT_NO_FATAL_FAILURE(caster(true));
	ASSERT_NO_FATAL_FAILURE(emptyField());
	// Any creature that is given the spell casts the creatures' arrow.
	auto * archer = place(ARROW_SIDE, "core:pikeman", BattleHex(2, 5), 10, 1000);
	target = place(ARROW_ENEMY, "core:pikeman", BattleHex(10, 5), 1000, 300);
	ASSERT_TRUE(archer && target);
	effect(archer, Bonus(BonusDuration::ONE_BATTLE, BonusType::CREATURE_SPELL_POWER, BonusSource::OTHER, 500, BonusSourceID()));
	effect(archer, Bonus(BonusDuration::ONE_BATTLE, BonusType::CASTS, BonusSource::OTHER, 1, BonusSourceID()));
	effect(archer, Bonus(BonusDuration::ONE_BATTLE, BonusType::SPELLCASTER, BonusSource::OTHER, 2, BonusSourceID(), BonusSubtypeID(ARROW_SPELL)));
	ASSERT_NO_FATAL_FAILURE(beginCombat());
	ASSERT_NO_FATAL_FAILURE(activate(archer));

	const CPlayerBattleCallback view(battle(), PlayerColor(0));
	EXPECT_TRUE(horizonsCombat::creatureAction(view, *archer, horizonsCombat::healthValue(*target, 69)));
	EXPECT_FALSE(horizonsCombat::creatureAction(view, *archer, horizonsCombat::healthValue(*target, 71)));
	const auto health = target->getAvailableHealth();
	ASSERT_TRUE(submit(BattleAction::makeCreatureSpellcast(archer, {battle::Destination(target)}, ARROW_SPELL)));
	EXPECT_EQ(health - target->getAvailableHealth(), 70);
}

TEST(ListedSpellCostTest, ThePercentageScalesTheWrittenCostRoundedUp)
{
	JsonNode rules;
	EXPECT_EQ(newHorizonsMagic::scaledListedCost(rules, 13), 13) << "rules without the setting keep the written cost";
	rules["listedCostPercent"].Integer() = 300;
	EXPECT_EQ(newHorizonsMagic::scaledListedCost(rules, 0), 0);
	EXPECT_EQ(newHorizonsMagic::scaledListedCost(rules, 13), 39);
	EXPECT_EQ(newHorizonsMagic::listedAdventureCost(rules, 25), 25);
	rules["listedCostAppliesToAdventureSpells"].Bool() = true;
	EXPECT_EQ(newHorizonsMagic::listedAdventureCost(rules, 25), 75);
	rules["listedCostPercent"].Integer() = 150;
	EXPECT_EQ(newHorizonsMagic::scaledListedCost(rules, 3), 5);
}

TEST_F(MagicArrowTwinArrowTest, SpellsCostThreeTimesTheWrittenManaBeforeWisdom)
{
	ASSERT_NO_FATAL_FAILURE(caster(false));
	ASSERT_NO_FATAL_FAILURE(board());
	const auto cost = [this](SpellID spell) { return battle()->battleGetSpellCost(spell.toSpell(), attackerSideHero); };
	EXPECT_EQ(cost(SpellID::ICE_BOLT), 9);
	EXPECT_EQ(cost(SpellID::ARMAGEDDON), 36);
	EXPECT_EQ(attackerSideHero->getSpellCost(SpellID(SpellID::TOWN_PORTAL).toSpell()), 25) << "adventure spells keep the written cost";
	const SecondarySkill wisdom(SecondarySkill::decode("new-horizons:wisdom"));
	attackerSideHero->setSecSkillLevel(wisdom, MasteryLevel::BASIC, ChangeValueMode::ABSOLUTE);
	EXPECT_EQ(cost(SpellID::ARMAGEDDON), 32) << "90% of 36, rounded; three times the discounted 12 would be 33";
	attackerSideHero->setSecSkillLevel(wisdom, MasteryLevel::NONE, ChangeValueMode::ABSOLUTE);

	setTestSpellPointTotal(attackerSideHero, 8);
	const auto health = target->getAvailableHealth();
	EXPECT_FALSE(shoot(SpellID::ICE_BOLT)) << "8 Mana do not pay for 9";
	EXPECT_EQ(target->getAvailableHealth(), health);
	EXPECT_EQ(attackerSideHero->getManaAvailable(), 8);
	setTestSpellPointTotal(attackerSideHero, 9);
	EXPECT_TRUE(shoot(SpellID::ICE_BOLT));
	EXPECT_EQ(attackerSideHero->getManaAvailable(), 0);
}
