/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "../../battle/ResistanceTestRules.h"
#include "../../PerkStateFixture.h"

#include "HeroCommandFixture.h"

#include "../../../lib/GameConstants.h"
#include "../../../lib/battle/BattleAttackInfo.h"
#include "../../../lib/battle/NewHorizonsElementalAttunement.h"
#include "../../../lib/battle/NewHorizonsElementalTides.h"
#include "../../../lib/battle/resistance/ResistanceAttack.h"
#include "../../../lib/battle/resistance/ResistanceBonusBridge.h"
#include "../../../lib/battle/resistance/ResistanceMagic.h"
#include "../../../lib/bonuses/Bonus.h"
#include "../../../lib/bonuses/BonusList.h"
#include "../../../lib/modding/CModHandler.h"
#include "../../../lib/spells/BattleSpellMechanics.h"
#include "../../../lib/spells/CSpell.h"
#include "../../../lib/spells/ISpellMechanics.h"

// A real Shield of Chaos cast and a real Earth tide round in a battle whose
// captured rules use Resistance: what the cast and the round leave on the
// stacks, and what the battle's own damage estimate makes of it.

class ResistanceRealCastTest : public HeroCommandFixture
{
protected:
	CStack * friendly = nullptr;
	CStack * enemy = nullptr;

	void SetUp() override
	{
		HeroCommandFixture::SetUp();
		useRevisedOrders = true;
		if(!vstd::contains(LIBRARY->modh->getActiveMods(), GameConstants::NEW_HORIZONS_MOD_SCOPE))
			GTEST_SKIP() << "Requires New Horizons content";
	}

	void mapLoaded(CMap * loaded) override
	{
		HeroCommandFixture::mapLoaded(loaded);
		loaded->overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS, JsonNode(JsonPath::builtin("config/newHorizonsHeroes")));
		loaded->overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS_PERKS, JsonNode(JsonPath::builtin("config/newHorizonsPerks")));
		JsonNode rules(JsonPath::builtin("config/newHorizonsMagic"));
		resistanceRulesForTests::optIn(rules);
		loaded->overrideGameSetting(EGameSettings::MAGIC_NEW_HORIZONS, rules);
	}

	static SpellID chaos() { return SpellID(SpellID::decode("new-horizons:shieldOfChaos")); }
	static SpellID holyWrath() { return SpellID(SpellID::decode("new-horizons:holyWrath")); }

	void prepareCaster(int spellPower, bool paradox)
	{
		startGame();
		ASSERT_NE(chaos(), SpellID::NONE);
		giveArtifact(attackerSideHero, ArtifactID::SPELLBOOK, ArtifactPosition::SPELLBOOK);
		attackerSideHero->addSpellToSpellbook(chaos());
		attackerSideHero->setPrimarySkill(PrimarySkill::SPELL_POWER, spellPower, ChangeValueMode::ABSOLUTE);
		attackerSideHero->setPrimarySkill(PrimarySkill::KNOWLEDGE, 100, ChangeValueMode::ABSOLUTE);
		setTestSpellPointTotal(attackerSideHero, 1000);
		if(paradox)
		{
			const SecondarySkill skill(SecondarySkill::decode("new-horizons:chaosMagic"));
			attackerSideHero->setSecSkillLevel(skill, MasteryLevel::EXPERT, ChangeValueMode::ABSOLUTE);
		}
		startBattle();
		BattleUnitsChanged remove;
		remove.battleID = BattleID(0);
		for(const auto * unit : battle()->battleGetAllUnits(false))
			remove.changedStacks.emplace_back(unit->unitId(), UnitChanges::EOperation::REMOVE);
		gameHandler->sendAndApply(remove);
		friendly = addStack(BattleSide::ATTACKER, creatureByName("core:pikeman"), BattleHex(3, 5), 1000);
		enemy = addStack(BattleSide::DEFENDER, creatureByName("core:peasant"), BattleHex(12, 5), 1000);
		beginCombat();
		if(paradox)
		{
			auto & state = const_cast<newHorizonsHeroes::PerkState &>(attackerSideHero->getPerkState());
			perkStateFixture::editSelected(state, [](auto & selected)
			{
				std::erase_if(selected, [](const auto & selection) { return selection.skillId == "new-horizons:chaosMagic"; });
			});
			perkStateFixture::selectWithPrerequisites(state, "new-horizons:chaosMagic", "new-horizons:chaosMagic.paradoxShield");
			state.validate();
			ASSERT_TRUE(attackerSideHero->hasActivePerk("new-horizons:chaosMagic", "new-horizons:chaosMagic.paradoxShield"));
		}
	}

	bool castShield(const CStack * target)
	{
		BattleAction action;
		action.actionType = EActionType::HERO_SPELL;
		action.side = BattleSide::ATTACKER;
		action.spell = chaos();
		action.aimToUnit(target);
		return gameHandler->battles->makePlayerBattleAction(BattleID(0), PlayerColor(0), action);
	}

	std::shared_ptr<const Bonus> shieldBonus(const CStack * unit, BonusType type, BonusSubtypeID subtype = BonusSubtypeID()) const
	{
		const auto bonuses = unit->getAllBonuses(Selector::source(BonusSource::SPELL_EFFECT, BonusSourceID(chaos()))
			.And(Selector::typeSubtype(type, subtype)));
		return !bonuses || bonuses->empty() ? nullptr : bonuses->front();
	}

	int64_t holyWrathDamage(const CStack * target) const
	{
		spells::BattleCast cast(battle(), attackerSideHero, spells::Mode::HERO, holyWrath().toSpell());
		return holyWrath().toSpell()->battleMechanics(&cast)->adjustEffectValue(target);
	}

	DamageEstimation blow(const CStack * attacker, const CStack * defender) const
	{
		return battle()->calculateDmgRange(BattleAttackInfo(attacker, defender, 0, false));
	}

	void pierce(int32_t basisPoints)
	{
		friendly->addNewBonus(std::make_shared<Bonus>(BonusDuration::PERMANENT, BonusType::RESISTANCE_PENETRATION,
			BonusSource::OTHER, basisPoints, BonusSourceID(), resistance::subtypeFor(resistance::Kind::MELEE)));
	}

	static int tideValue(const CStack * stack, BonusType type, std::optional<BonusSubtypeID> subtype = std::nullopt)
	{
		int total = 0;
		if(const auto bonuses = stack->getBonuses(CSelector(newHorizonsElementalTides::isTideBonus)))
			for(const auto & bonus : *bonuses)
				if(bonus->type == type && (!subtype || bonus->subtype == *subtype))
					total += static_cast<int>(bonus->val);
		return total;
	}
};

