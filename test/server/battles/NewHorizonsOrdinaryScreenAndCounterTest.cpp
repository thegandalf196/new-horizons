/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include <set>
#include "../../../lib/CRandomGenerator.h"
#include "../../../lib/callback/GameRandomizer.h"
#include "../../../lib/gameState/CGameState.h"
#include "HeroCommandFixture.h"
#include "../../../lib/entities/hero/NewHorizonsOrdinaryCreatureSpecialties.h"
#include "../../../lib/entities/hero/NewHorizonsSpecialtySerialization.h"
#include "../../../lib/serializer/CMemorySerializer.h"
#include "../../../lib/entities/hero/NewHorizonsHeroRules.h"
#include "../../../lib/battle/BattleAttackInfo.h"
#include "../../../lib/battle/CPlayerBattleCallback.h"
#include "../../../lib/battle/NewHorizonsMagicalAbilityDamage.h"
#include "../../../lib/battle/NewHorizonsFrozen.h"
#include "../../../lib/battle/NewHorizonsSpecialtyEvents.h"
#include "../../../lib/spells/CSpell.h"
namespace
{
class NewHorizonsOrdinaryScreenAndCounterTest : public HeroCommandFixture
{
protected:
	bool historical = false;
	bool zero = false;
	CStack * actor = nullptr;
	CStack * ally = nullptr;
	CStack * victim = nullptr;
	void mapLoaded(CMap * map) override
	{
		useRevisedOrders = true;
		HeroCommandFixture::mapLoaded(map);
		JsonNode rules(JsonPath::builtin("config/newHorizonsHeroes"));
		// Old scalar and absent profiles both predate the prepared Pasis operation.
		if(historical || zero)
			rules["additionalSpecialties"]["preparedCreatureSpecialties"]["heroes"].Struct().erase("core:pasis");
		for(const char * key : {"prismaticScreenReductionPercent", "evasiveFlightReductionPercentPerHex", "ridersExploitDamagePercent"})
			if(historical)
				rules["additionalSpecialties"]["ordinaryCreatureSpecialties"].Struct().erase(key);
			else if(zero && std::string_view(key) != "evasiveFlightReductionPercentPerHex")
				rules["additionalSpecialties"]["ordinaryCreatureSpecialties"][key].Integer() = 0;
		rules.setOverrideFlag(true);
		map->overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS, rules);
	}
	void prepare(const char * hero, const char * creature)
	{
		TinyH3M::TinyH3MBuilder builder(EMapFormat::SOD);
		builder.size(36, false).playerActive(PlayerColor(0)).playerActive(PlayerColor(1))
			.hero({5, 5, 0}, HeroTypeID(HeroTypeID::decode(hero)), PlayerColor(0)).heroExperience(0)
			.heroGarrison({{CreatureID(CreatureID::decode(creature)), 10}})
			.hero({7, 7, 0}, HeroTypeID(HeroTypeID::decode("core:orrin")), PlayerColor(1)).heroExperience(0)
			.heroGarrison({{CreatureID(CreatureID::decode("core:pikeman")), 1000}});
		startWithMap(std::move(builder));
		server.gameState = gameState();
		gameHandler = std::make_shared<CGameHandler>(server, gameState());
		attackerSideHero = findHeroByOwner(PlayerColor(0));
		defenderSideHero = findHeroByOwner(PlayerColor(1));
		startBattle();
		BattleUnitsChanged remove;
		remove.battleID = BattleID(0);
		for(const auto * unit : battle()->battleGetAllUnits(false))
			remove.changedStacks.emplace_back(unit->unitId(), UnitChanges::EOperation::REMOVE);
		gameHandler->sendAndApply(remove);
		actor = addStack(BattleSide::ATTACKER, creatureByName(creature), BattleHex(3, 5), 10);
		ally = addStack(BattleSide::ATTACKER, creatureByName("core:pikeman"), BattleHex(4, 5), 10);
		victim = addStack(BattleSide::DEFENDER, creatureByName("core:pikeman"), BattleHex(4, 6), 1000);
	}
	static Bonus marker(BonusType type)
	{
		return Bonus(BonusDuration::ONE_BATTLE, type, BonusSource::OTHER, 1, BonusSourceID());
	}
};
}
TEST_F(NewHorizonsOrdinaryScreenAndCounterTest, PrismaticScreenUsesDirectMdrInBothCapturedModesAndDoesNotStack)
{
	prepare("core:pasis", "new-horizons:wispUpgrade");
	const auto * spell = SpellID(SpellID::MAGIC_ARROW).toSpell();
	ASSERT_NE(spell, nullptr);
	for(bool current : {false, true})
		EXPECT_EQ(spell->adjustRawDamage(defenderSideHero, ally, 10000, 0, 0, 100, current, current, false), 8500);
	EXPECT_EQ(newHorizonsMagicalAbilityDamage::adjustDamage(*battle(), *ally, 10000), 8500);
	addStack(BattleSide::ATTACKER, creatureByName("new-horizons:wisp"), BattleHex(5, 5), 10);
	EXPECT_EQ(spell->adjustRawDamage(defenderSideHero, ally, 10000, 0, 0, 100, true, true, false), 8500);
	EXPECT_EQ(spell->adjustRawDamage(attackerSideHero, victim, 10000, 0, 0, 100, true, true, false), 10000);
}
TEST_F(NewHorizonsOrdinaryScreenAndCounterTest, PrismaticScreenKeepsNativeArmyUnderHypnotize)
{
	prepare("core:pasis", "new-horizons:wisp");
	actor->addNewBonus(std::make_shared<Bonus>(marker(BonusType::HYPNOTIZED)));
	ally->addNewBonus(std::make_shared<Bonus>(marker(BonusType::HYPNOTIZED)));
	const auto * spell = SpellID(SpellID::MAGIC_ARROW).toSpell();
	EXPECT_EQ(spell->adjustRawDamage(defenderSideHero, ally, 10000, 0, 0, 100, true, true, false), 8500);
	EXPECT_EQ(spell->adjustRawDamage(attackerSideHero, victim, 10000, 0, 0, 100, true, true, false), 10000);
}
TEST_F(NewHorizonsOrdinaryScreenAndCounterTest, EvasiveFlightUsesVoluntaryTravelOnlyForItsOrdinaryPrimaryCounter)
{
	prepare("core:korbac", "core:fireDragonFly");
	BattleAttackInfo attack(victim, actor, 0, false);
	const auto unprotected = battle()->calculateDmgRange(attack);
	attack.retaliation = true;
	EXPECT_EQ(newHorizonsSpecialtyEvents::retaliationReduction(*battle(), attack), 0);
	attack.defenderVoluntaryTravelDistance = 4;
	EXPECT_EQ(newHorizonsSpecialtyEvents::retaliationReduction(*battle(), attack), 12);
	const auto protectedRange = battle()->calculateDmgRange(attack);
	EXPECT_LT(protectedRange.damage.min, unprotected.damage.min);
	EXPECT_LT(protectedRange.damage.max, unprotected.damage.max);
	for(int exclusion = 0; exclusion < 5; ++exclusion)
	{
		auto excluded = attack;
		if(exclusion == 0) excluded.shooting = true;
		if(exclusion == 1) excluded.secondaryAttack = true;
		if(exclusion == 2) excluded.bracePreemptive = true;
		if(exclusion == 3) excluded.preemptiveDamagePercent = 50;
		if(exclusion == 4) excluded.physicalDamage = false;
		EXPECT_EQ(newHorizonsSpecialtyEvents::retaliationReduction(*battle(), excluded), 0);
	}
}
TEST_F(NewHorizonsOrdinaryScreenAndCounterTest, RidersExploitReadsAllowanceRatherThanAttackBlockingOrTemporaryInability)
{
	prepare("core:tyraxor", "core:hobgoblinWolfRider");
	BattleAttackInfo attack(actor, victim, 0, false);
	actor->addNewBonus(std::make_shared<Bonus>(marker(BonusType::BLOCKS_RETALIATION)));
	EXPECT_EQ(newHorizonsHeroes::ordinaryCreatureDamageMultiplier(*battle(), attack), 100);
	victim->addNewBonus(std::make_shared<Bonus>(newHorizonsFrozen::marker(BonusSourceID(), 1)));
	ASSERT_FALSE(victim->ableToRetaliate());
	ASSERT_TRUE(victim->counterAttacks.canUse());
	EXPECT_EQ(newHorizonsHeroes::ordinaryCreatureDamageMultiplier(*battle(), attack), 100);
	victim->removeBonuses(Selector::type()(BonusType::PHYSICAL_AFFLICTION));
	const auto ordinary = battle()->calculateDmgRange(attack);
	victim->counterAttacks.use();
	ASSERT_FALSE(victim->counterAttacks.canUse());
	EXPECT_EQ(newHorizonsHeroes::ordinaryCreatureDamageMultiplier(*battle(), attack), 120);
	const auto boosted = battle()->calculateDmgRange(attack);
	EXPECT_GT(boosted.damage.min, ordinary.damage.min);
	EXPECT_GT(boosted.damage.max, ordinary.damage.max);
	victim->addNewBonus(std::make_shared<Bonus>(marker(BonusType::UNLIMITED_RETALIATIONS)));
	EXPECT_TRUE(victim->counterAttacks.canUse());
	EXPECT_EQ(newHorizonsHeroes::ordinaryCreatureDamageMultiplier(*battle(), attack), 100);
}
TEST_F(NewHorizonsOrdinaryScreenAndCounterTest, HistoricalAbsenceDoesNotReinterpretExistingPasisCapture)
{
	historical = true;
	prepare("core:pasis", "new-horizons:wisp");
	EXPECT_FALSE(newHorizonsHeroes::hasOrdinaryCreatureSpecialty(attackerSideHero));
	EXPECT_EQ(SpellID(SpellID::MAGIC_ARROW).toSpell()->adjustRawDamage(defenderSideHero, ally,
		10000, 0, 0, 100, true, true, false), 10000);
}
TEST_F(NewHorizonsOrdinaryScreenAndCounterTest, ExplicitZeroKeepsReplacementWithoutGrantingScreen)
{
	zero = true;
	prepare("core:pasis", "new-horizons:wisp");
	EXPECT_TRUE(newHorizonsHeroes::hasOrdinaryCreatureSpecialty(attackerSideHero));
	EXPECT_EQ(SpellID(SpellID::MAGIC_ARROW).toSpell()->adjustRawDamage(defenderSideHero, ally,
		10000, 0, 0, 100, true, true, false), 10000);
}

