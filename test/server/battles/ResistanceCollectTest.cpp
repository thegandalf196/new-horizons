/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"

#include "BattleTestFixture.h"

#include "../../../lib/CBonusTypeHandler.h"
#include "../../../lib/CStack.h"
#include "../../../lib/battle/resistance/ResistanceCollect.h"
#include "../../../lib/battle/resistance/ResistanceValue.h"
#include "../../../lib/bonuses/Bonus.h"
#include "../../../lib/bonuses/OwnedBonusPayloads.h"
#include "../../../lib/entities/artifact/CArtifactInstance.h"
#include "../../../lib/json/JsonBonus.h"
#include "../../../lib/json/JsonNode.h"
#include "../../../lib/mapObjects/CGHeroInstance.h"
#include "../../../lib/networkPacks/PacksForClientBattle.h"
#include "../../../lib/serializer/CMemorySerializer.h"
#include "../../../lib/texts/CGeneralTextHandler.h"

// With data: a fixture creature granted Resistance and penetration by its JSON
// abilities, from the bonus loader through the battle unit to the resolved
// breakdown. Nothing in the game grants Resistance yet and no damage reads it.

class ResistanceCollectTest : public BattleTestFixture
{
protected:
	const CStack * warded = nullptr;
	const CStack * plain = nullptr;

	void SetUp() override
	{
		BattleTestFixture::SetUp();
		startGame();
		startBattle();
		warded = addStack(BattleSide::ATTACKER, creatureByName("vcmi-test:testResistanceWarded"), BattleHex(leftHex), 10);
		plain = addStack(BattleSide::DEFENDER, creatureByName("core:pikeman"), BattleHex(rightHex), 10);
		ASSERT_NE(warded, nullptr);
		ASSERT_NE(plain, nullptr);
	}

	static std::shared_ptr<Bonus> spellBonus(BonusType type, resistance::Kind kind, int32_t basisPoints)
	{
		return std::make_shared<Bonus>(BonusDuration::ONE_BATTLE, type, BonusSource::SPELL_EFFECT, basisPoints,
			BonusSourceID(SpellID(SpellID::SHIELD)), resistance::subtypeFor(kind));
	}

	static resistance::Source extra(int32_t basisPoints)
	{
		resistance::Source result;
		result.label = "this attack";
		result.basisPoints = basisPoints;
		return result;
	}
};

TEST_F(ResistanceCollectTest, ACreatureWithoutModifiersHasNoResistance)
{
	for(const auto kind : {resistance::Kind::MELEE, resistance::Kind::RANGED, resistance::Kind::MAGIC})
	{
		const auto breakdown = resistance::displayed(*plain, kind);
		EXPECT_EQ(breakdown.kind, kind);
		EXPECT_TRUE(breakdown.sources.empty());
		EXPECT_EQ(breakdown.effectiveBasisPoints, 0);
		EXPECT_EQ(breakdown.usedBasisPoints, 0);
	}
}

TEST_F(ResistanceCollectTest, JsonAbilitiesBecomeSourcesOfTheirOwnKind)
{
	const auto melee = resistance::displayed(*warded, resistance::Kind::MELEE);
	ASSERT_EQ(melee.sources.size(), 1u);
	EXPECT_EQ(melee.sources.front().basisPoints, 2500);
	EXPECT_EQ(melee.sources.front().sourceType, BonusSource::CREATURE_ABILITY);
	EXPECT_EQ(melee.sources.front().label, "Test Warded Ones");
	EXPECT_FALSE(melee.sources.front().situational);
	EXPECT_EQ(melee.effectiveBasisPoints, 2500);

	EXPECT_EQ(resistance::displayed(*warded, resistance::Kind::RANGED).effectiveBasisPoints, 1500);
}

