/*
 * NewHorizonsBreakthroughDefendReductionTest.cpp, part of VCMI engine
 * License: GNU General Public License v2.0 or later; see license.txt
 */
#include "StdInc.h"
#include "../../PerkStateFixture.h"
#include "../../PerkTestSetup.h"

#include "HeroCommandFixture.h"

#include "../../../lib/CSkillHandler.h"
#include "../../../lib/GameConstants.h"
#include "../../../lib/battle/CBattleInfoCallback.h"
#include "../../../lib/battle/CPlayerBattleCallback.h"
#include "../../../lib/battle/NewHorizonsBattlecraft.h"
#include "../../../lib/callback/GameRandomizer.h"
#include "../../../lib/entities/hero/CHeroClass.h"
#include "../../../lib/entities/hero/CHeroHandler.h"
#include "../../../lib/entities/hero/NewHorizonsHeroRules.h"
#include "../../../lib/mapObjects/CGHeroInstance.h"
#include "../../../lib/modding/CModHandler.h"

namespace
{
constexpr auto OFFENSE = "new-horizons:offense";
constexpr auto BREAKTHROUGH = "new-horizons:offense.breakthrough";
constexpr auto BATTLECRAFT = "new-horizons:battlecraft";

class NewHorizonsBreakthroughDefendReductionTest : public HeroCommandFixture
{
protected:
	void mapLoaded(CMap * map) override
	{
		HeroCommandFixture::mapLoaded(map);
		map->overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS_PERKS,
			JsonNode(JsonPath::builtin("config/newHorizonsPerks")));
	}

	void acceptPerk(CGHeroInstance * hero, std::string_view skillId, std::string_view perkId)
	{
		const std::string skill(skillId);
		const std::string perk(perkId);
		const auto rankLookup = [hero](const std::string & id)
		{
			return hero->getPerkSkillRank(id);
		};
		for(uint64_t seed = 0; seed < perkTestSetup::seedLimit(hero->getPerkState(), 4096); ++seed)
		{
			const auto offers = perkTestSetup::forSkill(hero->getPerkState(), skill, rankLookup, seed, hero->getPerkOfferWeightContext());
			for(size_t choice = 0; choice < offers.size(); ++choice)
			{
				if(offers[choice].selection.skillId != skill || offers[choice].selection.perkId != perk)
					continue;
				gameHandler->levelUpHero(hero, offers, choice, seed, false);
				ASSERT_TRUE(hero->hasActivePerk(skill, perk));
				return;
			}
		}
		FAIL() << "The active perk was not legally offered: " << perk;
	}

	void selectBreakthrough()
	{
		const auto decodedOffense = SecondarySkill::decode(OFFENSE);
		ASSERT_GE(decodedOffense, 0);
		const auto offense = SecondarySkill(decodedOffense);
		attackerSideHero->setSecSkillLevel(offense, MasteryLevel::BASIC, ChangeValueMode::ABSOLUTE);
		acceptPerk(attackerSideHero, OFFENSE, "new-horizons:offense.shockAssault");
		attackerSideHero->setSecSkillLevel(offense, MasteryLevel::ADVANCED, ChangeValueMode::ABSOLUTE);
		acceptPerk(attackerSideHero, OFFENSE, BREAKTHROUGH);
	}

	template<typename F>
	auto withoutBreakthrough(F && calculate)
	{
		const auto saved = attackerSideHero->getPerkState().getSelected();
		auto & mutableState = const_cast<newHorizonsHeroes::PerkState &>(attackerSideHero->getPerkState());
		perkStateFixture::editSelected(mutableState, [&](auto & selected)
		{
			std::erase_if(selected, [](const auto & selection)
			{
				return selection.skillId == OFFENSE && selection.perkId == BREAKTHROUGH;
			});
		});
		const auto result = calculate();
		mutableState.replaceSelected(saved);
		return result;
	}

	bool defend(CStack * stack)
	{
		battle()->activeStack = stack->unitId();
		return gameHandler->battles->makePlayerBattleAction(BattleID(0), stack->unitOwner(),
			BattleAction::makeDefend(stack));
	}
};
}