TEST_F(ResistanceRealCastTest, AnOrdinaryShieldOfChaosIsMeleeResistanceThatPenetrationLowers)
{
	ASSERT_NO_FATAL_FAILURE(prepareCaster(50, false));
	const auto before = blow(friendly, enemy);
	ASSERT_EQ(before.resistanceUsedBasisPoints, 0);
	ASSERT_TRUE(castShield(enemy));
	const auto physical = shieldBonus(enemy, BonusType::PHYSICAL_DAMAGE_REDUCTION_BASIS_POINTS);
	ASSERT_NE(physical, nullptr);
	EXPECT_EQ(physical->val, 5750);
	EXPECT_NE(physical->stacking, resistance::PARADOX_SHIELD_STACKING);
	EXPECT_FALSE(resistance::ignoresPenetration(*enemy));
	// Spell Power 50: 35 + 0.15 x 50 = 42.5 points.
	EXPECT_EQ(blow(friendly, enemy).resistanceUsedBasisPoints, 4250);
	EXPECT_EQ(blow(friendly, enemy).damage.max, resistance::applyToDamage(before.damage.max, 4250));
	pierce(1000);
	EXPECT_EQ(blow(friendly, enemy).resistanceUsedBasisPoints, 3250);
	// The magic resolver: penetration of a magical hit lowers what the shield's spell-damage bonus gives.
	resistance::MagicHit spellHit;
	spellHit.target = enemy;
	const auto & captured = battle()->getBattle()->getMagicRules();
	const auto unpierced = resistance::usedForMagicHit(captured, spellHit);
	ASSERT_TRUE(unpierced.has_value());
	ASSERT_GT(*unpierced, 1000);
	spellHit.penetrationOfTheHitBasisPoints = 1000;
	EXPECT_EQ(resistance::usedForMagicHit(captured, spellHit), *unpierced - 1000);
}

