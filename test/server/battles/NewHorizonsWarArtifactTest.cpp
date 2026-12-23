/*
 * NewHorizonsWarArtifactTest.cpp, part of VCMI engine
 * License: GNU General Public License v2.0 or later; see license.txt
 */
#include "StdInc.h"
#include "HeroCommandFixture.h"

#include "../../../lib/GameConstants.h"
#include "../../../lib/bonuses/BonusList.h"
#include "../../../lib/modding/CModHandler.h"
#include "../../../lib/spells/BattleSpellMechanics.h"
#include "../../../lib/spells/CSpell.h"
#include "../../../lib/spells/IncomingMagicalDamage.h"

namespace
{
/// Artifacts that act in battle: opening spells and protection against named spells.
class NewHorizonsWarArtifactTest : public HeroCommandFixture
{
protected:
	void SetUp() override
	{
		HeroCommandFixture::SetUp();
		if(!vstd::contains(LIBRARY->modh->getActiveMods(), GameConstants::NEW_HORIZONS_MOD_SCOPE))
			GTEST_SKIP() << "Requires the New Horizons content module";
	}

	void mapLoaded(CMap * loaded) override
	{
		HeroCommandFixture::mapLoaded(loaded);
		loaded->overrideGameSetting(EGameSettings::MAGIC_NEW_HORIZONS,
			JsonNode(JsonPath::builtin("config/newHorizonsMagic")));
		loaded->overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS_PERKS,
			JsonNode(JsonPath::builtin("config/newHorizonsPerks")));
	}

	static SpellID spell(const std::string & key)
	{
		return SpellID(SpellID::decode(key));
	}

	void startBattleWearing(const char * artifact, ArtifactPosition slot)
	{
		startGame();
		// Strong enough that a spell's own rule would last longer than the item's rounds.
		attackerSideHero->setPrimarySkill(PrimarySkill::SPELL_POWER, 80, ChangeValueMode::ABSOLUTE);
		giveArtifact(attackerSideHero, ArtifactID(ArtifactID::decode(artifact)), slot);
		startBattle();
	}

	/// Rounds left of the effect a spell put on the stack; -1 when it has none.
	static int roundsLeft(const CStack * stack, const std::string & key)
	{
		const auto effects = stack->getAllBonuses(Selector::source(BonusSource::SPELL_EFFECT, BonusSourceID(spell(key))));
		int rounds = -1;
		for(const auto & effect : *effects)
			rounds = std::max<int>(rounds, (effect->duration & BonusDuration::N_TURNS) ? effect->turnsRemain : 1000);
		return rounds;
	}

	/// The enemy hero's spell can affect this stack of the wearer.
	bool enemySpellReaches(const std::string & key, const CStack * stack)
	{
		spells::BattleCast cast(battle(), defenderSideHero, spells::Mode::HERO, spell(key).toSpell());
		return spell(key).toSpell()->battleMechanics(&cast)->isReceptive(stack);
	}
};
}

TEST_F(NewHorizonsWarArtifactTest, ArmorOfTheDamnedOpensWithFourCursesForThreeRounds)
{
	ASSERT_NO_FATAL_FAILURE(startBattleWearing("core:armorOfTheDamned", ArtifactPosition::TORSO));
	const auto * enemy = addStack(BattleSide::DEFENDER, creatureByName("core:angel"), BattleHex(rightHex), 100);
	const auto * own = addStack(BattleSide::ATTACKER, creatureByName("core:angel"), BattleHex(leftHex), 100);
	beginCombat();
	EXPECT_EQ(roundsLeft(enemy, "core:weakness"), -1);
	for(const auto * key : {"core:slow", "core:curse", "core:misfortune", "new-horizons:frailty"})
	{
		EXPECT_EQ(roundsLeft(enemy, key), 3) << key;
		EXPECT_EQ(roundsLeft(own, key), -1) << key;
	}
	ASSERT_EQ(battle()->battleGetRound(), 1);
	advanceRound();
	advanceRound();
	for(const auto * key : {"core:slow", "core:curse", "core:misfortune", "new-horizons:frailty"})
		EXPECT_EQ(roundsLeft(enemy, key), 1) << key << " still holds in the third round";
	advanceRound();
	for(const auto * key : {"core:slow", "core:curse", "core:misfortune", "new-horizons:frailty"})
		EXPECT_EQ(roundsLeft(enemy, key), -1) << key << " is over in the fourth round";
}

