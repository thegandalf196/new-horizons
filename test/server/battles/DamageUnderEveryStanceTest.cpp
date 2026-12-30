/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "HeroCommandFixture.h"

#include "../../../lib/GameLibrary.h"
#include "../../../lib/battle/BattleAttackInfo.h"
#include "../../../lib/battle/SideInBattle.h"
#include "../../../lib/modding/CModHandler.h"
#include "../../../lib/spells/CSpell.h"
#include "../../../lib/spells/ISpellMechanics.h"

namespace
{
/// What a stance does to one kind of attack: points added to the damage bonus or to the Resistance, or a factor.
struct StanceEffect
{
	double damagePoints = 0;
	double resistancePoints = 0;
	double factor = 1;
};

struct StanceRow
{
	HeroCommand stance;
	StanceEffect ownAttack;
	StanceEffect ownRetaliation;
	StanceEffect ownShot;
	StanceEffect meleeTaken;
	StanceEffect shotTaken;
	double spellTaken;
};

std::string rowName(const ::testing::TestParamInfo<StanceRow> & row)
{
	return heroCommands::key(row.param.stance);
}
}

/// The fixture of all battle tests begins without a stance. These run every kind of damage for an army that begins the
/// battle in one, with a hero of no attributes: 10% (Spread Out 15%) at a price of 10%.
class DamageUnderEveryStanceTest : public HeroCommandFixture, public ::testing::WithParamInterface<StanceRow>
{
protected:
	CStack * ours = nullptr;
	CStack * ourArchers = nullptr;
	CStack * theirs = nullptr;
	CStack * theirArchers = nullptr;

	void SetUp() override
	{
		HeroCommandFixture::SetUp();
		if(!vstd::contains(LIBRARY->modh->getActiveMods(), GameConstants::NEW_HORIZONS_MOD_SCOPE))
			GTEST_SKIP() << "Requires the New Horizons module";
	}

	/// The defending side has the stance; the lines stand hand to hand and nobody has moved.
	void prepare()
	{
		startGame();
		keepDefaultStance = true;
		defenderSideHero->openingStance = GetParam().stance;
		giveArtifact(attackerSideHero, ArtifactID::SPELLBOOK, ArtifactPosition::SPELLBOOK);
		for(const auto spell : {SpellID::MAGIC_ARROW, SpellID::LIGHTNING_BOLT})
			attackerSideHero->addSpellToSpellbook(spell);
		setTestSpellPointTotal(attackerSideHero, 1000);
		startBattle();
		ours = addStack(BattleSide::DEFENDER, creatureByName("core:angel"), BattleHex(rightHex), 1000);
		theirs = addStack(BattleSide::ATTACKER, creatureByName("core:angel"), BattleHex(leftHex), 1000);
		ourArchers = addStack(BattleSide::DEFENDER, CreatureID::ARCHER, BattleHex(5, 2), 10000);
		theirArchers = addStack(BattleSide::ATTACKER, CreatureID::ARCHER, BattleHex(9, 8), 10000);
		for(auto * stack : {ours, theirs, ourArchers, theirArchers})
			forceMaximumDamage(stack);
		beginCombat();
		ASSERT_EQ(battle()->getStance(BattleSide::DEFENDER), GetParam().stance);
	}

	/// The same question for an army without a stance.
	template<typename Question> auto withoutStance(const Question & question)
	{
		auto & side = battle()->getSide(BattleSide::DEFENDER);
		const auto stance = std::exchange(side.stance, HeroCommand::NONE);
		const auto records = std::exchange(side.orderStates, {});
		const auto result = question();
		side.stance = stance;
		side.orderStates = records;
		return result;
	}

	int64_t damage(const CStack * from, const CStack * to, bool shooting, bool retaliation = false) const
	{
		BattleAttackInfo attack(from, to, 0, shooting);
		attack.retaliation = retaliation;
		return battle()->calculateDmgRange(attack).damage.max;
	}

	void train(const char * skill, int rank)
	{
		defenderSideHero->setSecSkillLevel(SecondarySkill(SecondarySkill::decode(skill)), rank, ChangeValueMode::ABSOLUTE);
	}

	void expectActionDealsTheForecast(const BattleAction & action, const CStack * from, const CStack * to, bool shooting)
	{
		const auto forecast = damage(from, to, shooting);
		ASSERT_LT(forecast, to->getAvailableHealth());
		server.attacks.clear();
		battle()->activeStack = from->unitId();
		ASSERT_TRUE(gameHandler->battles->makePlayerBattleAction(BattleID(0), battle()->sideToPlayer(from->unitSide()), action));
		ASSERT_FALSE(server.attacks.empty());
		ASSERT_EQ(server.attacks.front().stackAttacking, from->unitId());
		ASSERT_FALSE(server.attacks.front().bsa.empty());
		EXPECT_EQ(server.attacks.front().bsa.front().damageAmount, forecast);
	}
};

