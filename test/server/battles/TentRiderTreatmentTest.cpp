/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
// Faction Tent actions of slice C1: the Hospitaller Pavilion, the Arcane Ward Tent,
// the Mire Coven Lodge and the Shaman's Yurt tonic, through the server's validated action.
#include "StdInc.h"
#include "HeroCommandFixture.h"
#include "../../../lib/battle/NewHorizonsTentRiders.h"
#include "../../../lib/battle/NewHorizonsSupportEquipment.h"
#include "../../../lib/battle/FirstAidTreatment.h"
#include "../../../lib/battle/CPlayerBattleCallback.h"
#include "../../../lib/battle/CUnitState.h"
#include "../../../lib/battle/tentActions/TentActionPlan.h"
#include "../../../lib/battle/tentActions/WitchHutSpells.h"
#include "../../../lib/battle/BeastAbility.h"
#include "../../../lib/spells/CSpell.h"
#include "../../../lib/bonuses/BonusList.h"
#include "../../../lib/entities/artifact/CArtifact.h"
#include "../../../lib/mapObjects/CGHeroInstance.h"
#include "../../../lib/networkPacks/PacksForClient.h"
#include "../../../lib/networkPacks/PacksForClientBattle.h"
#include "../../../lib/networkPacks/SetStackEffect.h"
#include "../../../lib/modding/CModHandler.h"
#include "../../../server/battles/BattleTentRiders.h"
#include <array>

namespace
{
class TentActionTest : public HeroCommandFixture
{
protected:
	CStack * tent = nullptr;
	CStack * patient = nullptr;
	int supply = 0;

	void SetUp() override
	{
		useRevisedOrders = true; // Current combat environment; spell/specialty captures stay suite-specific.
		HeroCommandFixture::SetUp();
		if(!vstd::contains(LIBRARY->modh->getActiveMods(), GameConstants::NEW_HORIZONS_MOD_SCOPE))
			GTEST_SKIP() << "Requires curated New Horizons content";
	}

	CStack * enemy = nullptr;

	/// With duel, 200 enemy Pikemen stand on the hex in front of the patient, an army
	/// stack whose casualties can be restored, and its strikes draw no retaliation.
	void prepare(const char * item, const char * creature = "core:behemoth", int count = 10, bool duel = false)
	{
		startGame();
		attackerSideHero->setSecSkillLevel(SecondarySkill(SecondarySkill::decode("new-horizons:quartermaster")),
			MasteryLevel::EXPERT, ChangeValueMode::ABSOLUTE);
		giveArtifact(attackerSideHero, ArtifactID(ArtifactID::decode(item)), ArtifactPosition::MACH3);
		attackerSideHero->setPrimarySkill(PrimarySkill::KNOWLEDGE, 1, ChangeValueMode::ABSOLUTE); // Mana room for the ward
		attackerSideHero->clearSlots();
		ASSERT_TRUE(attackerSideHero->setCreature(SlotID(0), creatureByName(creature), count));
		startBattle();
		for(const auto & stack : battle()->stacks)
			if(stack->unitSide() == BattleSide::ATTACKER)
			{
				if(stack->isFirstAidTent()) tent = stack.get();
				if(stack->creatureId() == creatureByName(creature)) patient = stack.get();
			}
		if(duel)
		{
			ASSERT_NE(patient, nullptr);
			enemy = addStack(BattleSide::DEFENDER, creatureByName("core:pikeman"),
				patient->getPosition().cloneInDirection(BattleHex::RIGHT, false), 200);
			ASSERT_NE(enemy, nullptr);
			blockRetaliation(patient);
			forceMaximumDamage(patient);
		}
		ASSERT_NE(tent, nullptr);
		ASSERT_NE(patient, nullptr);
		beginCombat();
		supply = newHorizonsEquipment::tentScaling(attackerSideHero);
		ASSERT_GT(supply, 0);
		// The recipient has acted this round, so a granted tonic waits for its next normal turn.
		auto state = patient->acquireState();
		state->movedThisRound = true;
		publish(*state);
	}

	void publish(battle::CUnitState & state, int64_t health = 0)
	{
		BattleUnitsChanged pack;
		pack.battleID = BattleID(0);
		UnitChanges update(state.unitId(), UnitChanges::EOperation::UPDATE);
		update.data = state.save();
		update.healthDelta = health;
		pack.changedStacks.push_back(std::move(update));
		gameHandler->sendAndApply(pack);
	}

	void injure(CStack * unit, int64_t damage)
	{
		auto changed = unit->acquireState();
		changed->damage(damage);
		publish(*changed, -damage);
	}

