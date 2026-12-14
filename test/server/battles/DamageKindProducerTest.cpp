/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"

#include "BattleTestFixture.h"
#include "../../SpellPointTestUtils.h"

#include "../../../lib/CStack.h"
#include "../../../lib/battle/BattleAction.h"
#include "../../../lib/battle/BattleAttackInfo.h"
#include "../../../lib/serializer/CMemorySerializer.h"
#include "../../../lib/battle/resistance/DamageClassification.h"
#include "../../../lib/mapObjects/CGHeroInstance.h"
#include "../../../lib/networkPacks/PacksForClientBattle.h"
#include "../../../server/CGameHandler.h"
#include "../../../server/battles/BattleProcessor.h"

// With data: the damage kind that real producers put on their hits. The list
// of every producer is kept by CI/check_damage_producers.py; this file shows
// the three kinds arriving on the injury packets of a real battle.

class DamageKindProducerTest : public BattleTestFixture
{
protected:
	static constexpr int32_t stackCount = 20;
	static constexpr int farLeftHex = 5 * GameConstants::BFIELD_WIDTH + 2;
	static constexpr int farRightHex = 5 * GameConstants::BFIELD_WIDTH + 13;

	void SetUp() override
	{
		BattleTestFixture::SetUp();
		startGame();
		giveArtifact(attackerSideHero, ArtifactID::SPELLBOOK, ArtifactPosition::SPELLBOOK);
		attackerSideHero->addSpellToSpellbook(SpellID::MAGIC_ARROW);
		attackerSideHero->setPrimarySkill(PrimarySkill::SPELL_POWER, 5, ChangeValueMode::ABSOLUTE);
		attackerSideHero->setPrimarySkill(PrimarySkill::KNOWLEDGE, 20, ChangeValueMode::ABSOLUTE);
		setTestSpellPointTotal(attackerSideHero, 200);
		startBattle();
	}

	std::vector<battle::DamageKind> kindsDealtTo(const CStack * unit) const
	{
		std::vector<battle::DamageKind> result;
		// An attack carries its own hits; every other producer sends an injury.
		for(const auto & strike : server.attacks)
			for(const auto & hit : strike.bsa)
				if(hit.stackAttacked == unit->unitId())
					result.push_back(hit.damageKind);
		for(const auto & injury : server.injuries)
			for(const auto & hit : injury.stacks)
				if(hit.stackAttacked == unit->unitId())
					result.push_back(hit.damageKind);
		return result;
	}

	static bool all(const std::vector<battle::DamageKind> & kinds, battle::DamageKind expected)
	{
		return !kinds.empty() && std::ranges::all_of(kinds, [&](const auto kind) { return kind == expected; });
	}
};

TEST_F(DamageKindProducerTest, AMeleeAttackAndItsRetaliationAreMelee)
{
	const auto * striker = addStack(BattleSide::ATTACKER, creatureByName("core:pikeman"), BattleHex(leftHex), stackCount);
	const auto * victim = addStack(BattleSide::DEFENDER, creatureByName("core:pikeman"), BattleHex(rightHex), stackCount);
	ASSERT_TRUE(attack(striker, victim->getPosition()));

	EXPECT_TRUE(all(kindsDealtTo(victim), battle::DamageKind::MELEE));
	EXPECT_TRUE(all(kindsDealtTo(striker), battle::DamageKind::MELEE)) << "a retaliation is a melee blow";
}

TEST_F(DamageKindProducerTest, AShotIsRanged)
{
	const auto * shooter = addStack(BattleSide::ATTACKER, creatureByName("core:archer"), BattleHex(farLeftHex), stackCount);
	const auto * victim = addStack(BattleSide::DEFENDER, creatureByName("core:pikeman"), BattleHex(farRightHex), stackCount);
	battle()->activeStack = shooter->unitId();
	ASSERT_TRUE(gameHandler->battles->makePlayerBattleAction(BattleID(0), battle()->sideToPlayer(shooter->unitSide()),
		BattleAction::makeShotAttack(shooter, victim)));

	EXPECT_TRUE(all(kindsDealtTo(victim), battle::DamageKind::RANGED));
	EXPECT_TRUE(kindsDealtTo(shooter).empty());
}

