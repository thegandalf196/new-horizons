/* Part of VCMI / New Horizons. GPL-2.0-or-later. See license.txt. */
#include "StdInc.h"

#include "../mock/BattleFake.h"
#include "../../lib/GameLibrary.h"
#include "../../lib/battle/BattleAttackInfo.h"
#include "../../lib/battle/FocusMagicValueState.h"
#include "../../lib/battle/NewHorizonsArchery.h"
#include "../../lib/battle/NewHorizonsCombatSkills.h"
#include "../../lib/bonuses/BonusSelector.h"
#include "../../lib/networkPacks/PacksForClientBattle.h"
#include "../../lib/spells/CSpellHandler.h"

namespace
{
class MagicShotUnit : public test::battleFakes::UnitFake
{
public:
	MagicShotUnit()
	{
		redirectBonusesToFake();
		ON_CALL(*this, unitSlot()).WillByDefault(testing::Return(SlotID(0)));
		ON_CALL(*this, isShooter()).WillByDefault(testing::Return(true));
	}

	bool possible = true;
	mutable int presenceQueries = 0;
	bool mayHaveBonusType(BonusType type) const override
	{
		if(type != BonusType::MAGIC_SHOT)
			return true;
		++presenceQueries;
		return possible;
	}

	void grant(BonusType type)
	{
		addNewBonus(std::make_shared<Bonus>(BonusDuration::PERMANENT, type, BonusSource::OTHER, 1, BonusSourceID()));
	}
};

// Supply just the identity that the real conversion check resolves via SpellID.
class MagicShotFocusRegistry
{
	GameLibrary library;
	GameLibrary * previous = LIBRARY;
public:
	MagicShotFocusRegistry()
	{
		library.spellh = std::make_unique<CSpellHandler>();
		auto spell = std::make_shared<CSpell>();
		spell->id = SpellID(0);
		spell->modScope = "new-horizons";
		spell->identifier = "focusMagic";
		library.spellh->objects.push_back(spell);
		LIBRARY = &library;
	}

	~MagicShotFocusRegistry()
	{
		LIBRARY = previous;
	}
};
}

TEST(BattleAttackInfoMagicShotTest, TheBonusIsAskedOnceAndANonBearerPaysNothing)
{
	using testing::_;
	for(const bool bearer : {false, true})
	{
		testing::NiceMock<MagicShotUnit> unit;
		if(bearer)
			unit.grant(BonusType::MAGIC_SHOT);
		const Bonus shot(BonusDuration::PERMANENT, BonusType::MAGIC_SHOT, BonusSource::OTHER, 1, BonusSourceID());
		const auto selectsShot = testing::Truly([&shot](const CSelector & selector) { return !selector || selector(&shot); });
		unit.possible = bearer;
		EXPECT_CALL(unit, getAllBonuses(_, _)).Times(testing::AnyNumber());
		EXPECT_CALL(unit, getAllBonuses(selectsShot, _)).Times(bearer ? 1 : 0);
		const BattleAttackInfo attack(&unit, nullptr, 0, true);
		EXPECT_EQ(unit.presenceQueries, 1);
		EXPECT_EQ(attack.magicShot, bearer);
		EXPECT_EQ(attack.physicalDamage, !bearer);
	}
}

TEST(MagicShotPredicateTest, NoCombinationOfFlagsMakesAMagicShotPhysical)
{
	MagicShotFocusRegistry registry;
	for(const bool focus : {false, true})
	{
		testing::NiceMock<MagicShotUnit> unit;
		unit.grant(BonusType::MAGIC_SHOT);
		if(focus)
			for(const auto & row : newHorizonsFocusMagic::enchantment(false, SpellID(0), 0))
				unit.addNewBonus(std::make_shared<Bonus>(row));
		ASSERT_EQ(newHorizonsFocusMagic::converted(unit), focus);
		ASSERT_TRUE(newHorizonsCombatSkills::bearsMagicShot(&unit));
		EXPECT_TRUE(newHorizonsCombatSkills::isPhysicalCreatureLuckAttack(&unit, false));
		EXPECT_FALSE(newHorizonsCombatSkills::isPhysicalCreatureAttack(&unit, false));
		for(const bool shooting : {false, true})
		{
			const BattleAttackInfo attack(&unit, nullptr, 0, shooting);
			EXPECT_EQ(attack.magicShot, shooting);
			EXPECT_EQ(attack.physicalDamage, !shooting);
			EXPECT_EQ(newHorizonsCombatSkills::isPhysicalAttackDamage(&unit, shooting), !shooting);
		}
	}
	EXPECT_FALSE(newHorizonsCombatSkills::bearsMagicShot(nullptr));
}

TEST(PerfectFortuneMarkerTest, ALichsConsumedPerfectFortunePacketValidates)
{
	BattleAttack packet;
	packet.battleID = BattleID(0);
	packet.attackerChanges.battleID = packet.battleID;
	packet.stackAttacking = 1;
	packet.tile = BattleHex(90);
	packet.flags = BattleAttack::SHOT | BattleAttack::SPELL_LIKE | BattleAttack::LUCKY;
	packet.spellID = SpellID::DEATH_CLOUD;
	packet.perfectFortuneSide = BattleSide::ATTACKER;
	packet.perfectFortuneState = PerfectFortuneState{true, true};
	auto & primary = packet.bsa.emplace_back();
	primary.attackerID = packet.stackAttacking;
	primary.stackAttacked = 2;
	primary.newState.id = primary.stackAttacked;
	primary.damageAmount = 1;
	primary.newState.healthDelta = -1;
	primary.damageKind = battle::DamageKind::MAGIC;
	EXPECT_NO_THROW(packet.validatePerfectFortuneMarker());
	packet.perfectFortuneState->used = false;
	EXPECT_THROW(packet.validatePerfectFortuneMarker(), std::runtime_error);
	packet.perfectFortuneState->used = true;
	packet.flags |= BattleAttack::UNLUCKY;
	EXPECT_THROW(packet.validatePerfectFortuneMarker(), std::runtime_error);
}

TEST(MagicShotPredicateTest, ASpellLikeShotIsAnOrdinaryRangedShotUnlessItIsAMagicShot)
{
	testing::NiceMock<MagicShotUnit> unit;
	unit.grant(BonusType::SPELL_LIKE_ATTACK);
	EXPECT_FALSE(newHorizonsCombatSkills::bearsMagicShot(&unit));
	EXPECT_TRUE(newHorizonsCombatSkills::isPhysicalAttackDamage(&unit, true));
	EXPECT_TRUE(BattleAttackInfo(&unit, nullptr, 0, true).physicalDamage);
	EXPECT_TRUE(newHorizonsArchery::isOrdinaryPhysicalShooter(&unit));
	unit.grant(BonusType::MAGIC_SHOT);
	EXPECT_FALSE(newHorizonsCombatSkills::isPhysicalAttackDamage(&unit, true));
	EXPECT_TRUE(newHorizonsArchery::isOrdinaryPhysicalShooter(&unit));
	ON_CALL(unit, unitSlot()).WillByDefault(testing::Return(SlotID(SlotID::WAR_MACHINES_SLOT)));
	EXPECT_FALSE(newHorizonsCombatSkills::isPhysicalCreatureLuckAttack(&unit, false));
	ON_CALL(unit, unitSlot()).WillByDefault(testing::Return(SlotID(SlotID::COMMANDER_SLOT_PLACEHOLDER)));
	EXPECT_FALSE(newHorizonsCombatSkills::isPhysicalCreatureLuckAttack(&unit, false));
}