	void addEffect(CStack * unit, SpellID spell, BonusType type = BonusType::STACKS_SPEED, int value = -1)
	{
		Bonus effect(BonusDuration::N_TURNS, type, BonusSource::SPELL_EFFECT, value, BonusSourceID(spell));
		effect.turnsRemain = 3;
		SetStackEffect packet;
		packet.battleID = BattleID(0);
		packet.toAdd.emplace_back(unit->unitId(), std::vector<Bonus>{effect});
		gameHandler->sendAndApply(packet);
	}

	bool hasSpell(const CStack * unit, SpellID spell) const
	{
		return unit->hasBonus(Selector::source(BonusSource::SPELL_EFFECT, BonusSourceID(spell)));
	}

	bool treat(const CStack * target = nullptr)
	{
		BattleSetActiveStack active;
		active.battleID = BattleID(0);
		active.stack = tent->unitId();
		active.reason = BattleUnitTurnReason::TURN_QUEUE;
		gameHandler->sendAndApply(active);
		BattleAction action;
		action.side = BattleSide::ATTACKER;
		action.actionType = EActionType::STACK_HEAL;
		action.stackNumber = tent->unitId();
		action.aimToUnit(target ? target : patient);
		return gameHandler->battles->makePlayerBattleAction(BattleID(0), PlayerColor(0), action);
	}
};

TEST_F(TentActionTest, HospitallerFollowsCureOrderWoundsThenCasualties)
{
	ASSERT_NO_FATAL_FAILURE(prepare("new-horizons:hospitallerPavilion"));
	const auto maximum = patient->getMaxHealth();
	injure(patient, 2 * maximum + 30); // two casualties and a 30 HP wound
	ASSERT_EQ(patient->getCount(), 8);
	const auto budget = tentActions::hospitallerTreatment(supply);
	ASSERT_GT(budget, 30);
	ASSERT_LT(budget, 30 + 2 * maximum);
	const auto preview = battle()->battleGetFirstAidHealingPreview(tent, patient);
	EXPECT_EQ(preview.survivorHealedHP, 30);
	EXPECT_EQ(preview.restoredHP, budget - 30);
	const auto before = patient->getAvailableHealth();
	ASSERT_TRUE(treat());
	EXPECT_EQ(patient->getAvailableHealth(), before + budget);
	EXPECT_EQ(patient->getCount(), 8 + preview.restoredCount);
	EXPECT_GE(preview.restoredCount, 1);
}

TEST_F(TentActionTest, HospitallerTreatsOnlyLivingStacksAndNoLongerCleanses)
{
	ASSERT_NO_FATAL_FAILURE(prepare("new-horizons:hospitallerPavilion"));
	addEffect(patient, SpellID::SLOW);
	EXPECT_FALSE(battle()->battleCanHealWithFirstAidTent(tent, patient)) << "A healthy stack has nothing to treat";
	EXPECT_FALSE(treat());
	EXPECT_TRUE(hasSpell(patient, SpellID::SLOW));
	injure(patient, 40);
	ASSERT_TRUE(treat());
	EXPECT_TRUE(hasSpell(patient, SpellID::SLOW)) << "The Hospitaller Pavilion no longer cleanses";
}

TEST_F(TentActionTest, HospitallerRefusesUndead)
{
	ASSERT_NO_FATAL_FAILURE(prepare("new-horizons:hospitallerPavilion", "core:boneDragon"));
	injure(patient, 40);
	EXPECT_FALSE(battle()->battleCanHealWithFirstAidTent(tent, patient));
	EXPECT_FALSE(treat());
}

TEST_F(TentActionTest, ArcaneWardRemovesTheOldestHarmfulEffectAndReturnsMana)
{
	ASSERT_NO_FATAL_FAILURE(prepare("new-horizons:arcaneWardTent"));
	EXPECT_FALSE(battle()->battleCanHealWithFirstAidTent(tent, patient)) << "The ward needs an effect to remove";
	injure(patient, 40);
	EXPECT_FALSE(battle()->battleCanHealWithFirstAidTent(tent, patient)) << "The ward does not treat wounds";
	addEffect(patient, SpellID::SLOW);
	addEffect(patient, SpellID::CURSE, BonusType::ALWAYS_MINIMUM_DAMAGE, 1);
	SetMana drain(attackerSideHero->id, SetMana::Operation::SET_NORMAL, 0);
	gameHandler->sendAndApply(drain);
	ASSERT_EQ(attackerSideHero->getNormalSpellPoints(), 0);
	ASSERT_TRUE(hasSpell(patient, SpellID::SLOW));
	ASSERT_TRUE(hasSpell(patient, SpellID::CURSE));
	ASSERT_GT(tentActions::arcaneWardMana(supply), 0);
	ASSERT_GE(attackerSideHero->manaLimit(), tentActions::arcaneWardMana(supply));
	const auto health = patient->getAvailableHealth();
	ASSERT_TRUE(treat());
	EXPECT_FALSE(hasSpell(patient, SpellID::SLOW));
	EXPECT_TRUE(hasSpell(patient, SpellID::CURSE)) << "Only one effect is removed";
	EXPECT_EQ(attackerSideHero->getNormalSpellPoints(), tentActions::arcaneWardMana(supply));
	EXPECT_EQ(patient->getAvailableHealth(), health);
}

TEST_F(TentActionTest, ArcaneWardManaStopsAtMaximumMana)
{
	ASSERT_NO_FATAL_FAILURE(prepare("new-horizons:arcaneWardTent"));
	addEffect(patient, SpellID::SLOW);
	const auto maximum = attackerSideHero->manaLimit();
	ASSERT_GT(maximum, 0);
	SetMana nearlyFull(attackerSideHero->id, SetMana::Operation::SET_NORMAL, maximum - 1);
	gameHandler->sendAndApply(nearlyFull);
	EXPECT_EQ(battle()->battleGetFirstAidHealingPreview(tent, patient).mana, 1);
	ASSERT_TRUE(treat());
	EXPECT_EQ(attackerSideHero->getNormalSpellPoints(), maximum);
}

TEST_F(TentActionTest, WitchHutTreatsAndCastsOneMissingNatureOrShadowBuff)
{
	ASSERT_NO_FATAL_FAILURE(prepare("new-horizons:witchDoctorsHut"));
	const auto pool = tentActions::witchHutSpellPool();
	ASSERT_EQ(pool.size(), 3u);
	injure(patient, 100);
	const auto context = tentActions::context(*battle(), tent);
	ASSERT_TRUE(context);
	EXPECT_EQ(tentActions::plan(*context, *patient).buffs, pool) << "Every pool spell is castable by the Tent";
	const auto before = patient->getAvailableHealth();
	ASSERT_TRUE(treat());
	EXPECT_EQ(patient->getAvailableHealth() - before, std::min<int64_t>(100, tentActions::witchHutTreatment(supply)));
	const auto granted = std::count_if(pool.begin(), pool.end(), [&](SpellID spell) { return hasSpell(patient, spell); });
	EXPECT_EQ(granted, 1);
}

TEST_F(TentActionTest, WitchHutOnAHealthyStackStillGrantsABuffItLacks)
{
	ASSERT_NO_FATAL_FAILURE(prepare("new-horizons:witchDoctorsHut"));
	const auto pool = tentActions::witchHutSpellPool();
	ASSERT_FALSE(pool.empty());
	for(size_t index = 1; index < pool.size(); ++index)
		addEffect(patient, pool[index], BonusType::PRIMARY_SKILL, 0);
	ASSERT_TRUE(battle()->battleCanHealWithFirstAidTent(tent, patient));
	ASSERT_TRUE(treat());
	EXPECT_TRUE(hasSpell(patient, pool.front())) << "The only buff the stack lacks";
	EXPECT_FALSE(battle()->battleCanHealWithFirstAidTent(tent, patient)) << "Healthy and holding every buff";
}

TEST_F(TentActionTest, WitchHutTreatsImmortalFleshAsAlreadyRegenerating)
{
	ASSERT_NO_FATAL_FAILURE(prepare("new-horizons:witchDoctorsHut", "core:chaosHydra"));
	const auto pool = tentActions::witchHutSpellPool();
	ASSERT_EQ(pool.size(), 3u);
	const auto regeneration = pool.front();
	ASSERT_EQ(regeneration.toSpell()->getJsonKey(), "new-horizons:regeneration");
	injure(patient, 100);
	const SecondarySkill beasts(SecondarySkill::decode("new-horizons:bulwarkOfTheMire"));
	attackerSideHero->setSecSkillLevel(beasts, 2, ChangeValueMode::ABSOLUTE);
	const auto context = tentActions::context(*battle(), tent);
	ASSERT_TRUE(context);
	EXPECT_TRUE(vstd::contains(tentActions::plan(*context, *patient).buffs, regeneration));
	attackerSideHero->setSecSkillLevel(beasts, 3, ChangeValueMode::ABSOLUTE);
	ASSERT_TRUE(beastAbility::has(*patient, beastAbility::Ability::IMMORTAL_FLESH));
	const auto offered = tentActions::plan(*context, *patient).buffs;
	EXPECT_FALSE(vstd::contains(offered, regeneration));
	EXPECT_EQ(offered.size(), 2u) << "Hydra's Vitality or Vampirism instead";
}

TEST_F(TentActionTest, YurtTonicRestoresItsShareOfMeleeDamageAndLeftoverRestoresCasualties)
{
	ASSERT_NO_FATAL_FAILURE(prepare("new-horizons:shamansYurt", "core:behemoth", 10, true));
	injure(patient, patient->getMaxHealth() + 10); // a 10 HP wound and one casualty
	const auto countBefore = patient->getCount();
	ASSERT_TRUE(treat());
	const auto expected = newHorizonsEquipment::tentTonicGrant(supply, 100);
	EXPECT_EQ(patient->tentRiders, expected);
	EXPECT_FALSE(patient->tentRiders.tonicArmed);
	newHorizonsEquipment::beginTentRecipientActivation(*gameHandler, *battle(), *patient, BattleUnitTurnReason::TURN_QUEUE);
	ASSERT_TRUE(patient->tentRiders.tonicArmed);
	const auto enemyBefore = enemy->getAvailableHealth();
	const auto healthBefore = patient->getAvailableHealth();
	ASSERT_TRUE(attack(patient, enemy->getPosition()));
	const auto removed = enemyBefore - enemy->getAvailableHealth();
	ASSERT_GT(removed, 0);
	const auto restored = std::min(expected.tonicCapHP, removed * expected.tonicBasisPoints / 10000);
	ASSERT_GT(restored, 10) << "The scenario needs leftover healing past the wound";
	EXPECT_EQ(patient->getAvailableHealth() - healthBefore, std::min<int64_t>(restored, patient->getMaxHealth() + 10));
	EXPECT_EQ(patient->getCount(), countBefore + 1) << "Leftover healing restores the casualty";
	EXPECT_TRUE(patient->tentRiders.empty()) << "The tonic is spent";
}

TEST_F(TentActionTest, YurtTonicIsHeldUntilTheNextNormalTurnAndDiscardedUnused)
{
	ASSERT_NO_FATAL_FAILURE(prepare("new-horizons:shamansYurt"));
	ASSERT_TRUE(treat()) << "A healthy melee stack may receive the tonic";
	EXPECT_FALSE(treat()) << "An identical tonic is not an improvement";
	newHorizonsEquipment::expireTentOutgoingAtRoundEnd(*gameHandler, *battle());
	EXPECT_FALSE(patient->tentRiders.empty()) << "An unarmed tonic is held across rounds";
	newHorizonsEquipment::beginTentRecipientActivation(*gameHandler, *battle(), *patient, BattleUnitTurnReason::TURN_QUEUE);
	ASSERT_TRUE(patient->tentRiders.tonicArmed);
	newHorizonsEquipment::completeTentRecipientActivation(*gameHandler, *battle(), *patient, false);
	EXPECT_TRUE(patient->tentRiders.empty());
}

TEST_F(TentActionTest, YurtTonicRequiresAnOrdinaryCreatureAttacker)
{
	ASSERT_NO_FATAL_FAILURE(prepare("new-horizons:shamansYurt"));
	EXPECT_FALSE(battle()->battleCanHealWithFirstAidTent(tent, tent));
	const auto context = tentActions::context(*battle(), tent);
	ASSERT_TRUE(context);
	EXPECT_EQ(context->kind, tentActions::Kind::SHAMAN_TONIC);
	EXPECT_TRUE(tentActions::plan(*context, *patient).legal());
}

TEST_F(TentActionTest, CombatTitleNamesTheDeployedVariantForEveryFactionTent)
{
	constexpr std::array<const char *, 9> tents{
		"new-horizons:hospitallerPavilion", "new-horizons:groveSanctuary", "new-horizons:arcaneWardTent",
		"new-horizons:painAltar", "new-horizons:embalmersPavilion", "new-horizons:shadowApothecary",
		"new-horizons:shamansYurt", "new-horizons:witchDoctorsHut", "new-horizons:elementalSanctuary"};
	ASSERT_NO_FATAL_FAILURE(prepare(tents.front()));
	for(const auto * item : tents)
	{
		SCOPED_TRACE(item);
		const ArtifactID id(ArtifactID::decode(item));
		ASSERT_NE(id, ArtifactID::NONE);
		giveArtifact(attackerSideHero, id, ArtifactPosition::MACH3);
		EXPECT_EQ(newHorizonsEquipment::deployedMachineName(attackerSideHero, *tent), id.toArtifact()->getNameTranslated());
	}
	// A cross-faction Tent keeps its own name: the variant follows the item, not the hero.
	ASSERT_NE(attackerSideHero->getFactionID(), FactionID::STRONGHOLD);
	giveArtifact(attackerSideHero, ArtifactID(ArtifactID::decode("new-horizons:shamansYurt")), ArtifactPosition::MACH3);
	EXPECT_EQ(newHorizonsEquipment::deployedMachineName(attackerSideHero, *tent), "Shaman's Yurt");
	// Fortress's Tent is the Mire Coven Lodge (renamed from Witch's Hut, the adventure-map Witch Hut's
	// name); its identifier is unchanged so saves keep it.
	giveArtifact(attackerSideHero, ArtifactID(ArtifactID::decode("new-horizons:witchDoctorsHut")), ArtifactPosition::MACH3);
	EXPECT_EQ(newHorizonsEquipment::deployedMachineName(attackerSideHero, *tent), "Mire Coven Lodge");
	EXPECT_EQ(newHorizonsEquipment::deployedMachineName(attackerSideHero, *patient), "");
	giveArtifact(attackerSideHero, ArtifactID(ArtifactID::FIRST_AID_TENT), ArtifactPosition::MACH3);
	EXPECT_EQ(newHorizonsEquipment::deployedMachineName(attackerSideHero, *tent), "") << "A plain Tent keeps the creature name";
}

// The battlefield figure and the queue portrait of a machine come from this query, which each player
// asks through the own callback. That callback hides the opposing hero, never the machine it fields.
TEST_F(TentActionTest, BothPlayersSeeTheItemOfEachDeployedFactionMachine)
{
	struct Faction { const char * tent; const char * cart; };
	constexpr std::array<Faction, 9> factions{{
		{"hospitallerPavilion", "royalSupplyWagon"}, {"groveSanctuary", "enchantedQuiver"},
		{"arcaneWardTent", "arcaneCapacitor"}, {"painAltar", "hellforge"},
		{"embalmersPavilion", "soulReliquary"}, {"shadowApothecary", "obeliskOfMalassa"},
		{"shamansYurt", "musterDrum"}, {"witchDoctorsHut", "venomCauldron"},
		{"elementalSanctuary", "elementalPrism"}}};
	const auto itemOf = [](const char * name) { return ArtifactID(ArtifactID::decode(std::string("new-horizons:") + name)); };
	ASSERT_NO_FATAL_FAILURE(prepare("new-horizons:hospitallerPavilion"));

	for(const auto side : {BattleSide::ATTACKER, BattleSide::DEFENDER})
	{
		auto * hero = side == BattleSide::ATTACKER ? attackerSideHero : defenderSideHero;
		const auto hex = [side](int row) { return BattleHex(side == BattleSide::ATTACKER ? 2 : 14, row); };
		const auto * sideTent = addStack(side, CreatureID(CreatureID::FIRST_AID_TENT), hex(1), 1);
		const auto * sideCart = addStack(side, CreatureID(CreatureID::AMMO_CART), hex(9), 1);
		ASSERT_NE(sideTent, nullptr);
		ASSERT_NE(sideCart, nullptr);
		for(const auto & faction : factions)
		{
			SCOPED_TRACE(faction.tent);
			giveArtifact(hero, itemOf(faction.tent), ArtifactPosition::MACH3);
			giveArtifact(hero, itemOf(faction.cart), ArtifactPosition::MACH2);
			for(const auto viewer : {BattleSide::ATTACKER, BattleSide::DEFENDER})
			{
				const CPlayerBattleCallback view(battle(), battle()->getSidePlayer(viewer));
				ASSERT_EQ(view.battleGetFightingHero(side) != nullptr, viewer == side) << "The opposing hero stays hidden";
				const auto * tentItem = view.battleGetDeployedMachineItem(*sideTent);
				const auto * cartItem = view.battleGetDeployedMachineItem(*sideCart);
				ASSERT_NE(tentItem, nullptr);
				ASSERT_NE(cartItem, nullptr);
				EXPECT_EQ(tentItem->getId(), itemOf(faction.tent));
				EXPECT_EQ(cartItem->getId(), itemOf(faction.cart));
				EXPECT_FALSE(tentItem->getBattleAnimation().empty());
				EXPECT_FALSE(cartItem->getBattleAnimation().empty());
				EXPECT_EQ(view.battleGetDeployedMachineItem(*patient), nullptr);
			}
		}
	}
}
}
