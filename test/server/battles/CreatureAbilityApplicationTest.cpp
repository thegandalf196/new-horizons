/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "HeroCommandFixture.h"
#include "../../battle/ResistanceTestRules.h"
#include "../../../lib/IGameSettings.h"
#include "../../../lib/mapping/CMap.h"
#include "../../../lib/CRandomGenerator.h"
#include "../../../lib/battle/CreatureAbility.h"
#include "../../../lib/battle/UnshakableFaithWard.h"
#include "../../../lib/battle/ConsecratedArmsOrder.h"
#include "../../../lib/battle/CUnitAmmo.h"
#include "../../../lib/spells/MirrorScales.h"
#include "../../../lib/spells/NewHorizonsMetamagicAmmunition.h"
#include "../../../lib/bonuses/BonusList.h"
#include "../../../lib/networkPacks/SetStackEffect.h"
#include "../../../lib/serializer/CMemorySerializer.h"
#include "../../mock/mock_ServerCallback.h"

namespace creatureAbilityApplicationTest
{

namespace
{
using namespace creatureAbility;
class CreatureAbilityApplicationTest : public HeroCommandFixture
{
protected:
	CStack * recipient = nullptr;
	void prepare(bool unshakable = true)
	{
		useRevisedOrders = true;
		prepareCommands();
		recipient = addStack(BattleSide::DEFENDER, creatureByName("core:pikeman"), BattleHex(rightHex), 100);
		consecratedArms::Policy policy{1, unshakable ? static_cast<uint16_t>(consecratedArms::Perk::UNSHAKABLE_FAITH) : uint16_t{0}};
		auto prayer = consecratedArms::orderEffects(*battle(), BattleSide::DEFENDER,
			{recipient->unitId()}, {consecratedArms::Prayer::STEADFAST_SOUL}, policy, 600);
		gameHandler->sendAndApply(prayer);
	}
	SetStackEffect group(Descriptor descriptor)
	{
		std::vector<Bonus> components;
		for(const auto type : {BonusType::MORALE, BonusType::LUCK, BonusType::STACKS_SPEED})
		{
			Bonus component(BonusDuration::N_TURNS, type, BonusSource::OTHER, -1, BonusSourceID());
			component.turnsRemain = 2;
			component.statusIdentity = "creatureAbilityApplicationTest";
			component.statusTags = {BonusStatusTag::DEBUFF};
			component.abilityDescriptor = descriptor;
			components.push_back(std::move(component));
		}
		SetStackEffect packet;
		packet.battleID = battle()->getBattleID();
		packet.toAdd.emplace_back(recipient->unitId(), std::move(components));
		return packet;
	}
	std::vector<std::byte> rngBytes(CRandomGenerator & rng)
	{
		CMemorySerializer memory;
		memory.oser & rng;
		return memory.extractBuffer();
	}
};

class CreatureAbilityRejectionRollsRetiredTest : public CreatureAbilityApplicationTest
{
protected:
	void mapLoaded(CMap * loaded) override
	{
		CreatureAbilityApplicationTest::mapLoaded(loaded);
		JsonNode rules(JsonPath::builtin("config/newHorizonsMagic"));
		resistanceRulesForTests::optIn(rules);
		loaded->overrideGameSetting(EGameSettings::MAGIC_NEW_HORIZONS, rules);
	}
};
}

TEST_F(CreatureAbilityApplicationTest, SpellResolvedAndUnknownHistoricalOriginsDoNotReceiveAnotherRoll)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	auto & actual = dynamic_cast<CRandomGenerator &>(gameHandler->getRandomGenerator());
	actual.setSeed(500);
	const auto before = rngBytes(actual);
	auto spellDescriptor = std::make_shared<CreatureAbilityDescriptor>(*nativeAffliction(
		Native::CONCUSSIVE_STUN, Family::CREATURE_ABILITY, PlayerColor(0)));
	spellDescriptor->resolution = Resolution::SPELL_CAST;
	auto spell = group(spellDescriptor);
	gameHandler->sendAndApply(spell);
	EXPECT_EQ(rngBytes(actual), before);
	auto legacy = group({});
	gameHandler->sendAndApply(legacy);
	EXPECT_EQ(rngBytes(actual), before);
}

TEST_F(CreatureAbilityApplicationTest, PrayerWithoutUnshakableDoesNotChangePhysicalAfflictionOrRng)
{
	ASSERT_NO_FATAL_FAILURE(prepare(false));
	auto & actual = dynamic_cast<CRandomGenerator &>(gameHandler->getRandomGenerator());
	actual.setSeed(600);
	const auto before = rngBytes(actual);
	auto packet = group(nativeAffliction(Native::PHYSICAL_POISON, Family::CREATURE_ABILITY, PlayerColor(0)));
	gameHandler->sendAndApply(packet);
	EXPECT_EQ(rngBytes(actual), before);
	EXPECT_FALSE(packet.toAdd.empty());
}

