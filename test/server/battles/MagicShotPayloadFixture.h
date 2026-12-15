/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "HeroCommandFixture.h"
#include "../../battle/ResistanceTestRules.h"
#include "../../../AI/BattleAI/HypotheticBattle.h"
#include "../../../lib/CPlayerState.h"
#include "../../../lib/CSkillHandler.h"
#include "../../../lib/IGameSettings.h"
#include "../../../lib/battle/BattleAction.h"
#include "../../../lib/battle/BattleAttackInfo.h"
#include "../../../lib/battle/CPlayerBattleCallback.h"
#include "../../../lib/battle/NewHorizonsArchery.h"
#include "../../../lib/battle/NewHorizonsCombatSkills.h"
#include "../../../lib/battle/resistance/DamageClassification.h"
#include "../../../lib/battle/resistance/ResistanceCollect.h"
#include "../../../lib/bonuses/Bonus.h"
#include "../../../lib/gameState/CGameState.h"
#include "../../../lib/mapObjects/CGTownInstance.h"
#include <vcmi/Environment.h>

#include <initializer_list>
#include <memory>
#include <string>
#include <utility>

class MagicShotPayloadFixture : public HeroCommandFixture
{
	class ProjectionEnvironment final : public Environment
	{
		std::shared_ptr<CGameState> state;
	public:
		explicit ProjectionEnvironment(std::shared_ptr<CGameState> game) : state(std::move(game)) {}
		const Services * services() const override { return LIBRARY; }
		const BattleCb * battle(const BattleID & id) const override { return state->getBattle(id); }
		const GameCb * game() const override { return state.get(); }
	};

protected:
	CStack * shooter = nullptr;
	CStack * target = nullptr;