TEST_F(ResistanceCollectTest, SourcesAddUpAndOnlyTheResultIsCapped)
{
	const auto magic = resistance::displayed(*warded, resistance::Kind::MAGIC);
	ASSERT_EQ(magic.sources.size(), 2u);
	EXPECT_EQ(magic.rawBasisPoints, 6000);
	EXPECT_EQ(magic.effectiveBasisPoints, resistance::EFFECTIVE_CAP_BASIS_POINTS);
	EXPECT_TRUE(magic.capped());
	// The contributions keep their own values.
	EXPECT_EQ(magic.sources[0].basisPoints + magic.sources[1].basisPoints, 6000);
}

TEST_F(ResistanceCollectTest, ATemporarySourceAddsAndItsRemovalResolvesAgain)
{
	auto * unit = const_cast<CStack *>(warded);
	const auto shield = spellBonus(BonusType::RESISTANCE, resistance::Kind::RANGED, 2000);
	unit->addNewBonus(shield);
	const auto raised = resistance::displayed(*warded, resistance::Kind::RANGED);
	ASSERT_EQ(raised.sources.size(), 2u);
	EXPECT_EQ(raised.effectiveBasisPoints, 3500);
	const auto fromSpell = std::find_if(raised.sources.begin(), raised.sources.end(), [](const resistance::Source & source)
	{
		return source.sourceType == BonusSource::SPELL_EFFECT;
	});
	ASSERT_NE(fromSpell, raised.sources.end());
	EXPECT_EQ(fromSpell->basisPoints, 2000);
	EXPECT_FALSE(fromSpell->label.empty());
	// Another kind is untouched.
	EXPECT_EQ(resistance::displayed(*warded, resistance::Kind::MELEE).effectiveBasisPoints, 2500);

	unit->removeBonus(shield);
	EXPECT_EQ(resistance::displayed(*warded, resistance::Kind::RANGED).effectiveBasisPoints, 1500);
}

TEST_F(ResistanceCollectTest, SituationalSourcesCountInCombatButNotInTheDisplayedValue)
{
	const auto inCombat = resistance::resolveFor(*warded, resistance::Kind::RANGED, {}, {extra(1000)});
	ASSERT_EQ(inCombat.sources.size(), 2u);
	EXPECT_FALSE(inCombat.sources.front().situational);
	EXPECT_TRUE(inCombat.sources.back().situational);
	EXPECT_EQ(inCombat.effectiveBasisPoints, 2500);
	EXPECT_EQ(resistance::displayed(*warded, resistance::Kind::RANGED).effectiveBasisPoints, 1500);
}

TEST_F(ResistanceCollectTest, PenetrationIsSummedThenCappedByTheCapturedRule)
{
	const resistance::Rules rules{2500};
	const auto own = resistance::collectPenetration(warded, resistance::Kind::MAGIC, rules);
	ASSERT_EQ(own.sources.size(), 1u);
	EXPECT_EQ(own.rawBasisPoints, 1500);
	EXPECT_EQ(own.appliedBasisPoints, 1500);
	EXPECT_FALSE(own.capped());
	EXPECT_TRUE(resistance::collectPenetration(warded, resistance::Kind::MELEE, rules).sources.empty());

	const auto stacked = resistance::collectPenetration(warded, resistance::Kind::MAGIC, rules, {extra(2000)});
	EXPECT_EQ(stacked.rawBasisPoints, 3500);
	EXPECT_EQ(stacked.appliedBasisPoints, 2500);
	EXPECT_TRUE(stacked.capped());
	EXPECT_TRUE(stacked.sources.back().situational);

	// A ruleset that defines no cap has no penetration at all.
	EXPECT_EQ(resistance::collectPenetration(warded, resistance::Kind::MAGIC, resistance::Rules{}).appliedBasisPoints, 0);
	// No dealer: only what the damage instance itself carries.
	EXPECT_EQ(resistance::collectPenetration(nullptr, resistance::Kind::MAGIC, rules, {extra(700)}).appliedBasisPoints, 700);
}