TEST_P(DamageUnderEveryStanceTest, EveryKindOfAttackHasItsGainAndPriceBesideTheSkills)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	const auto & row = GetParam();
	struct Kind { const char * name; const StanceEffect & effect; std::function<int64_t()> damage; };
	const std::vector<Kind> kinds{
		{"our attack", row.ownAttack, [&] { return damage(ours, theirs, false); }},
		{"our retaliation", row.ownRetaliation, [&] { return damage(ours, theirs, false, true); }},
		{"our shot", row.ownShot, [&] { return damage(ourArchers, theirs, true); }},
		{"their attack", row.meleeTaken, [&] { return damage(theirs, ours, false); }},
		{"their retaliation", row.meleeTaken, [&] { return damage(theirs, ours, false, true); }},
		{"their shot", row.shotTaken, [&] { return damage(theirArchers, ours, true); }}};
	std::vector<double> plain;
	for(const auto & kind : kinds)
		plain.push_back(static_cast<double>(withoutStance(kind.damage)));
	for(const bool trained : {false, true})
	{
		train("new-horizons:archery", trained ? 3 : 0);
		train("new-horizons:armorer", trained ? 3 : 0);
		for(size_t i = 0; i < kinds.size(); ++i)
		{
			ASSERT_GT(plain[i], 1000) << kinds[i].name;
			// What the skills alone make of it; the stance adds its points to theirs and its factor to the whole.
			const double bySkill = static_cast<double>(withoutStance(kinds[i].damage)) / plain[i];
			const auto & effect = kinds[i].effect;
			const double expected = plain[i] * (bySkill + effect.damagePoints - effect.resistancePoints) * effect.factor;
			EXPECT_NEAR(static_cast<double>(kinds[i].damage()), expected, 3)
				<< kinds[i].name << (trained ? " with" : " without") << " Archery and Armorer";
		}
	}
	EXPECT_LT(static_cast<double>(withoutStance(kinds[3].damage)), plain[3]) << "Armorer did count";
	EXPECT_GT(static_cast<double>(withoutStance(kinds[2].damage)), plain[2]) << "Archery did count";
}

TEST_P(DamageUnderEveryStanceTest, TheServersBlowsAreTheForecastOnes)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	blockRetaliation(ours);
	blockRetaliation(theirs);
	expectActionDealsTheForecast(BattleAction::makeMeleeAttack(theirs, ours->getPosition(), theirs->getPosition()), theirs, ours, false);
	expectActionDealsTheForecast(BattleAction::makeMeleeAttack(ours, theirs->getPosition(), ours->getPosition()), ours, theirs, false);
	expectActionDealsTheForecast(BattleAction::makeShotAttack(theirArchers, ours), theirArchers, ours, true);
	expectActionDealsTheForecast(BattleAction::makeShotAttack(ourArchers, theirs), ourArchers, theirs, true);
}

TEST_P(DamageUnderEveryStanceTest, ACastSpellDealsItsForecastWithTheStancesShare)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	for(const auto id : {SpellID::MAGIC_ARROW, SpellID::LIGHTNING_BOLT})
	{
		const auto * spell = SpellID(id).toSpell();
		const auto forecast = [&]
		{
			spells::BattleCast cast(battle(), attackerSideHero, spells::Mode::HERO, spell);
			return spell->battleMechanics(&cast)->adjustEffectValue(ours);
		};
		const auto plain = withoutStance(forecast);
		ASSERT_GT(plain, 0);
		const auto expected = forecast();
		EXPECT_NEAR(static_cast<double>(expected), static_cast<double>(plain) * GetParam().spellTaken, 1) << spell->getJsonKey();
		const auto before = ours->getAvailableHealth();
		ASSERT_TRUE(castOn(attackerSideHero, id, ours)) << spell->getJsonKey();
		EXPECT_EQ(before - ours->getAvailableHealth(), expected) << spell->getJsonKey();
		advanceRound(); // One spell a round.
	}
}

INSTANTIATE_TEST_SUITE_P(Stances, DamageUnderEveryStanceTest, ::testing::Values(
	StanceRow{HeroCommand::HOLD_THE_LINE, {0, 0, 0.9}, {0, 0, 0.9}, {0, 0, 0.9}, {0, 0.1, 1}, {0, 0.1, 1}, 1.0},
	StanceRow{HeroCommand::PRESS_THE_ATTACK, {0.1, 0, 1}, {}, {}, {0, 0, 1.1}, {0, 0, 1.1}, 1.0},
	StanceRow{HeroCommand::SPREAD_OUT, {}, {}, {}, {0, 0, 1.1}, {0, 0, 0.85}, 0.85},
	StanceRow{HeroCommand::VOLLEY, {}, {}, {0.1, 0, 1}, {}, {0, 0, 1.1}, 1.1}), rowName);