TEST_F(CreatureAbilityRejectionRollsRetiredTest, TheWardNegatesExactlyOneAfflictionAndDrawsNothing)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	const auto creature = nativeAffliction(Native::CONCUSSIVE_STUN, Family::CREATURE_ABILITY, PlayerColor(0));
	ASSERT_TRUE(unshakableFaithWard::ready(*battle(), *creature, *recipient));
	auto & actual = dynamic_cast<CRandomGenerator &>(gameHandler->getRandomGenerator());
	actual.setSeed(400);
	const auto before = rngBytes(actual);
	const auto applied = [this]()
	{
		return recipient->getBonuses(CSelector([](const Bonus * bonus)
		{
			return bonus->statusIdentity == "creatureAbilityApplicationTest";
		}))->size();
	};
	// The prayer's one ward negates the first affliction without a draw.
	auto first = group(creature);
	gameHandler->sendAndApply(first);
	EXPECT_EQ(rngBytes(actual), before);
	EXPECT_EQ(applied(), 0);
	EXPECT_FALSE(unshakableFaithWard::ready(*battle(), *creature, *recipient));
	// The ward is spent: the next affliction lands whole.
	auto second = group(creature);
	gameHandler->sendAndApply(second);
	EXPECT_EQ(rngBytes(actual), before);
	EXPECT_EQ(applied(), 3);
}

TEST_F(CreatureAbilityRejectionRollsRetiredTest, AFreshPrayerReturnsTheWardButLeavesOtherBattleLongMarkersSpent)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	const auto creature = nativeAffliction(Native::CONCUSSIVE_STUN, Family::CREATURE_ABILITY, PlayerColor(0));
	auto affliction = group(creature);
	gameHandler->sendAndApply(affliction);
	ASSERT_FALSE(unshakableFaithWard::ready(*battle(), *creature, *recipient));
	recipient->addNewBonus(std::make_shared<Bonus>(BonusDuration::PERMANENT, BonusType::MAGIC_MIRROR,
		BonusSource::OTHER, 1, BonusSourceID()));
	ASSERT_TRUE(newHorizonsMirrorScales::ready(*recipient));
	// The Mirror Scales and Disrupted Supply markers come from their own producers.
	testing::NiceMock<ServerCallbackMock> server;
	std::vector<SetStackEffect> written;
	ON_CALL(server, apply(testing::An<SetStackEffect &>())).WillByDefault([&written](SetStackEffect & pack)
	{
		written.push_back(pack);
	});
	newHorizonsMirrorScales::spend(server, *battle(), *recipient);
	newHorizonsMetamagic::destroyShots(server, *battle(), *recipient);
	ASSERT_EQ(written.size(), 2);
	for(auto & pack : written)
		gameHandler->sendAndApply(pack);
	const auto disrupted = [this]()
	{
		return recipient->hasBonus(CSelector([](const Bonus * bonus)
		{
			return bonus->stacking == battle::CShots::DISRUPTED_SUPPLY;
		}));
	};
	ASSERT_FALSE(newHorizonsMirrorScales::ready(*recipient));
	ASSERT_TRUE(disrupted());
	// A fresh Steadfast Soul prayer clears only the spent ward.
	consecratedArms::Policy policy{1, static_cast<uint16_t>(consecratedArms::Perk::UNSHAKABLE_FAITH)};
	auto prayer = consecratedArms::orderEffects(*battle(), BattleSide::DEFENDER,
		{recipient->unitId()}, {consecratedArms::Prayer::STEADFAST_SOUL}, policy, 600);
	gameHandler->sendAndApply(prayer);
	EXPECT_TRUE(unshakableFaithWard::ready(*battle(), *creature, *recipient));
	EXPECT_FALSE(newHorizonsMirrorScales::ready(*recipient));
	EXPECT_TRUE(disrupted());
}

TEST_F(CreatureAbilityApplicationTest, FamilyIrresistibilityAndWholeCastDamageClassificationWinOverProtection)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	const auto creature = nativeAffliction(Native::PHYSICAL_POISON, Family::CREATURE_ABILITY, PlayerColor(0));
	const auto hero = nativeAffliction(Native::PHYSICAL_POISON, Family::HERO_SPELL, PlayerColor(0));
	const auto skill = nativeAffliction(Native::PHYSICAL_POISON, Family::SKILL, PlayerColor(0));
	EXPECT_EQ(unshakableResistanceBP(*creature, *recipient), 2500);
	EXPECT_EQ(unshakableResistanceBP(*hero, *recipient), 0);
	EXPECT_EQ(unshakableResistanceBP(*skill, *recipient), 0);
	auto irresistible = *creature;
	irresistible.interactions |= IRRESISTIBLE;
	EXPECT_EQ(unshakableResistanceBP(irresistible, *recipient), 0);
	auto damage = *creature;
	damage.categories |= DAMAGE;
	EXPECT_EQ(unshakableResistanceBP(damage, *recipient), 2500);
	damage.resolution = Resolution::SPELL_CAST;
	EXPECT_EQ(unshakableResistanceBP(damage, *recipient), 0);
}
}