TEST_F(ResistanceCollectTest, PenetrationIsSubtractedAfterTheCapOnResistance)
{
	const resistance::Rules rules{2500};
	const auto penetration = resistance::collectPenetration(warded, resistance::Kind::MAGIC, rules, {extra(2000)});
	const auto hit = resistance::resolveFor(*warded, resistance::Kind::MAGIC, penetration);
	EXPECT_EQ(hit.rawBasisPoints, 6000);
	EXPECT_EQ(hit.effectiveBasisPoints, 5000);
	EXPECT_EQ(hit.penetrationBasisPoints, 2500);
	EXPECT_EQ(hit.usedBasisPoints, 2500);
	EXPECT_EQ(resistance::applyToDamage(100, hit), 75);
	// The displayed statistic does not move.
	EXPECT_EQ(resistance::displayed(*warded, resistance::Kind::MAGIC).usedBasisPoints, 5000);
}

TEST_F(ResistanceCollectTest, ThePenetrationCapIsReadFromCapturedRules)
{
	JsonNode rules;
	EXPECT_EQ(resistance::Rules::fromCapturedRules(rules).penetrationCapBasisPoints, 0);
	rules["resistance"]["penetrationCapBasisPoints"].Integer() = 2500;
	EXPECT_EQ(resistance::Rules::fromCapturedRules(rules).penetrationCapBasisPoints, 2500);
	rules["resistance"]["penetrationCapBasisPoints"].Integer() = 9000;
	EXPECT_EQ(resistance::Rules::fromCapturedRules(rules).penetrationCapBasisPoints, resistance::EFFECTIVE_CAP_BASIS_POINTS);
	rules["resistance"]["penetrationCapBasisPoints"].Integer() = -5;
	EXPECT_EQ(resistance::Rules::fromCapturedRules(rules).penetrationCapBasisPoints, 0);
}

TEST_F(ResistanceCollectTest, EachResistanceIsDescribedByItsName)
{
	const auto text = [](BonusType type, resistance::Kind kind, int32_t basisPoints)
	{
		return LIBRARY->bth->bonusToString(spellBonus(type, kind, basisPoints));
	};
	EXPECT_EQ(text(BonusType::RESISTANCE, resistance::Kind::MELEE, 2500), "Melee Resistance +25%");
	EXPECT_EQ(text(BonusType::RESISTANCE, resistance::Kind::RANGED, 1250), "Ranged Resistance +12.5%");
	EXPECT_EQ(text(BonusType::RESISTANCE, resistance::Kind::MAGIC, 5000), "Magic Resistance +50%");
	EXPECT_EQ(text(BonusType::RESISTANCE_PENETRATION, resistance::Kind::MAGIC, 1000), "Magic Resistance penetration +10%");
	EXPECT_EQ(LIBRARY->generaltexth->translate(resistance::descriptionTextId(resistance::Kind::MELEE)), "Melee Resistance ${val.signedBasisPoints}");
	EXPECT_EQ(LIBRARY->bth->bonusToString(BonusType::RESISTANCE), "RESISTANCE");
}

TEST_F(ResistanceCollectTest, CurrentCopiesKeepTheBonusesAndOlderWritersRefuseThem)
{
	for(const auto type : {BonusType::RESISTANCE, BonusType::RESISTANCE_PENETRATION})
	{
		const auto bonus = spellBonus(type, resistance::Kind::MAGIC, 1250);
		EXPECT_NO_THROW(ownedBonusPayloads::copy({bonus}));
		CMemorySerializer old;
		old.oser.version = ESerializationVersion::NEW_HORIZONS_REINFORCED_MACHINES;
		EXPECT_THROW(bonus->serialize(old.oser), std::runtime_error);
		CMemorySerializer current;
		current.oser & *bonus;
		Bonus restored;
		current.iser & restored;
		EXPECT_EQ(restored.type, type);
		EXPECT_EQ(restored.subtype, resistance::subtypeFor(resistance::Kind::MAGIC));
		EXPECT_EQ(restored.val, 1250);
	}
}