TEST_F(ResistanceRealCastTest, AParadoxShieldMarksThePhysicalBonusAddsNoPointsToItAndIgnoresPenetration)
{
	ASSERT_NO_FATAL_FAILURE(prepareCaster(200, true));
	const auto before = blow(friendly, enemy);
	const auto magicalBefore = holyWrathDamage(enemy);
	ASSERT_TRUE(castShield(enemy));
	const auto physical = shieldBonus(enemy, BonusType::PHYSICAL_DAMAGE_REDUCTION_BASIS_POINTS);
	const auto magical = shieldBonus(enemy, BonusType::SPELL_DAMAGE_REDUCTION_BASIS_POINTS, BonusSubtypeID(SpellSchool::ANY));
	ASSERT_NE(physical, nullptr);
	ASSERT_NE(magical, nullptr);
	// The physical bonus: the spell's own 80%, no +10, and the marker.
	EXPECT_EQ(physical->val, 8000);
	EXPECT_EQ(physical->stacking, resistance::PARADOX_SHIELD_STACKING);
	// The spell-damage bonus keeps the older number with the perk's points; a
	// hero's spell reads it as one Magic Resistance source, at most the cap.
	EXPECT_EQ(magical->val, 9000);
	EXPECT_NE(magical->stacking, resistance::PARADOX_SHIELD_STACKING);
	EXPECT_EQ(holyWrathDamage(enemy), resistance::applyToDamage(magicalBefore, 5000));
	EXPECT_TRUE(resistance::ignoresPenetration(*enemy));
	EXPECT_FALSE(resistance::ignoresPenetration(*friendly));
	EXPECT_EQ(blow(friendly, enemy).resistanceUsedBasisPoints, 5000);
	EXPECT_EQ(blow(friendly, enemy).damage.max, resistance::applyToDamage(before.damage.max, 5000));
	pierce(2500);
	EXPECT_EQ(blow(friendly, enemy).resistanceUsedBasisPoints, 5000);
	// The magic resolver: a Paradox Shield gives up nothing to the penetration of a magical hit either.
	resistance::MagicHit spellHit;
	spellHit.target = enemy;
	const auto & captured = battle()->getBattle()->getMagicRules();
	const auto unpierced = resistance::usedForMagicHit(captured, spellHit);
	ASSERT_TRUE(unpierced.has_value());
	EXPECT_EQ(*unpierced, 5000);
	spellHit.penetrationOfTheHitBasisPoints = 2500;
	spellHit.dealer = friendly;
	EXPECT_EQ(resistance::usedForMagicHit(captured, spellHit), 5000);
	const auto explained = resistance::forMagicHit(captured, spellHit);
	ASSERT_TRUE(explained.has_value());
	EXPECT_EQ(explained->usedBasisPoints, 5000);
	EXPECT_EQ(explained->penetrationBasisPoints, 0);
	// The marker goes with the spell.
	advanceRound();
	advanceRound();
	EXPECT_EQ(shieldBonus(enemy, BonusType::PHYSICAL_DAMAGE_REDUCTION_BASIS_POINTS), nullptr);
	EXPECT_FALSE(resistance::ignoresPenetration(*enemy));
	EXPECT_EQ(blow(friendly, enemy).resistanceUsedBasisPoints, 0);
}

TEST_F(ResistanceRealCastTest, TheEarthTideRoundGivesItsRidersDefenseBesideTheirResistance)
{
	startGame();
	attackerSideHero->setHeroType(HeroTypeID(HeroTypeID::decode("core:brissa")));
	attackerSideHero->setSecSkillLevel(SecondarySkill(SecondarySkill::decode(newHorizonsElementalAttunement::SKILL_ID)), 3,
		ChangeValueMode::ABSOLUTE);
	startBattle();
	auto * water = addStack(BattleSide::ATTACKER, creatureByName("core:waterElemental"), BattleHex(86), 10);
	auto * earth = addStack(BattleSide::ATTACKER, creatureByName("core:earthElemental"), BattleHex(120), 10);
	auto * foe = addStack(BattleSide::DEFENDER, creatureByName("core:pikeman"), BattleHex(121), 10);
	ASSERT_NO_FATAL_FAILURE(beginCombat());
	ASSERT_TRUE(newHorizonsElementalTides::battleHasTides(*battle()));
	const auto defense = [](const CStack * stack) { return tideValue(stack, BonusType::PRIMARY_SKILL, BonusSubtypeID(PrimarySkill::DEFENSE)); };
	const auto reach = [this](int32_t round)
	{
		while(battle()->getRound() < round)
			ASSERT_NO_FATAL_FAILURE(endRound());
	};
	const auto offTide = blow(foe, earth);
	EXPECT_EQ(offTide.resistanceUsedBasisPoints, 0);
	EXPECT_EQ(defense(earth), 0);
	ASSERT_NO_FATAL_FAILURE(reach(3));
	// The Water tide's own Defense is untouched and the Earth riders have none yet.
	EXPECT_EQ(defense(water), 7);
	EXPECT_EQ(defense(earth), 0);
	ASSERT_NO_FATAL_FAILURE(reach(4));
	EXPECT_EQ(tideValue(earth, BonusType::PHYSICAL_DAMAGE_REDUCTION_BASIS_POINTS), 3500);
	EXPECT_EQ(defense(earth), 6);
	EXPECT_EQ(defense(water), 0);
	const auto onTide = blow(foe, earth);
	// 35% of the older rules is 20 points, and the Defense lowers the blow before it.
	EXPECT_EQ(onTide.resistanceUsedBasisPoints, 2000);
	EXPECT_LT(onTide.damage.max, resistance::applyToDamage(offTide.damage.max, 2000));
	ASSERT_NO_FATAL_FAILURE(reach(5));
	EXPECT_EQ(defense(earth), 0);
	EXPECT_EQ(blow(foe, earth).resistanceUsedBasisPoints, 0);
}
