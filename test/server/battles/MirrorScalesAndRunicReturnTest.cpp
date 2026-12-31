/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "ResistanceHostileEffectsFixture.h"

#include "../../../lib/spells/MirrorScales.h"
#include "../../../lib/spells/RunicReturn.h"
#include "../../../lib/spells/SpellHitNotes.h"
#include "../../../lib/spells/effects/Effect.h"
#include "../../../lib/battle/CPlayerBattleCallback.h"

// The two roll-free reflections of the Resistance rules: Mirror Scales turn
// the first hostile single-target hero spell of a battle onto the nearest
// enemy stack, and the Runic return sends the damage Magic Resistance kept
// out back to the nearest enemy stack. Neither draws from the generator.

namespace
{
std::shared_ptr<Bonus> scalesTestBonus(BonusType type, int32_t value)
{
	return std::make_shared<Bonus>(BonusDuration::PERMANENT, type, BonusSource::OTHER, value, BonusSourceID());
}
}

class MirrorScalesAndRunicReturnTest : public ResistanceHostileEffectsTest
{
protected:
	CStack * bearer = nullptr;
	CStack * neighbour = nullptr;

	/// The bearer stands on the defender's side, its enemy right next to it,
	/// far from every other stack of the attacker's army.
	void place(const char * bearerCreature, int32_t bearerCount)
	{
		bearer = addStack(BattleSide::DEFENDER, creatureByName(bearerCreature), BattleHex(10, 9), bearerCount);
		neighbour = addStack(BattleSide::ATTACKER, creatureByName("core:pikeman"), BattleHex(9, 9), 100);
		ASSERT_NE(bearer, nullptr);
		ASSERT_NE(neighbour, nullptr);
	}

	int64_t open(SpellID spell, const CStack * target) const
	{
		spells::BattleCast cast(battle(), attackerSideHero, spells::Mode::HERO, spell.toSpell());
		return spell.toSpell()->battleMechanics(&cast)->adjustEffectValue(target);
	}

	int64_t prevented(SpellID spell, const CStack * target) const
	{
		spells::BattleCast cast(battle(), attackerSideHero, spells::Mode::HERO, spell.toSpell());
		return spell.toSpell()->battleMechanics(&cast)->magicResistancePreventedDamage(target);
	}

	void runicBearer(int32_t magicResistance)
	{
		place("core:pikeman", 100);
		bearer->addNewBonus(scalesTestBonus(BonusType::NATIVE_RESISTANCE_REFLECTION, 20));
		bearer->addNewBonus(scalesTestBonus(BonusType::MAGIC_RESISTANCE, magicResistance));
	}
};

TEST_F(MirrorScalesAndRunicReturnTest, TheFirstHostileSpellIsTurnedToTheNearestEnemyWithoutADraw)
{
	prepare(SpellID::LIGHTNING_BOLT, 0);
	place("core:fairieDragon", 5);
	ASSERT_TRUE(newHorizonsMirrorScales::ready(*bearer));
	EXPECT_EQ(newHorizonsMirrorScales::nearestEnemy(*battle(), *bearer), neighbour);
	const auto dragonHealth = bearer->getAvailableHealth();
	const auto neighbourHealth = neighbour->getAvailableHealth();
	const auto generator = savedRandomizer();

	ASSERT_TRUE(castAgain(SpellID::LIGHTNING_BOLT, bearer));
	EXPECT_EQ(bearer->getAvailableHealth(), dragonHealth);
	EXPECT_LT(neighbour->getAvailableHealth(), neighbourHealth);
	EXPECT_FALSE(newHorizonsMirrorScales::ready(*bearer));
	EXPECT_EQ(savedRandomizer(), generator);

	// Once per battle: the second spell lands on the dragon.
	const auto neighbourAfter = neighbour->getAvailableHealth();
	ASSERT_TRUE(castAgain(SpellID::LIGHTNING_BOLT, bearer));
	EXPECT_LT(bearer->getAvailableHealth(), dragonHealth);
	EXPECT_EQ(neighbour->getAvailableHealth(), neighbourAfter);
}

TEST_F(MirrorScalesAndRunicReturnTest, AnAreaSpellIsNotTurnedAndLeavesTheScalesReady)
{
	equipCaster = [](CGHeroInstance & hero)
	{
		hero.addSpellToSpellbook(SpellID::FIREBALL);
	};
	prepare(SpellID::LIGHTNING_BOLT, 0);
	place("core:fairieDragon", 5);
	const auto dragonHealth = bearer->getAvailableHealth();
	ASSERT_TRUE(castAgainAt(SpellID::FIREBALL, spells::Target{spells::Destination(bearer->getPosition())}));
	EXPECT_LT(bearer->getAvailableHealth(), dragonHealth);
	EXPECT_TRUE(newHorizonsMirrorScales::ready(*bearer));
}