TEST_F(ResistanceCollectTest, ASourceThatCannotBeNamedIsCountedWithAnEmptyLabel)
{
	auto * unit = const_cast<CStack *>(plain);
	int32_t expected = 0;
	for(const auto source : {BonusSource::ARTIFACT, BonusSource::SPELL_EFFECT, BonusSource::CREATURE_ABILITY,
		BonusSource::SECONDARY_SKILL, BonusSource::HERO_SPECIAL, BonusSource::OTHER})
	{
		// No id at all (as the Arcane Inspiration markers are built), the id of
		// another kind of entity, and a number no handler holds.
		for(const auto & id : {BonusSourceID(), BonusSourceID(ObjectInstanceID(1)), BonusSourceID(ArtifactID(1000000)),
			BonusSourceID(SpellID(1000000)), BonusSourceID(CreatureID(1000000)), BonusSourceID(SecondarySkill(1000000)),
			BonusSourceID(HeroTypeID(1000000))})
		{
			const auto bonus = std::make_shared<Bonus>(BonusDuration::ONE_BATTLE, BonusType::RESISTANCE, source, 100, id,
				resistance::subtypeFor(resistance::Kind::MELEE));
			bonus->stacking = "unnamed" + std::to_string(expected);
			EXPECT_NO_THROW(EXPECT_EQ(resistance::sourceLabel(*bonus), "")) << static_cast<int>(source);
			unit->addNewBonus(bonus);
			expected += 100;
		}
	}
	resistance::Breakdown shown;
	ASSERT_NO_THROW(shown = resistance::displayed(*plain, resistance::Kind::MELEE));
	EXPECT_EQ(shown.rawBasisPoints, expected);
	EXPECT_EQ(shown.sources.size(), static_cast<size_t>(expected / 100));
	EXPECT_NO_THROW(resistance::resolveFor(*plain, resistance::Kind::MELEE));
	EXPECT_NO_THROW(resistance::collectPenetration(plain, resistance::Kind::MELEE, resistance::Rules{2500}));
	EXPECT_EQ(resistance::rawBasisPointsOf(*plain, resistance::Kind::MELEE), expected);
}

TEST_F(ResistanceCollectTest, AnAbilityIsLabelledByItsName)
{
	auto titled = spellBonus(BonusType::RESISTANCE, resistance::Kind::RANGED, 2500);
	titled->source = BonusSource::CREATURE_ABILITY;
	titled->sid = BonusSourceID(creatureByName("core:pikeman"));
	titled->description.appendRawString("{Skeletal Anatomy}\nArrows pass between the bones.");
	EXPECT_EQ(resistance::sourceLabel(*titled), "Skeletal Anatomy");

	auto untitled = spellBonus(BonusType::RESISTANCE, resistance::Kind::RANGED, 2500);
	untitled->description.appendRawString("Heavenly Gale\nSecond line");
	EXPECT_EQ(resistance::sourceLabel(*untitled), "Heavenly Gale");
}

TEST_F(ResistanceCollectTest, TheValueOnlyPathAgreesWithTheBreakdown)
{
	const resistance::Rules rules{2500};
	for(const auto * unit : {warded, plain})
	{
		for(const auto kind : {resistance::Kind::MELEE, resistance::Kind::RANGED, resistance::Kind::MAGIC})
		{
			const auto shown = resistance::displayed(*unit, kind);
			EXPECT_EQ(resistance::rawBasisPointsOf(*unit, kind), shown.rawBasisPoints);
			EXPECT_EQ(resistance::effectiveBasisPointsOf(*unit, kind), shown.effectiveBasisPoints);
			const auto penetration = resistance::collectPenetration(warded, kind, rules, {extra(1200)});
			const auto applied = resistance::penetrationBasisPointsOf(warded, kind, rules, 1200);
			EXPECT_EQ(applied, penetration.appliedBasisPoints);
			EXPECT_EQ(resistance::usedBasisPointsOf(*unit, kind, applied, 700),
				resistance::resolveFor(*unit, kind, penetration, {extra(700)}).usedBasisPoints);
		}
	}
	EXPECT_EQ(resistance::penetrationBasisPointsOf(nullptr, resistance::Kind::MAGIC, rules, 700), 700);
	EXPECT_EQ(resistance::penetrationBasisPointsOf(warded, resistance::Kind::MAGIC, resistance::Rules{}), 0);
}