TEST_F(NewHorizonsBreakthroughDefendReductionTest, LegalBreakthroughScalesBattlecraftDefendAndMatchesAttackAndDetachedPreview)
{
	startGame();
	ASSERT_NO_FATAL_FAILURE(selectBreakthrough());
	const auto battlecraft = SecondarySkill(SecondarySkill::decode(BATTLECRAFT));
	defenderSideHero->setSecSkillLevel(battlecraft, MasteryLevel::EXPERT, ChangeValueMode::ABSOLUTE);
	acceptPerk(defenderSideHero, BATTLECRAFT, "new-horizons:battlecraft.entrench");
	ASSERT_EQ(newHorizonsBattlecraft::defendReductionPercent(defenderSideHero), 20);

	startBattle();
	auto * attacker = addStack(BattleSide::ATTACKER, creatureByName("core:angel"), BattleHex(80), 1000);
	auto * defender = addStack(BattleSide::DEFENDER, creatureByName("core:angel"), BattleHex(81), 1000);
	forceMaximumDamage(attacker);
	blockRetaliation(attacker);
	beginCombat();
	ASSERT_TRUE(defend(defender));
	ASSERT_TRUE(defender->defended());

	const BattleAttackInfo attackInfo(attacker, defender, 0, false);
	// Real Defend also changes Creature Defense, which Breakthrough already
	// pierces. Isolate the new reduction channel without removing that stance.
	defenderSideHero->setSecSkillLevel(battlecraft, MasteryLevel::NONE, ChangeValueMode::ABSOLUTE);
	const auto beforeReduction = battle()->calculateDmgRange(attackInfo).damage;
	const auto baselineBeforeReduction = withoutBreakthrough([&]
	{
		return battle()->calculateDmgRange(attackInfo).damage;
	});
	defenderSideHero->setSecSkillLevel(battlecraft, MasteryLevel::EXPERT, ChangeValueMode::ABSOLUTE);
	const auto withBreakthrough = battle()->calculateDmgRange(attackInfo).damage;
	const auto baseline = withoutBreakthrough([&]
	{
		return battle()->calculateDmgRange(attackInfo).damage;
	});
	ASSERT_GT(baseline.max, 0);
	// Battlecraft and Entrench give 20; Breakthrough takes 15 points off.
	EXPECT_NEAR(withBreakthrough.max, beforeReduction.max * 0.95, 1.0);
	EXPECT_NEAR(baseline.max, baselineBeforeReduction.max * 0.8, 1.0);

	BattleAttackInfo ranged(attacker, defender, 0, true);
	BattleAttackInfo nonPhysical(attacker, defender, 0, false);
	nonPhysical.physicalDamage = false;
	const auto rangedWithBreakthrough = battle()->calculateDmgRange(ranged).damage;
	const auto rangedWithoutBreakthrough = withoutBreakthrough([&]
	{
		return battle()->calculateDmgRange(ranged).damage;
	});
	EXPECT_EQ(rangedWithBreakthrough.min, rangedWithoutBreakthrough.min);
	EXPECT_EQ(rangedWithBreakthrough.max, rangedWithoutBreakthrough.max);
	const auto nonPhysicalWithBreakthrough = battle()->calculateDmgRange(nonPhysical).damage;
	const auto nonPhysicalWithoutBreakthrough = withoutBreakthrough([&]
	{
		return battle()->calculateDmgRange(nonPhysical).damage;
	});
	EXPECT_EQ(nonPhysicalWithBreakthrough.min, nonPhysicalWithoutBreakthrough.min);
	EXPECT_EQ(nonPhysicalWithBreakthrough.max, nonPhysicalWithoutBreakthrough.max);

	const auto firstPacket = server.attacks.size();
	ASSERT_TRUE(attack(attacker, defender->getPosition()));
	const auto accepted = std::find_if(server.attacks.begin() + static_cast<std::ptrdiff_t>(firstPacket),
		server.attacks.end(), [attacker, defender](const BattleAttack & packet)
	{
		return packet.stackAttacking == attacker->unitId() && !packet.counter()
			&& std::ranges::any_of(packet.bsa, [defender](const BattleStackAttacked & hit)
			{
				return hit.stackAttacked == defender->unitId();
			});
		});
	ASSERT_NE(accepted, server.attacks.end());
	const auto hit = std::find_if(accepted->bsa.begin(), accepted->bsa.end(), [defender](const BattleStackAttacked & item)
	{
		return item.stackAttacked == defender->unitId();
	});
	ASSERT_NE(hit, accepted->bsa.end());
	EXPECT_EQ(hit->damageAmount, withBreakthrough.max);
}
