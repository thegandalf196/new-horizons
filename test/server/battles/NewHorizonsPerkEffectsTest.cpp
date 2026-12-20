/*
 * NewHorizonsPerkEffectsTest.cpp, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later; see license.txt file
 */
#include "StdInc.h"
#include "HeroCommandFixture.h"
#include "../../../lib/CStack.h"
#include "../../../lib/battle/resistance/ResistanceCollect.h"
#include "../../../lib/bonuses/Bonus.h"
#include "../../../lib/bonuses/BonusParameters.h"
#include "../../../lib/entities/hero/NewHorizonsNecromancy.h"
#include "../../../lib/gameState/CGameState.h"
#include "../../../lib/mapObjects/CGHeroInstance.h"
#include "../../../lib/nativeRules/PreparedPilotRules.h"
#include "../../../lib/serializer/CMemorySerializer.h"
#include "../../../server/CGameHandler.h"
#include "../../../server/battles/BattleProcessor.h"

namespace
{
int32_t displayedResistance(const IBonusBearer & unit, resistance::Kind kind)
{
	return resistance::displayed(unit, kind).effectiveBasisPoints;
}
}

class NewHorizonsPerkEffectsTest : public HeroCommandFixture
{
protected:
	SecondarySkill necromancySkill() const
	{
		const auto id = SecondarySkill::decode(newHorizonsNecromancy::SKILL_ID);
		EXPECT_GE(id, 0);
		return SecondarySkill(id);
	}

	void grantNecromancyPerks(CGHeroInstance * hero, const std::vector<std::string> & perks)
	{
		const auto skill = necromancySkill();
		hero->setSecSkillLevel(skill, 3, ChangeValueMode::ABSOLUTE);
		for(const auto & perk : perks)
		{
			hero->applyPerkSelection({newHorizonsNecromancy::SKILL_ID, perk});
			ASSERT_TRUE(hero->hasActivePerk(newHorizonsNecromancy::SKILL_ID, perk));
		}
	}
};

TEST_F(NewHorizonsPerkEffectsTest, NecromancySkeletonLinePerksLoadFromDataWithoutDoubleCounting)
{
	startGame();
	ASSERT_NE(attackerSideHero->getPreparedPilotPerks(), nullptr);
	const auto & prepared = *attackerSideHero->getPreparedPilotPerks();
	for(const char * perkId : {
		newHorizonsNecromancy::DARK_CONVERSION_ID,
		newHorizonsNecromancy::CORPSE_PRESERVATION_ID,
		newHorizonsNecromancy::DEATH_LORD_ID,
		newHorizonsNecromancy::OSSUARY_ID,
		newHorizonsNecromancy::SOUL_HARVESTER_ID,
		"new-horizons:luck.fortuneSFavor"})
	{
		EXPECT_TRUE(prepared.hasPerkEffects(perkId)) << perkId;
	}

	// Split the 5 Necromancy Skeleton-line perks legally across two heroes (strict progression:
	// 1 Basic -> 1 Advanced -> 1 Expert per skill):
	// Attacker: Boneward (Basic) + Graveplate (Advanced) + Fortune's Favor (Luck Basic).
	// Defender: Death March (Basic) + Dead Man's Luck (Advanced) + Tomb Guard (Expert).
	grantNecromancyPerks(attackerSideHero, {
		newHorizonsNecromancy::DARK_CONVERSION_ID,
		newHorizonsNecromancy::DEATH_LORD_ID});
	const auto luckSkillId = SecondarySkill::decode("new-horizons:luck");
	ASSERT_GE(luckSkillId, 0);
	attackerSideHero->setSecSkillLevel(SecondarySkill(luckSkillId), 1, ChangeValueMode::ABSOLUTE);
	attackerSideHero->applyPerkSelection({"new-horizons:luck", "new-horizons:luck.fortuneSFavor"});
	ASSERT_TRUE(attackerSideHero->hasActivePerk("new-horizons:luck", "new-horizons:luck.fortuneSFavor"));

	grantNecromancyPerks(defenderSideHero, {
		newHorizonsNecromancy::CORPSE_PRESERVATION_ID,
		newHorizonsNecromancy::OSSUARY_ID,
		newHorizonsNecromancy::SOUL_HARVESTER_ID});

	attackerSideHero->clearSlots();
	defenderSideHero->clearSlots();
	ASSERT_TRUE(attackerSideHero->setCreature(SlotID(0), CreatureID(CreatureID::SKELETON), 50));
	ASSERT_TRUE(attackerSideHero->setCreature(SlotID(1), creatureByName("core:skeletonWarrior"), 50));
	ASSERT_TRUE(attackerSideHero->setCreature(SlotID(2), creatureByName("core:zombie"), 50));
	ASSERT_TRUE(defenderSideHero->setCreature(SlotID(0), CreatureID(CreatureID::SKELETON), 50));
	ASSERT_TRUE(defenderSideHero->setCreature(SlotID(1), creatureByName("core:skeletonWarrior"), 50));
	ASSERT_TRUE(defenderSideHero->setCreature(SlotID(2), creatureByName("core:zombie"), 50));

	// Fortune's Favor: +25% lucky strike damage percentage (single-counted, not +50%).
	EXPECT_EQ(attackerSideHero->valOfBonuses(BonusType::LUCKY_STRIKE_DAMAGE_PERCENTAGE), 25);

	startBattle();
	beginCombat();

	const auto findStack = [this](BattleSide side, CreatureID cid) -> const CStack *
	{
		for(const auto * s : battle()->battleGetAllStacks(true))
			if(s && s->unitSide() == side && s->creatureId() == cid)
				return s;
		return nullptr;
	};

	const auto * aSkel = findStack(BattleSide::ATTACKER, CreatureID(CreatureID::SKELETON));
	const auto * aWar = findStack(BattleSide::ATTACKER, creatureByName("core:skeletonWarrior"));
	const auto * aZomb = findStack(BattleSide::ATTACKER, creatureByName("core:zombie"));
	const auto * dSkel = findStack(BattleSide::DEFENDER, CreatureID(CreatureID::SKELETON));
	const auto * dWar = findStack(BattleSide::DEFENDER, creatureByName("core:skeletonWarrior"));
	const auto * dZomb = findStack(BattleSide::DEFENDER, creatureByName("core:zombie"));
	ASSERT_NE(aSkel, nullptr);
	ASSERT_NE(aWar, nullptr);
	ASSERT_NE(aZomb, nullptr);
	ASSERT_NE(dSkel, nullptr);
	ASSERT_NE(dWar, nullptr);
	ASSERT_NE(dZomb, nullptr);

	// Attacker's Skeleton & Skeleton Warrior get Boneward (+30% Magic) and Graveplate (+20% Melee/Ranged).
	// Zombie gets none of them.
	for(const auto * unit : {aSkel, aWar})
	{
		EXPECT_EQ(displayedResistance(*unit, resistance::Kind::MAGIC), 3000);
		EXPECT_EQ(displayedResistance(*unit, resistance::Kind::MELEE), 2000);
		EXPECT_EQ(displayedResistance(*unit, resistance::Kind::RANGED), 2000);
	}
	EXPECT_EQ(displayedResistance(*aZomb, resistance::Kind::MAGIC), 0);
	EXPECT_EQ(displayedResistance(*aZomb, resistance::Kind::MELEE), 0);
	EXPECT_EQ(displayedResistance(*aZomb, resistance::Kind::RANGED), 0);

	// Defender's Skeleton & Skeleton Warrior get Death March (+2 Speed, Initiative unchanged),
	// Dead Man's Luck (+3 Luck, single-counted), and Tomb Guard (+1 melee attack, retaliation unchanged).
	// Zombie gets none of them.
	for(const auto * unit : {dSkel, dWar})
	{
		EXPECT_EQ(unit->valOfBonuses(BonusType::STACKS_MOVEMENT_RANGE), 2);
		EXPECT_EQ(unit->getMovementRange(), unit->unitType()->getBaseSpeed() + 2);
		EXPECT_EQ(unit->getInitiative(), unit->unitType()->getBaseInitiative());
		EXPECT_EQ(unit->luckVal(), 3);
		EXPECT_EQ(unit->getTotalAttacks(false), 2);
		EXPECT_EQ(unit->getTotalAttacks(true), 1);
		EXPECT_EQ(unit->counterAttacks.available(), 1);
	}
	EXPECT_EQ(dZomb->valOfBonuses(BonusType::STACKS_MOVEMENT_RANGE), 0);
	EXPECT_EQ(dZomb->luckVal(), 0);
	EXPECT_EQ(dZomb->getTotalAttacks(false), 1);
}