TEST_F(MirrorScalesAndRunicReturnTest, TheReturnIsWhatMagicResistanceKeptOutLessTheReceiversOwn)
{
	prepare(SpellID::LIGHTNING_BOLT, 0);
	runicBearer(50);
	neighbour->addNewBonus(scalesTestBonus(BonusType::MAGIC_RESISTANCE, 30));
	const auto whole = open(SpellID::LIGHTNING_BOLT, plain);
	ASSERT_GT(whole, 0);
	const auto kept = prevented(SpellID::LIGHTNING_BOLT, bearer);
	EXPECT_EQ(kept, whole - resistance::applyToDamage(whole, 5000));
	const auto bearerHealth = bearer->getAvailableHealth();
	const auto neighbourHealth = neighbour->getAvailableHealth();
	const auto generator = savedRandomizer();

	ASSERT_TRUE(castAgain(SpellID::LIGHTNING_BOLT, bearer));
	EXPECT_EQ(bearerHealth - bearer->getAvailableHealth(), resistance::applyToDamage(whole, 5000));
	EXPECT_EQ(neighbourHealth - neighbour->getAvailableHealth(), resistance::applyToDamage(kept, 3000));
	EXPECT_EQ(savedRandomizer(), generator);
}

TEST_F(MirrorScalesAndRunicReturnTest, AReturnedHitIsNeverReturnedAgain)
{
	prepare(SpellID::LIGHTNING_BOLT, 0);
	runicBearer(50);
	// The receiver bears the same return and Magic Resistance of its own.
	neighbour->addNewBonus(scalesTestBonus(BonusType::NATIVE_RESISTANCE_REFLECTION, 20));
	neighbour->addNewBonus(scalesTestBonus(BonusType::MAGIC_RESISTANCE, 30));
	const auto whole = open(SpellID::LIGHTNING_BOLT, plain);
	const auto bearerHealth = bearer->getAvailableHealth();
	ASSERT_TRUE(castAgain(SpellID::LIGHTNING_BOLT, bearer));
	EXPECT_EQ(bearerHealth - bearer->getAvailableHealth(), resistance::applyToDamage(whole, 5000));
}

TEST_F(MirrorScalesAndRunicReturnTest, AGroundedHitReturnsNothing)
{
	prepare(SpellID::LIGHTNING_BOLT, 0);
	runicBearer(50);
	bearer->addNewBonus(scalesTestBonus(BonusType::SPELL_GROUNDING, 5));
	const auto neighbourHealth = neighbour->getAvailableHealth();
	EXPECT_EQ(prevented(SpellID::LIGHTNING_BOLT, bearer), 0);
	ASSERT_TRUE(castAgain(SpellID::LIGHTNING_BOLT, bearer));
	EXPECT_EQ(neighbour->getAvailableHealth(), neighbourHealth);
}

TEST_F(MirrorScalesAndRunicReturnTest, TheRunicReturnIsForecastAsItIsDealt)
{
	prepare(SpellID::LIGHTNING_BOLT, 0);
	runicBearer(50);
	const auto healthBefore = neighbour->getAvailableHealth();
	ASSERT_TRUE(castAgain(SpellID::LIGHTNING_BOLT, bearer));
	EXPECT_LT(neighbour->getAvailableHealth(), healthBefore);
}

// The same bolt aimed at the receiver would do nothing, so the return does nothing either.
TEST_F(MirrorScalesAndRunicReturnTest, AnImmuneReceiverTakesNoReturn)
{
	prepare(SpellID::LIGHTNING_BOLT, 0);
	runicBearer(50);
	const std::vector<std::shared_ptr<Bonus>> immunities{
		scalesTestBonus(BonusType::LEVEL_SPELL_IMMUNITY, 5),
		std::make_shared<Bonus>(BonusDuration::PERMANENT, BonusType::SPELL_IMMUNITY, BonusSource::OTHER, 1,
			BonusSourceID(), BonusSubtypeID(SpellID(SpellID::LIGHTNING_BOLT))),
		scalesTestBonus(BonusType::SPELL_GROUNDING, 5)};
	for(const auto & immunity : immunities)
	{
		neighbour->addNewBonus(immunity);
		const auto bearerHealth = bearer->getAvailableHealth();
		const auto neighbourHealth = neighbour->getAvailableHealth();
		ASSERT_TRUE(castAgain(SpellID::LIGHTNING_BOLT, bearer));
		EXPECT_LT(bearer->getAvailableHealth(), bearerHealth);
		EXPECT_EQ(neighbour->getAvailableHealth(), neighbourHealth) << static_cast<int>(immunity->type);
		neighbour->removeBonus(immunity);
	}
	const auto neighbourHealth = neighbour->getAvailableHealth();
	ASSERT_TRUE(castAgain(SpellID::LIGHTNING_BOLT, bearer));
	EXPECT_LT(neighbour->getAvailableHealth(), neighbourHealth) << "Without an immunity it does return";
}

