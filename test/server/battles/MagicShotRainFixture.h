/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "MagicShotStrikeFixture.h"
#include "../../../lib/battle/resistance/ResistanceCollect.h"

#include <array>

struct MagicShotRainGuard
{
	const char * name;
	int immunityLevel;
	bool orb;
	bool damageImmune;
	int percent;
};

inline constexpr std::array<MagicShotRainGuard, 5> magicShotRainGuards{{
	{"LevelFour", 4, false, false, 100},
	{"AllMagic", 5, false, false, 50},
	{"AllMagicWithOrb", 5, true, false, 100},
	{"DamageImmunity", 0, false, true, 0},
	{"DamageImmunityWithOrb", 5, true, true, 0}
}};

inline std::string magicShotRainGuardName(const ::testing::TestParamInfo<MagicShotRainGuard> & test)
{
	return test.param.name;
}

class MagicShotRainFixture : public MagicShotStrikeFixture, public ::testing::WithParamInterface<MagicShotRainGuard>
{
protected:
	static constexpr int guardCapacity = 5000;
	CStack * shooter = nullptr;
	CStack * primary = nullptr;
	CStack * secondary = nullptr;

	void prepareRain()
	{
		startGame();
		ASSERT_NO_FATAL_FAILURE(train(attackerSideHero, "archery", {"targetCaller", "highArc", "rainOfArrows"}));
		startBattle();
		shooter = addStack(BattleSide::ATTACKER, creatureByName("core:archer"), BattleHex(3, 5), 500);
		primary = addStack(BattleSide::DEFENDER, creatureByName("core:angel"), BattleHex(9, 5), 200);
		secondary = addStack(BattleSide::DEFENDER, creatureByName("core:pikeman"), BattleHex(10, 5), 1000);
		grant(shooter, BonusType::MAGIC_SHOT, 1);
		forceMaximumDamage(shooter);
		ASSERT_EQ(shooter->getTotalAttacks(true), 1);
		const auto magic = resistance::subtypeFor(resistance::Kind::MAGIC);
		grant(primary, BonusType::RESISTANCE, 5000, magic);
		// A transfer must not pass back through Magic Resistance at its destination.
		grant(secondary, BonusType::RESISTANCE, 5000, magic);
		const auto & guard = GetParam();
		if(guard.immunityLevel)
			grant(secondary, BonusType::LEVEL_SPELL_IMMUNITY, guard.immunityLevel);
		if(guard.damageImmune)
			grant(secondary, BonusType::MAGICAL_DAMAGE_IMMUNITY, 1);
		if(guard.orb)
			grant(secondary, BonusType::NEGATE_ALL_NATURAL_IMMUNITIES, 0, BonusCustomSubtype::immunityBattleWide);
		beginCombat();
		battle()->activeStack = shooter->unitId();
		Bonus marker(BonusDuration::N_TURNS, BonusType::GUARDIAN_SPIRIT, BonusSource::SPELL_EFFECT,
			guardCapacity, BonusSourceID(SpellID(SpellID::HASTE)));
		marker.turnsRemain = 3;
		SetStackEffect effect;
		effect.battleID = battle()->getBattleID();
		effect.toAdd.emplace_back(secondary->unitId(), std::vector<Bonus>{marker});
		gameHandler->sendAndApply(effect);
		ASSERT_EQ(secondary->guardianSpiritHitPoints, guardCapacity);
		ASSERT_EQ(secondary->guardianSpiritRoundsRemaining, 3);
		ASSERT_EQ(secondary->getKilled(), 0);
	}

	static void checkRainBody(const battle::CUnitState & received, int64_t initialHealth, int64_t expected)
	{
		EXPECT_EQ(initialHealth - received.getAvailableHealth(), expected);
		EXPECT_EQ(received.guardianSpiritHitPoints, guardCapacity);
		EXPECT_EQ(received.getHealth().getCasualtyCount(battle::DamageProvenance::SPELL), received.getKilled());
		EXPECT_EQ(received.getHealth().getCasualtyCount(battle::DamageProvenance::PHYSICAL_CREATURE), 0);
		if(expected > 0)
			EXPECT_GT(received.getKilled(), 0);
		else
			EXPECT_EQ(received.getKilled(), 0);
	}

	void checkServerRain()
	{
		const auto original = primary->getAvailableHealth();
		const auto neighborHealth = secondary->getAvailableHealth();
		const auto serial = battle()->getBattle()->getActivationSerial();
		ASSERT_NO_FATAL_FAILURE(shoot(shooter, primary));
		const auto & packet = server.attacks.back();
		ASSERT_EQ(packet.bsa.size(), 1u);
		const auto actual = original - primary->getAvailableHealth();
		ASSERT_EQ(packet.bsa.front().damageAmount, actual);
		EXPECT_EQ(packet.bsa.front().damageKind, battle::DamageKind::MAGIC);
		EXPECT_EQ(shooter->archeryRainOfArrowsActivationSerial, static_cast<int32_t>(serial));
		const auto transfer = actual * 35 / 100;
		ASSERT_GT(transfer, 2 * secondary->getMaxHealth());
		ASSERT_LT(transfer, guardCapacity);
		const auto expected = transfer * GetParam().percent / 100;
		checkRainBody(*secondary, neighborHealth, expected);
		int hits = 0;
		for(const auto & injury : server.injuries)
			for(const auto & hit : injury.stacks)
				if(hit.stackAttacked == secondary->unitId())
				{
					++hits;
					EXPECT_EQ(hit.attackerID, shooter->unitId());
					EXPECT_EQ(hit.damageKind, battle::DamageKind::MAGIC);
					EXPECT_EQ(hit.damageAmount, expected);
					EXPECT_EQ(hit.killedAmount, secondary->getKilled());
				}
		if(expected > 0)
		{
			EXPECT_EQ(hits, 1);
			EXPECT_TRUE(std::ranges::any_of(server.battleLogLines, [](const auto & line)
			{
				return line.starts_with("Rain of Arrows") && line.find("magical damage") != std::string::npos;
			}));
		}
		else
			EXPECT_LE(hits, 1);
	}
};