TEST_F(NewHorizonsPerkEffectsTest, PerkEffectsRefreshWhenPerksAndSkillRanksChangeAndSurvive1209RoundTrip)
{
	startGame();
	attackerSideHero->clearSlots();
	ASSERT_TRUE(attackerSideHero->setCreature(SlotID(0), CreatureID(CreatureID::SKELETON), 30));
	const auto * slot0 = attackerSideHero->getStackPtr(SlotID(0));
	ASSERT_NE(slot0, nullptr);

	// Before Necromancy perks: no Death March speed bonus on Skeleton stack.
	EXPECT_EQ(slot0->valOfBonuses(BonusType::STACKS_MOVEMENT_RANGE), 0);

	// Grant Necromancy Basic + Death March -> immediately reflected on hero's Skeleton stack.
	const auto skill = necromancySkill();
	attackerSideHero->setSecSkillLevel(skill, 1, ChangeValueMode::ABSOLUTE);
	attackerSideHero->applyPerkSelection({newHorizonsNecromancy::SKILL_ID, newHorizonsNecromancy::CORPSE_PRESERVATION_ID});
	EXPECT_EQ(slot0->valOfBonuses(BonusType::STACKS_MOVEMENT_RANGE), 2);

	// Round-trip the hero's bonus tree + perk state through 1209 serialization.
	CMemorySerializer wire;
	wire.oser & *attackerSideHero;
	wire.iser.loadingGamestate = true;
	CGHeroInstance loaded(gameState().get());
	wire.iser & loaded;
	ASSERT_NE(loaded.getPreparedPilotPerks(), nullptr);
	EXPECT_TRUE(loaded.getPreparedPilotPerks()->hasPerkEffects(newHorizonsNecromancy::CORPSE_PRESERVATION_ID));
	EXPECT_TRUE(loaded.hasActivePerk(newHorizonsNecromancy::SKILL_ID, newHorizonsNecromancy::CORPSE_PRESERVATION_ID));
	ASSERT_TRUE(loaded.setCreature(SlotID(1), CreatureID(CreatureID::SKELETON), 10));
	const auto * loadedSlot = loaded.getStackPtr(SlotID(1));
	ASSERT_NE(loadedSlot, nullptr);
	EXPECT_EQ(loadedSlot->valOfBonuses(BonusType::STACKS_MOVEMENT_RANGE), 2);

	// Removing Necromancy skill strips perk effects cleanly.
	attackerSideHero->setSecSkillLevel(skill, 0, ChangeValueMode::ABSOLUTE);
	EXPECT_EQ(slot0->valOfBonuses(BonusType::STACKS_MOVEMENT_RANGE), 0);
}