	void mapLoaded(CMap * map) override
	{
		HeroCommandFixture::mapLoaded(map);
		JsonNode rules(JsonPath::builtin("config/newHorizonsMagic"));
		resistanceRulesForTests::optIn(rules);
		map->overrideGameSetting(EGameSettings::MAGIC_NEW_HORIZONS, rules);
		map->overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS_PERKS, JsonNode(JsonPath::builtin("config/newHorizonsPerks")));
	}

	void world(bool fortified = false)
	{
		ASSERT_NO_FATAL_FAILURE(startGame(fortified));
		for(auto * hero : {attackerSideHero, defenderSideHero})
			hero->addNewBonus(std::make_shared<Bonus>(BonusDuration::ONE_BATTLE, BonusType::LEADERSHIP,
				BonusSource::OTHER, 100000, BonusSourceID()));
	}

	static void learn(CGHeroInstance * hero, const std::string & skill, std::initializer_list<const char *> perks)
	{
		const auto id = SecondarySkill(SecondarySkill::decode(skill));
		ASSERT_TRUE(id.hasValue());
		int rank = 0;
		for(const auto * suffix : perks)
		{
			const auto perk = skill + "." + suffix;
			hero->setSecSkillLevel(id, ++rank, ChangeValueMode::ABSOLUTE);
			hero->applyPerkSelection({skill, perk});
			ASSERT_TRUE(hero->hasActivePerk(skill, perk)) << perk;
		}
	}

	static std::shared_ptr<Bonus> grant(CStack * unit, BonusType type, int value, const BonusSubtypeID & subtype = BonusSubtypeID())
	{
		auto bonus = std::make_shared<Bonus>(BonusDuration::ONE_BATTLE, type, BonusSource::OTHER,
			value, BonusSourceID(), subtype);
		unit->addNewBonus(bonus);
		return bonus;
	}

	void field(const char * creature = "core:archer", BattleHex destination = BattleHex(rightHex),
		const char * victim = "core:pikeman", const CGTownInstance * town = nullptr,
		int sourceCount = 100, int victimCount = 1000)
	{
		ASSERT_NO_FATAL_FAILURE(startBattle(town));
		ASSERT_TRUE(resistance::rulesActive(battle()->getMagicRules()));
		BattleUnitsChanged remove;
		remove.battleID = BattleID(0);
		for(const auto * unit : battle()->battleGetAllUnits(false))
			remove.changedStacks.emplace_back(unit->unitId(), UnitChanges::EOperation::REMOVE);
		gameHandler->sendAndApply(remove);
		shooter = addStack(BattleSide::ATTACKER, creatureByName(creature), BattleHex(leftHex - 5), sourceCount);
		target = addStack(BattleSide::DEFENDER, creatureByName(victim), destination, victimCount);
		ASSERT_NE(shooter, nullptr);
		ASSERT_NE(target, nullptr);
		for(auto * unit : {shooter, target})
		{
			forceMaximumDamage(unit);
			grant(unit, BonusType::NO_LUCK, 1);
			grant(unit, BonusType::NO_MORALE, 1);
		}
		grant(shooter, BonusType::STACKS_INITIATIVE_BASE, 1000);
	}

	void begin()
	{
		ASSERT_NO_FATAL_FAILURE(beginCombat());
		ASSERT_EQ(battle()->battleActiveUnit(), shooter);
	}

	DamageRange shot() const
	{
		return battle()->calculateDmgRange(BattleAttackInfo(shooter, target, 0, true)).damage;
	}

	bool submit(const BattleAction & action, PlayerColor owner = PlayerColor(0))
	{
		return gameHandler->battles->makePlayerBattleAction(BattleID(0), owner, action);
	}

	void combinedArms()
	{
		attackerSideHero->setPrimarySkill(PrimarySkill::ATTACK, 95, ChangeValueMode::ABSOLUTE);
		ASSERT_NO_FATAL_FAILURE(learn(attackerSideHero, "new-horizons:command", {"aggressiveCommander", "combinedArms"}));
		ASSERT_TRUE(heroCommands::hasCombinedArms(attackerSideHero));
	}

	void expectProjection(const BattleAttackInfo & live, bool bothHeroes = false)
	{
		ProjectionEnvironment environment(gameState());
		std::shared_ptr<CBattleInfoCallback> view;
		if(bothHeroes)
			view = std::shared_ptr<CBattleInfoCallback>(gameState(), battle());
		else
			view = std::make_shared<CPlayerBattleCallback>(battle(), battle()->battleGetOwner(live.attacker));
		auto board = std::make_shared<HypotheticBattle>(&environment, view);
		const auto actor = board->getForUpdate(live.attacker->unitId());
		const auto victim = board->getForUpdate(live.defender->unitId());
		BattleAttackInfo copy(actor.get(), victim.get(), 0, live.shooting);
		copy.retaliation = live.retaliation;
		copy.luckyStrike = live.luckyStrike;
		if(live.relentlessAssaultDamagePercent > 0)
		{
			copy.relentlessAssaultDamagePercent = board->battleGetRelentlessAssaultDamagePercent(actor.get(), victim.get());
			EXPECT_EQ(copy.relentlessAssaultDamagePercent, live.relentlessAssaultDamagePercent);
		}
		copy.archeryRangedDamageMultiplierPercent = live.archeryRangedDamageMultiplierPercent;
		ASSERT_EQ(copy.physicalDamage, live.physicalDamage);
		ASSERT_EQ(copy.magicShot, live.magicShot);
		const auto expected = battle()->calculateDmgRange(live);
		const auto projected = board->calculateDmgRange(copy);
		EXPECT_EQ(projected.damage.min, expected.damage.min);
		EXPECT_EQ(projected.damage.max, expected.damage.max);
		EXPECT_EQ(projected.attackerOrderCause, expected.attackerOrderCause);
	}

	void expectShots(int count = 1)
	{
		const BattleAttackInfo live(shooter, target, 0, true);
		ASSERT_TRUE(live.magicShot);
		ASSERT_FALSE(live.physicalDamage);
		ASSERT_TRUE(battle()->battleCanShootAction(shooter, target->getPosition()));
		ASSERT_NO_FATAL_FAILURE(expectProjection(live));
		const auto forecast = shot();
		ASSERT_EQ(forecast.min, forecast.max);
		ASSERT_GT(forecast.min, 0);
		const auto before = target->getAvailableHealth();
		ASSERT_GT(before, count * forecast.max);
		const auto shots = shooter->shots.available();
		server.attacks.clear();
		ASSERT_TRUE(submit(BattleAction::makeShotAttack(shooter, target)));
		ASSERT_EQ(server.attacks.size(), static_cast<size_t>(count));
		for(const auto & packet : server.attacks)
		{
			EXPECT_TRUE(packet.shot());
			EXPECT_EQ(packet.stackAttacking, shooter->unitId());
			ASSERT_EQ(packet.bsa.size(), 1u);
			EXPECT_EQ(packet.bsa.front().stackAttacked, target->unitId());
			EXPECT_EQ(packet.bsa.front().damageKind, battle::DamageKind::MAGIC);
			EXPECT_EQ(packet.bsa.front().damageAmount, forecast.min);
		}
		EXPECT_EQ(shooter->shots.available(), shots - count);
		EXPECT_EQ(before - target->getAvailableHealth(), count * forecast.min);
	}
};