TEST_F(NewHorizonsOrdinaryScreenAndCounterTest, EachOptionalPolicyRejectsUnsupportedCapture)
{
	const auto context = [](ESerializationVersion version)
	{
		CMemorySerializer wire;
		wire.oser.version = version;
		return newHorizonsHeroes::SpecialtySerializationContext::fromHandler(wire.oser);
	};
	// Build the 1144 leaf independently of later native operations and hero policies.
	JsonNode development;
	development["additionalSpecialties"]["version"].Integer() = 1;
	auto & policy = development["additionalSpecialties"]["ordinaryCreatureSpecialties"];
	policy["version"].Integer() = 1;
	policy["marshSharpshooter"].Integer() = 1;
	for(const auto * key : {"retaliationDamagePercent", "maximumHealthPercent", "resistanceAuraPoints"})
		policy[key].Integer() = 0;
	EXPECT_NO_THROW(newHorizonsHeroes::validateCapturedSpecialtiesSerialization(development, context(ESerializationVersion::NEW_HORIZONS_ORDINARY_CREATURE_SPECIALTIES)));
	for(const char * key : {"prismaticScreenReductionPercent", "evasiveFlightReductionPercentPerHex", "ridersExploitDamagePercent"})
	{
		policy[key].Integer() = std::string_view(key) == "evasiveFlightReductionPercentPerHex" ? 3 : 0;
		EXPECT_THROW(newHorizonsHeroes::validateCapturedSpecialtiesSerialization(development, context(ESerializationVersion::NEW_HORIZONS_ORDINARY_CREATURE_SPECIALTIES)), std::runtime_error);
		EXPECT_THROW(newHorizonsHeroes::validateCapturedSpecialtiesSerialization(development, context(ESerializationVersion::NEW_HORIZONS_ADJACENCY_FILTERS)), std::runtime_error);
		EXPECT_NO_THROW(newHorizonsHeroes::validateCapturedSpecialtiesSerialization(development, context(ESerializationVersion::CURRENT)));
		policy.Struct().erase(key);
	}
}