class MirrorScalesWithoutTheRulesTest : public MirrorScalesAndRunicReturnTest
{
protected:
	MirrorScalesWithoutTheRulesTest() { resistanceRules = false; }

	// The shipped magic rules carry the Resistance block: take it out.
	void mapLoaded(CMap * loaded) override
	{
		HeroCommandFixture::mapLoaded(loaded);
		JsonNode rules(JsonPath::builtin("config/newHorizonsMagic"));
		resistanceRulesForTests::optOut(rules);
		loaded->overrideGameSetting(EGameSettings::MAGIC_NEW_HORIZONS, rules);
	}
};

TEST_F(MirrorScalesWithoutTheRulesTest, NothingIsTurnedOrReturned)
{
	prepare(SpellID::LIGHTNING_BOLT, 0);
	place("core:fairieDragon", 5);
	spells::BattleCast cast(battle(), attackerSideHero, spells::Mode::HERO, SpellID(SpellID::LIGHTNING_BOLT).toSpell());
	const auto mechanics = SpellID(SpellID::LIGHTNING_BOLT).toSpell()->battleMechanics(&cast);
	EXPECT_EQ(newHorizonsMirrorScales::turnedTo(*mechanics, *bearer), nullptr);
	EXPECT_FALSE(newHorizonsRunicReturn::prepare(*mechanics, *bearer, 100).has_value());
}

TEST_F(MirrorScalesAndRunicReturnTest, TheTurnIsForecastOnTheReceiverAndLogged)
{
	prepare(SpellID::LIGHTNING_BOLT, 0);
	place("core:fairieDragon", 5);
	const auto * bolt = SpellID(SpellID::LIGHTNING_BOLT).toSpell();
	// The attacker's own view: the receiver is known before the cast.
	const auto player = std::make_shared<CPlayerBattleCallback>(battle(), attackerSideHero->getOwner());
	spells::BattleCast cast(player.get(), attackerSideHero, spells::Mode::HERO, bolt);
	const auto * receiver = newHorizonsMirrorScales::turnedTo(*bolt->battleMechanics(&cast), *player->battleGetUnitByID(bearer->unitId()));
	ASSERT_NE(receiver, nullptr);
	EXPECT_EQ(receiver->unitId(), neighbour->unitId());
	const auto forecast = player->getSpellEffectValue(bolt, attackerSideHero, spells::Mode::MAGIC_MIRROR, neighbour->getPosition());
	const auto health = neighbour->getAvailableHealth();

	ASSERT_TRUE(castAgain(SpellID::LIGHTNING_BOLT, bearer));
	EXPECT_EQ(neighbour->getAvailableHealth() - health, forecast->hpDelta);
	EXPECT_TRUE(std::ranges::any_of(server.battleLogLines, [](const std::string & line)
	{
		return line.find("Mirror Scales of the") != std::string::npos && line.find("Lightning Bolt") != std::string::npos
			&& line.find("Pikemen") != std::string::npos;
	}));
}

TEST_F(MirrorScalesAndRunicReturnTest, GroundingThatStopsTheDamageIsNamedInHoverAndLog)
{
	prepare(SpellID::LIGHTNING_BOLT, 0);
	place("core:pikeman", 100);
	bearer->addNewBonus(scalesTestBonus(BonusType::SPELL_GROUNDING, 2));
	const auto * bolt = SpellID(SpellID::LIGHTNING_BOLT).toSpell();
	spells::BattleCast cast(battle(), attackerSideHero, spells::Mode::HERO, bolt);
	const auto reason = spellHitNotes::zeroDamage(*bolt->battleMechanics(&cast), *bearer);
	EXPECT_EQ(spellHitNotes::hoverNote(reason), "no damage: Spell Grounding 2");
	ASSERT_TRUE(castAgain(SpellID::LIGHTNING_BOLT, bearer));
	EXPECT_TRUE(std::ranges::any_of(server.battleLogLines, [](const std::string & line)
	{
		return line.find("Spell Grounding of the Pikemen stopped the damage (Spell Grounding 2)") != std::string::npos;
	}));
}
