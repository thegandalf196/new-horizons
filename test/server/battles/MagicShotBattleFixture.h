/* Part of VCMI / New Horizons. GPL-2.0-or-later. See license.txt. */
#pragma once

#include "HeroCommandFixture.h"
#include "../../PerkTestSetup.h"
#include "../../battle/ResistanceTestRules.h"

#include "../../../lib/battle/BattleAttackInfo.h"
#include "../../../lib/battle/CPlayerBattleCallback.h"
#include "../../../lib/battle/NewHorizonsCombatSkills.h"

class MagicShotBattleFixture : public HeroCommandFixture
{
protected:
	static constexpr auto luckSkill = "new-horizons:luck";
	CStack * shooter = nullptr;
	CStack * victim = nullptr;
	int rollChance = 0;

	void mapLoaded(CMap * loaded) override
	{
		HeroCommandFixture::mapLoaded(loaded);
		JsonNode rules(JsonPath::builtin("config/newHorizonsMagic"));
		resistanceRulesForTests::optIn(rules);
		loaded->overrideGameSetting(EGameSettings::MAGIC_NEW_HORIZONS, rules);
		JsonNode chances;
		for(int i = 0; i < 10; ++i)
			chances.Vector().emplace_back(rollChance);
		loaded->overrideGameSetting(EGameSettings::COMBAT_GOOD_LUCK_CHANCE, chances);
		loaded->overrideGameSetting(EGameSettings::COMBAT_LUCK_DICE_SIZE, JsonNode(100));
	}

	void learnLuck(int level, const std::string & id)
	{
		auto * hero = attackerSideHero;
		hero->setSecSkillLevel(SecondarySkill(SecondarySkill::decode(luckSkill)), level, ChangeValueMode::ABSOLUTE);
		const auto rank = [hero](const std::string & key) { return hero->getPerkSkillRank(key); };
		const auto limit = perkTestSetup::seedLimit(hero->getPerkState(), 4096);
		for(uint64_t offerSeed = 0; offerSeed < limit; ++offerSeed)
		{
			const auto offer = perkTestSetup::forSkill(hero->getPerkState(), luckSkill, rank, offerSeed, hero->getPerkOfferWeightContext());
			const auto choice = std::ranges::find_if(offer, [&](const auto & entry)
			{
				return entry.selection.skillId == luckSkill && entry.selection.perkId == id;
			});
			if(choice == offer.end())
				continue;
			gameHandler->levelUpHero(hero, offer, std::distance(offer.begin(), choice), offerSeed, false);
			ASSERT_TRUE(hero->hasActivePerk(luckSkill, id));
			return;
		}
		FAIL() << "Missing legal Luck offer for " << id;
	}

	void prepareLuck(bool perfect)
	{
		ASSERT_NO_FATAL_FAILURE(learnLuck(MasteryLevel::BASIC, "new-horizons:luck.secondChance"));
		ASSERT_NO_FATAL_FAILURE(learnLuck(MasteryLevel::ADVANCED, "new-horizons:luck.serendipity"));
		if(perfect)
		{
			ASSERT_NO_FATAL_FAILURE(learnLuck(MasteryLevel::EXPERT, "new-horizons:luck.perfectFortune"));
		}
	}

	void startShots(bool cloud)
	{
		startBattle();
		BattleUnitsChanged remove;
		remove.battleID = BattleID(0);
		for(const auto * unit : battle()->battleGetAllUnits(false))
			remove.changedStacks.emplace_back(unit->unitId(), UnitChanges::EOperation::REMOVE);
		gameHandler->sendAndApply(remove);
		shooter = addStack(BattleSide::ATTACKER, creatureByName(cloud ? "core:lich" : "vcmi-test:testMagicShooter"),
			BattleHex(leftHex - 5), 200);
		victim = addStack(BattleSide::DEFENDER, creatureByName("core:swordsman"), BattleHex(rightHex), 10000);
		ASSERT_NE(shooter, nullptr);
		ASSERT_NE(victim, nullptr);
		if(cloud)
			shooter->addNewBonus(std::make_shared<Bonus>(BonusDuration::ONE_BATTLE, BonusType::MAGIC_SHOT, BonusSource::OTHER, 1, BonusSourceID()));
		forceMaximumDamage(shooter);
		beginCombat();
		BattleSetActiveStack active;
		active.battleID = BattleID(0);
		active.stack = shooter->unitId();
		active.reason = BattleUnitTurnReason::TURN_QUEUE;
		gameHandler->sendAndApply(active);
		ASSERT_TRUE(newHorizonsCombatSkills::bearsMagicShot(shooter));
		ASSERT_EQ(shooter->hasBonusOfType(BonusType::SPELL_LIKE_ATTACK), cloud);
	}

	void shootOnce()
	{
		const auto count = server.attacks.size();
		ASSERT_TRUE(gameHandler->battles->makePlayerBattleAction(BattleID(0), battle()->battleGetOwner(shooter),
			BattleAction::makeShotAttack(shooter, victim)));
		ASSERT_EQ(server.attacks.size(), count + 1);
		ASSERT_EQ(server.attacks.back().stackAttacking, shooter->unitId());
		ASSERT_TRUE(server.attacks.back().shot());
		ASSERT_FALSE(server.attacks.back().bsa.empty());
		EXPECT_EQ(server.attacks.back().bsa.front().stackAttacked, victim->unitId());
	}
};