TEST_F(ResistanceCollectTest, OnlyPlainAdditiveValuesAreCounted)
{
	auto * unit = const_cast<CStack *>(plain);
	for(const auto valueType : {BonusValueType::BASE_NUMBER, BonusValueType::PERCENT_TO_ALL, BonusValueType::PERCENT_TO_BASE,
		BonusValueType::PERCENT_TO_SOURCE, BonusValueType::PERCENT_TO_TARGET_TYPE, BonusValueType::INDEPENDENT_MAX, BonusValueType::INDEPENDENT_MIN})
	{
		const auto bonus = spellBonus(BonusType::RESISTANCE, resistance::Kind::MAGIC, 3000);
		bonus->valType = valueType;
		bonus->stacking = "valueType" + std::to_string(static_cast<int>(valueType));
		EXPECT_FALSE(resistance::isCounted(*bonus));
		EXPECT_FALSE(resistance::contractViolation(bonus->valType, bonus->effectRange).empty());
		unit->addNewBonus(bonus);
	}
	const auto meleeOnly = spellBonus(BonusType::RESISTANCE, resistance::Kind::MAGIC, 3000);
	meleeOnly->effectRange = BonusLimitEffect::ONLY_MELEE_FIGHT;
	meleeOnly->stacking = "meleeOnly";
	EXPECT_FALSE(resistance::isCounted(*meleeOnly));
	EXPECT_FALSE(resistance::contractViolation(meleeOnly->valType, meleeOnly->effectRange).empty());
	unit->addNewBonus(meleeOnly);

	EXPECT_EQ(resistance::rawBasisPointsOf(*plain, resistance::Kind::MAGIC), 0);
	EXPECT_TRUE(resistance::displayed(*plain, resistance::Kind::MAGIC).sources.empty());

	const auto counted = spellBonus(BonusType::RESISTANCE, resistance::Kind::MAGIC, 1000);
	EXPECT_TRUE(resistance::isCounted(*counted));
	EXPECT_TRUE(resistance::contractViolation(counted->valType, counted->effectRange).empty());
	unit->addNewBonus(counted);
	EXPECT_EQ(resistance::effectiveBasisPointsOf(*plain, resistance::Kind::MAGIC), 1000);
}

TEST_F(ResistanceCollectTest, TheLoaderRefusesAResistanceBonusThatBreaksTheValueContract)
{
	const auto parsed = [](const char * field, const char * value)
	{
		JsonNode config;
		config["type"].String() = "RESISTANCE";
		config["subtype"].String() = "resistanceMelee";
		config["val"].Integer() = 2500;
		if(field)
			config[field].String() = value;
		config.setModScope("core");
		return JsonUtils::parseBonus(config);
	};
	EXPECT_EQ(parsed(nullptr, nullptr)->type, BonusType::RESISTANCE);
	EXPECT_EQ(parsed("valueType", "ADDITIVE_VALUE")->type, BonusType::RESISTANCE);
	EXPECT_EQ(parsed("valueType", "PERCENT_TO_ALL")->type, BonusType::NONE);
	EXPECT_EQ(parsed("valueType", "INDEPENDENT_MAX")->type, BonusType::NONE);
	EXPECT_EQ(parsed("valueType", "BASE_NUMBER")->type, BonusType::NONE);
	EXPECT_EQ(parsed("effectRange", "ONLY_MELEE_FIGHT")->type, BonusType::NONE);
}

TEST_F(ResistanceCollectTest, ANegativeTotalIsNoResistanceAndIsWrittenWithOneSign)
{
	auto * unit = const_cast<CStack *>(warded);
	unit->addNewBonus(spellBonus(BonusType::RESISTANCE, resistance::Kind::RANGED, -4000));
	const auto shown = resistance::displayed(*warded, resistance::Kind::RANGED);
	EXPECT_EQ(shown.rawBasisPoints, -2500);
	EXPECT_EQ(shown.effectiveBasisPoints, 0);
	EXPECT_EQ(shown.usedBasisPoints, 0);
	EXPECT_EQ(resistance::usedBasisPointsOf(*warded, resistance::Kind::RANGED), 0);
	EXPECT_EQ(resistance::applyToDamage(100, shown), 100);
	EXPECT_EQ(LIBRARY->bth->bonusToString(spellBonus(BonusType::RESISTANCE, resistance::Kind::RANGED, -500)), "Ranged Resistance -5%");
	EXPECT_EQ(LIBRARY->bth->bonusToString(spellBonus(BonusType::RESISTANCE_PENETRATION, resistance::Kind::MELEE, -1250)), "Melee Resistance penetration -12.5%");
}