TEST_F(NewHorizonsWarArtifactTest, MagicResistanceWeakensTheCursesOfTheArmorOfTheDamned)
{
	ASSERT_NO_FATAL_FAILURE(startBattleWearing("core:armorOfTheDamned", ArtifactPosition::TORSO));
	const auto * plain = addStack(BattleSide::DEFENDER, creatureByName("core:angel"), BattleHex(rightHex), 100);
	auto * resistant = addStack(BattleSide::DEFENDER, creatureByName("core:angel"), BattleHex(rightHex - 2 * GameConstants::BFIELD_WIDTH), 100);
	resistant->addNewBonus(std::make_shared<Bonus>(BonusDuration::PERMANENT, BonusType::MAGIC_RESISTANCE,
		BonusSource::OTHER, 40, BonusSourceID()));
	beginCombat();
	for(const auto * key : {"core:slow", "core:curse", "core:misfortune", "new-horizons:frailty"})
		EXPECT_EQ(roundsLeft(plain, key), 3) << key;
	// The game's rule for every hostile effect: numbers shrink, on/off effects end sooner.
	for(const auto * key : {"core:slow", "new-horizons:frailty"})
		EXPECT_EQ(roundsLeft(resistant, key), 3) << key;
	for(const auto * key : {"core:curse", "core:misfortune"})
		EXPECT_EQ(roundsLeft(resistant, key), 2) << key;
	const auto slowed = [](const CStack * stack)
	{
		int percent = 0;
		const auto effects = stack->getAllBonuses(Selector::source(BonusSource::SPELL_EFFECT, BonusSourceID(spell("core:slow"))));
		for(const auto & effect : *effects)
			percent = std::min(percent, effect->val);
		return percent;
	};
	EXPECT_LT(slowed(plain), slowed(resistant));
	EXPECT_LT(slowed(resistant), 0);
}

TEST_F(NewHorizonsWarArtifactTest, PendantOfLifeStopsPlagueAndLifeDrain)
{
	ASSERT_NO_FATAL_FAILURE(startBattleWearing("core:pendantOfLife", ArtifactPosition::NECK));
	const auto * own = addStack(BattleSide::ATTACKER, creatureByName("core:pikeman"), BattleHex(leftHex), 100);
	beginCombat();
	EXPECT_FALSE(enemySpellReaches("new-horizons:plague", own));
	EXPECT_FALSE(enemySpellReaches("new-horizons:lifeDrain", own));
	EXPECT_TRUE(enemySpellReaches("new-horizons:holyWrath", own));
}

TEST_F(NewHorizonsWarArtifactTest, PendantOfDeathShieldsOnlyUndeadFromHolyWrathAndFire)
{
	ASSERT_NO_FATAL_FAILURE(startBattleWearing("core:pendantOfDeath", ArtifactPosition::NECK));
	const auto * undead = addStack(BattleSide::ATTACKER, creatureByName("core:skeleton"), BattleHex(leftHex), 100);
	const auto * living = addStack(BattleSide::ATTACKER, creatureByName("core:pikeman"), BattleHex(leftHex - 2 * GameConstants::BFIELD_WIDTH), 100);
	beginCombat();
	EXPECT_FALSE(enemySpellReaches("new-horizons:holyWrath", undead));
	EXPECT_TRUE(enemySpellReaches("new-horizons:holyWrath", living));
	EXPECT_EQ(spells::incomingElementPercent(*undead, SpellDamageElement::FIRE), -25);
	EXPECT_EQ(spells::incomingElementPercent(*undead, SpellDamageElement::WATER), 0);
	EXPECT_EQ(spells::incomingElementPercent(*living, SpellDamageElement::FIRE), 0);
	const auto fireDamage = [&](const CStack * stack)
	{
		return spell("core:fireball").toSpell()->adjustRawDamage(defenderSideHero, stack, 1000);
	};
	EXPECT_EQ(fireDamage(living), 1000);
	EXPECT_EQ(fireDamage(undead), 750);
}

TEST_F(NewHorizonsWarArtifactTest, PendantOfFreeWillStopsPuppetMasterAndPolymorph)
{
	ASSERT_NO_FATAL_FAILURE(startBattleWearing("core:pendantOfFreeWill", ArtifactPosition::NECK));
	const auto * own = addStack(BattleSide::ATTACKER, creatureByName("core:pikeman"), BattleHex(leftHex), 100);
	beginCombat();
	EXPECT_FALSE(enemySpellReaches("new-horizons:puppetMaster", own));
	EXPECT_FALSE(enemySpellReaches("new-horizons:polymorph", own));
	EXPECT_TRUE(enemySpellReaches("new-horizons:confusion", own));
}