TEST_F(DamageKindProducerTest, ASpellIsMagic)
{
	const auto * victim = addStack(BattleSide::DEFENDER, creatureByName("core:pikeman"), BattleHex(rightHex), stackCount);
	beginCombat(); // a hero casts only once the tactics phase is over
	ASSERT_TRUE(castOn(attackerSideHero, SpellID::MAGIC_ARROW, victim));

	EXPECT_TRUE(all(kindsDealtTo(victim), battle::DamageKind::MAGIC));
}

TEST_F(DamageKindProducerTest, TheAttackSeamNamesTheKindBeforeAnyDamageIsDealt)
{
	const auto * shooter = addStack(BattleSide::ATTACKER, creatureByName("core:archer"), BattleHex(leftHex), stackCount);
	const auto * victim = addStack(BattleSide::DEFENDER, creatureByName("core:pikeman"), BattleHex(rightHex), stackCount);

	EXPECT_EQ(battle::damageKind(BattleAttackInfo(shooter, victim, 0, false)), battle::DamageKind::MELEE);
	// A shooter's shot at an adjacent unit is still a shot.
	EXPECT_EQ(battle::damageKind(BattleAttackInfo(shooter, victim, 0, true)), battle::DamageKind::RANGED);
	EXPECT_EQ(battle::damageKind(BattleAttackInfo(shooter, victim, 0, true).reverse()), battle::DamageKind::MELEE);

	// An attack may name its own kind; the answering retaliation does not inherit it.
	BattleAttackInfo named(shooter, victim, 0, true);
	named.damageKind = battle::DamageKind::MAGIC;
	EXPECT_TRUE(named.physicalDamage);
	EXPECT_EQ(battle::damageKind(named), battle::DamageKind::MAGIC);
	EXPECT_EQ(battle::damageKind(named.reverse()), battle::DamageKind::MELEE);
}

TEST(DamageKindPacketTest, TheKindTravelsWithTheHitFromTheResistanceFormat)
{
	BattleStackAttacked hit;
	hit.damageKind = battle::DamageKind::RANGED;
	CMemorySerializer current;
	current.oser & hit;
	BattleStackAttacked restored;
	current.iser & restored;
	EXPECT_EQ(restored.damageKind, battle::DamageKind::RANGED);

	// A peer or file of the previous format carries no kind: the hit reads as unclassified.
	CMemorySerializer older;
	older.oser.version = older.iser.version = ESerializationVersion::NEW_HORIZONS_REINFORCED_MACHINES;
	older.oser & hit;
	BattleStackAttacked legacy;
	legacy.damageKind = battle::DamageKind::MAGIC;
	older.iser & legacy;
	EXPECT_EQ(legacy.damageKind, battle::DamageKind::UNCLASSIFIED);
}

TEST(DamageKindPacketTest, AKindThatNamesNothingIsRefusedOnRead)
{
	CMemorySerializer stream;
	uint8_t raw = 9;
	stream.oser & raw;
	auto kind = battle::DamageKind::MELEE;
	EXPECT_THROW(battle::serializeDamageKind(stream.iser, kind), std::runtime_error);

	// The same byte at the end of a whole hit is refused as well.
	BattleStackAttacked hit;
	hit.damageKind = static_cast<battle::DamageKind>(9);
	CMemorySerializer whole;
	EXPECT_THROW(whole.oser & hit, std::runtime_error) << "a writer does not produce it either";
}

TEST(DamageKindPacketTest, TheKindTravelsInsideAnAttackPacket)
{
	BattleAttack attack;
	attack.battleID = BattleID(0);
	attack.attackerChanges.battleID = attack.battleID;
	attack.bsa.resize(2);
	attack.bsa[0].damageKind = battle::DamageKind::RANGED;
	attack.bsa[1].damageKind = battle::DamageKind::MAGIC;
	CMemorySerializer stream;
	stream.oser & attack;
	BattleAttack restored;
	stream.iser & restored;
	ASSERT_EQ(restored.bsa.size(), 2u);
	EXPECT_EQ(restored.bsa[0].damageKind, battle::DamageKind::RANGED);
	EXPECT_EQ(restored.bsa[1].damageKind, battle::DamageKind::MAGIC);
}