TEST_F(ResistanceCollectTest, AHeroAndAnArtifactGrantResistanceToUnitsClonesAndWarMachines)
{
	const auto fromSkill = std::make_shared<Bonus>(BonusDuration::PERMANENT, BonusType::RESISTANCE, BonusSource::SECONDARY_SKILL, 1500,
		BonusSourceID(SecondarySkill(SecondarySkill::ARMORER)), resistance::subtypeFor(resistance::Kind::MELEE));
	attackerSideHero->addNewBonus(fromSkill);
	giveArtifact(attackerSideHero, ArtifactID(ArtifactID::SPELLBOOK), ArtifactPosition::SPELLBOOK);
	auto * worn = attackerSideHero->getArt(ArtifactPosition::SPELLBOOK);
	ASSERT_NE(worn, nullptr);
	const_cast<CArtifactInstance *>(worn)->addNewBonus(std::make_shared<Bonus>(BonusDuration::PERMANENT, BonusType::RESISTANCE,
		BonusSource::ARTIFACT, 1000, BonusSourceID(worn->getTypeId()), resistance::subtypeFor(resistance::Kind::MELEE)));

	const auto * ownUnit = addStack(BattleSide::ATTACKER, creatureByName("core:pikeman"), BattleHex(leftHex + GameConstants::BFIELD_WIDTH), 10);
	const auto * machine = addStack(BattleSide::ATTACKER, creatureByName("core:ballista"), BattleHex(leftHex + 2 * GameConstants::BFIELD_WIDTH), 1);
	ASSERT_NE(ownUnit, nullptr);
	ASSERT_NE(machine, nullptr);

	const auto shown = resistance::displayed(*ownUnit, resistance::Kind::MELEE);
	EXPECT_EQ(shown.effectiveBasisPoints, 2500);
	ASSERT_EQ(shown.sources.size(), 2u);
	for(const auto & source : shown.sources)
		EXPECT_FALSE(source.label.empty()) << "a Skill and an artifact have names";
	EXPECT_EQ(resistance::effectiveBasisPointsOf(*machine, resistance::Kind::MELEE), 2500);
	// The creature's own sources and the hero's add up.
	EXPECT_EQ(resistance::effectiveBasisPointsOf(*warded, resistance::Kind::MELEE), 5000);
	EXPECT_EQ(resistance::rawBasisPointsOf(*warded, resistance::Kind::MELEE), 5000);
	// The other side receives nothing.
	EXPECT_EQ(resistance::effectiveBasisPointsOf(*plain, resistance::Kind::MELEE), 0);

	BattleUnitsChanged cloneUpdate;
	cloneUpdate.battleID = BattleID(0);
	cloneUpdate.changedStacks.emplace_back(warded->unitId(), UnitChanges::EOperation::UPDATE);
	cloneUpdate.changedStacks.back().data = warded->acquireState()->save();
	cloneUpdate.changedStacks.back().data["state"]["cloned"].Bool() = true;
	gameHandler->sendAndApply(cloneUpdate);
	ASSERT_TRUE(warded->isClone());
	EXPECT_EQ(resistance::effectiveBasisPointsOf(*warded, resistance::Kind::MELEE), 5000);
	EXPECT_EQ(resistance::effectiveBasisPointsOf(*warded, resistance::Kind::RANGED), 1500);

	attackerSideHero->removeBonus(fromSkill);
	EXPECT_EQ(resistance::effectiveBasisPointsOf(*ownUnit, resistance::Kind::MELEE), 1000);
}
