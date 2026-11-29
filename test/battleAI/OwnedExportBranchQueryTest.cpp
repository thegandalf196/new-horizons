/*
 * OwnedExportBranchQueryTest.cpp, part of VCMI engine
 * Authors: listed in file AUTHORS in main folder
 * License: GNU General Public License v2.0 or later; see license.txt.
 */
#include "StdInc.h"
#include "OwnedExportMeleeFixture.h"
#include "../../lib/bonuses/Limiters.h"
#include "../../lib/bonuses/Updaters.h"
#include "../../lib/bonuses/ProjectedBonusView.h"
#include "../../lib/gameState/GameStatePackVisitor.h"
#include "../../lib/networkPacks/SetStackEffect.h"
#include <stdexcept>

TEST_F(OwnedExportMeleeTest, CastleChronologyReadsOwnedLocalProvidersAcrossLazyAndMaterializedUnits)
{
	ASSERT_NO_FATAL_FAILURE(prepareSequence(false, false));
	giveArtifact(attackerSideHero, ArtifactID(ArtifactID::decode("new-horizons:hospitallerPavilion")), ArtifactPosition::MACH3);
	Bonus local(BonusDuration::N_TURNS, BonusType::STACKS_SPEED, BonusSource::SPELL_EFFECT,
		2, BonusSourceID(SpellID(SpellID::HASTE)));
	local.turnsRemain = 3;
	local.spellApplicationOrder = 9;
	incoming->addNewBonus(std::make_shared<Bonus>(local));
	auto inherited = aura(BonusDuration::N_TURNS, BonusType::STACKS_SPEED);
	inherited.source = BonusSource::SPELL_EFFECT;
	inherited.sid = BonusSourceID(SpellID(SpellID::SLOW));
	inherited.turnsRemain = 3;
	inherited.spellApplicationOrder = 17;
	braced->addNewBonus(std::make_shared<Bonus>(inherited));
	captureOwned();
	ASSERT_NO_FATAL_FAILURE(startOwned());
	auto sibling = std::make_shared<HypotheticBattle>(environment.get(), known);
	const auto * lazy = seed->battleGetUnitByID(braced->unitId());
	ASSERT_NE(lazy, nullptr);
	ASSERT_EQ(dynamic_cast<const StackWithBonuses *>(lazy), nullptr);
	const auto * provider = dynamic_cast<const ProjectedBonusView *>(lazy->getBonusBearer());
	ASSERT_NE(provider, nullptr);
	const auto lazyEffects = provider->sourceLocalSpellEffects();
	ASSERT_EQ(lazyEffects.size(), 1u);
	EXPECT_EQ(lazyEffects.front().spellApplicationOrder, 17);
	const auto * materialized = dynamic_cast<const StackWithBonuses *>(known->battleGetUnitByID(braced->unitId()));
	ASSERT_NE(materialized, nullptr);
	ASSERT_TRUE(materialized->usesCanonicalMovementQuery(*known));
	EXPECT_FALSE(materialized->usesCanonicalMovementQuery(*sibling));
	const auto own = known->getLocalSpellEffects(incoming->unitId());
	ASSERT_EQ(own.size(), 1u);
	EXPECT_EQ(own.front().sid, local.sid);
	EXPECT_EQ(own.front().spellApplicationOrder, 9);
	const auto auraSource = known->getLocalSpellEffects(braced->unitId());
	ASSERT_EQ(auraSource.size(), 1u);
	EXPECT_EQ(auraSource.front().spellApplicationOrder, 17);
	ASSERT_NE(known->getForUpdate(incoming->unitId()), nullptr);
	const auto nativeBefore = gameState()->saveToMemory();
	const auto rngBefore = projectedHitTest::serialized(*gameHandler->randomizer);
	Bonus added(BonusDuration::N_TURNS, BonusType::MORALE, BonusSource::SPELL_EFFECT,
		1, BonusSourceID(SpellID(SpellID::BLESS)));
	added.turnsRemain = 3;
	SetStackEffect packet;
	packet.battleID = known->getBattleID();
	packet.toAdd.emplace_back(incoming->unitId(), std::vector<Bonus>{added});
	// The private melee-origin slice deliberately excludes spell refresh/control application.
	BattleStatePackVisitor visitor(*known);
	EXPECT_THROW(packet.visit(visitor), std::invalid_argument);
	ASSERT_EQ(known->getLocalSpellEffects(incoming->unitId()).size(), 1u);
	EXPECT_EQ(known->getLocalSpellEffects(incoming->unitId()).front().spellApplicationOrder, 9);
	// Use the ordinary player-view spell callback used by equipment/spell AI for actual publication.
	auto player = std::make_shared<CPlayerBattleCallback>(battle(), PlayerColor(0));
	auto ordinaryParent = std::make_shared<HypotheticBattle>(environment.get(), player);
	ASSERT_FALSE(ordinaryParent->initialExportSubject());
	ASSERT_NE(ordinaryParent->getForUpdate(incoming->unitId()), nullptr);
	auto ordinary = std::make_shared<HypotheticBattle>(environment.get(), ordinaryParent);
	auto ordinarySibling = std::make_shared<HypotheticBattle>(environment.get(), ordinaryParent);
	SetStackEffect applied = packet;
	applied.toAdd.front().second.front() = added; // Reset the failed packet's stamp before normal application.
	ASSERT_NO_THROW(ordinary->getServerCallback()->apply(applied));
	ASSERT_EQ(applied.toAdd.front().second.front().spellApplicationOrder, 18);
	const auto changed = ordinary->getLocalSpellEffects(incoming->unitId());
	ASSERT_EQ(changed.size(), 2u);
	EXPECT_TRUE(std::ranges::any_of(changed, [&](const auto & effect)
	{ return effect.sid == added.sid && effect.spellApplicationOrder == 18; }));
	EXPECT_TRUE(std::ranges::any_of(changed, [&](const auto & effect)
	{ return effect.sid == local.sid && effect.spellApplicationOrder == 9; }));
	ASSERT_EQ(ordinaryParent->getLocalSpellEffects(incoming->unitId()).size(), 1u);
	EXPECT_EQ(ordinaryParent->getLocalSpellEffects(incoming->unitId()).front().spellApplicationOrder, 9);
	ASSERT_EQ(ordinarySibling->getLocalSpellEffects(incoming->unitId()).size(), 1u);
	EXPECT_EQ(ordinarySibling->getLocalSpellEffects(incoming->unitId()).front().spellApplicationOrder, 9);
	EXPECT_EQ(sibling->getLocalSpellEffects(incoming->unitId()).size(), 1u);
	EXPECT_EQ(battle()->getLocalSpellEffects(incoming->unitId()).size(), 1u);
	EXPECT_EQ(known->getLocalSpellEffects(braced->unitId()).front().spellApplicationOrder, 17);
	EXPECT_EQ(gameState()->saveToMemory(), nativeBefore);
	EXPECT_EQ(projectedHitTest::serialized(*gameHandler->randomizer), rngBefore);
}

TEST_F(OwnedExportMeleeTest, DirectScalarMovementUsesCurrentCanonicalPositionNotAStaleArenaMirror)
{
	ASSERT_NO_FATAL_FAILURE(prepareSequence(false, false));
	captureOwned();
	auto record = aura(BonusDuration::ONE_BATTLE);
	record.limiter = std::make_shared<UnitOnHexLimiter>(BattleHexArray{BattleHex(90)});
	addOrigin(*incoming, record);
	startOwned();
	auto left = std::make_shared<HypotheticBattle>(environment.get(), known);
	auto right = std::make_shared<HypotheticBattle>(environment.get(), known);
	const int originalAttack = right->battleGetUnitByID(incoming->unitId())->getAttack(false);
	left->getForUpdate(incoming->unitId())->setPosition(BattleHex(90));
	EXPECT_EQ(left->battleGetUnitByID(incoming->unitId())->getAttack(false), originalAttack + 4);
	EXPECT_EQ(right->battleGetUnitByID(incoming->unitId())->getAttack(false), originalAttack);
	EXPECT_EQ(incoming->getPosition(), BattleHex(89));
	// This is callback/query parity, not a claim that the movement-invariant
	// melee adapter can yet admit a position-sensitive arrival stage.
	EXPECT_FALSE(left->getForUpdate(incoming->unitId())->hasMovementInvariantBonusSources());
}

TEST_F(OwnedExportMeleeTest, ActualOriginatingPropagationUpdaterSeesTheCurrentSourceCountAtAdd)
{
	ASSERT_NO_FATAL_FAILURE(prepareSequence(false, false));
	captureOwned();
	startOwned();
	auto source = known->getForUpdate(incoming->unitId());
	const int originalAttack = known->battleGetUnitByID(braced->unitId())->getAttack(false);
	int64_t damage = 10LL * source->getMaxHealth();
	source->damage(damage, false, battle::DamageProvenance::PHYSICAL_CREATURE);
	ASSERT_EQ(source->getCount(), 90);
	auto record = aura(BonusDuration::ONE_BATTLE);
	record.propagationUpdater = std::make_shared<TimesStackSizeUpdater>(0, 1000, 10, 1);
	source->addUnitBonus({record});
	EXPECT_EQ(known->battleGetUnitByID(braced->unitId())->getAttack(false), originalAttack + 9);
	damage = 10LL * source->getMaxHealth();
	source->damage(damage, false, battle::DamageProvenance::PHYSICAL_CREATURE);
	ASSERT_EQ(source->getCount(), 80);
	auto continuation = std::make_shared<HypotheticBattle>(environment.get(), known);
	source.reset();
	known.reset();
	seed.reset();
	EXPECT_EQ(continuation->battleGetUnitByID(braced->unitId())->getAttack(false), originalAttack + 9);
	EXPECT_EQ(continuation->battleGetUnitByID(incoming->unitId())->getCount(), 80);
}

TEST_F(OwnedExportMeleeTest, RealOwnedSequenceKeepsBothRngsAndOriginalParentStateUnchanged)
{
	ASSERT_NO_FATAL_FAILURE(prepareSequence());
	captureOwned();
	addOrigin(*incoming, aura(BonusDuration::UNTIL_AFTER_ATTACK_SEQUENCE));
	startOwned();
	const auto parent = known->battleGetUnitByID(incoming->unitId())->acquireState()->save();
	const auto native = incoming->acquireState()->save();
	const auto serverRng = projectedHitTest::serialized(*gameHandler->randomizer);
	const auto gameRng = projectedHitTest::serialized(dynamic_cast<CRandomGenerator &>(*getRNG()));
	const auto result = project();
	ASSERT_TRUE(result.meleeSequenceComplete());
	EXPECT_EQ(known->battleGetUnitByID(incoming->unitId())->acquireState()->save(), parent);
	EXPECT_EQ(incoming->acquireState()->save(), native);
	EXPECT_EQ(projectedHitTest::serialized(*gameHandler->randomizer), serverRng);
	EXPECT_EQ(projectedHitTest::serialized(dynamic_cast<CRandomGenerator &>(*getRNG())), gameRng);
	EXPECT_FALSE(result.activationComplete);
	EXPECT_FALSE(result.absoluteHorizonComplete);
}

TEST_F(OwnedExportMeleeTest, ForeignSiblingStateCannotMasqueradeAsThisBranchsCanonicalQueryOwner)
{
	ASSERT_NO_FATAL_FAILURE(prepareSequence(false, false));
	captureOwned();
	startOwned();
	auto left = std::make_shared<HypotheticBattle>(environment.get(), known);
	auto right = std::make_shared<HypotheticBattle>(environment.get(), known);
	const auto native = incoming->acquireState()->save();
	right->stackStates[incoming->unitId()] = left->getForUpdate(incoming->unitId());
	EXPECT_THROW(right->battleGetUnitByID(incoming->unitId()), std::invalid_argument);
	EXPECT_EQ(incoming->acquireState()->save(), native);
	EXPECT_EQ(left->battleGetUnitByID(incoming->unitId())->getAvailableHealth(), incoming->getAvailableHealth());
}

TEST_F(OwnedExportMeleeTest, CreatureAuraHasAnActualNativeRecipientButNeverChangesEitherHero)
{
	ASSERT_NO_FATAL_FAILURE(prepareSequence(false, false));
	releaseKnown();
	const int incomingAttack = incoming->getAttack(false), bracedAttack = braced->getAttack(false);
	auto record = std::make_shared<Bonus>(aura(BonusDuration::ONE_BATTLE));
	incoming->addNewBonus(record);
	ASSERT_TRUE(vstd::contains(*incoming->getUnstackedBonuses(Selector::all), record));
	ASSERT_TRUE(vstd::contains(*braced->getUnstackedBonuses(Selector::all), record));
	ASSERT_FALSE(vstd::contains(*attackerSideHero->getUnstackedBonuses(Selector::all), record));
	ASSERT_FALSE(vstd::contains(*defenderSideHero->getUnstackedBonuses(Selector::all), record));
	ASSERT_EQ(incoming->getAttack(false), incomingAttack + 4);
	ASSERT_EQ(braced->getAttack(false), bracedAttack + 4);
	captureOwned();
	ASSERT_NO_FATAL_FAILURE(startOwned());
	EXPECT_EQ(known->battleGetUnitByID(incoming->unitId())->getAttack(false), incomingAttack + 4);
	EXPECT_EQ(known->battleGetUnitByID(braced->unitId())->getAttack(false), bracedAttack + 4);
	auto result = project();
	ASSERT_TRUE(result.meleeSequenceComplete()) << static_cast<int>(result.stop);
	const auto frozen = freezeOracle(result);
	retire(result);
	ASSERT_NO_FATAL_FAILURE(compareNativeFrozen(frozen));
}

TEST_F(OwnedExportMeleeTest, AnActualProjectedHeroAuraStillCannotBypassTheFullIdentityWitness)
{
	ASSERT_NO_FATAL_FAILURE(prepareSequence(false, false));
	captureOwned();
	auto record = aura(BonusDuration::ONE_BATTLE, BonusType::UNLIMITED_RETALIATIONS);
	record.limiter.reset(); // Explicit negative control outside this creature-only fixture domain.
	addOrigin(*incoming, record);
	ASSERT_NO_FATAL_FAILURE(startOwned());
	const auto projected = seed->world().projectedHeroBonuses(BattleSide::ATTACKER, true);
	ASSERT_FALSE(projected->empty());
	EXPECT_FALSE(attackerSideHero->hasBonusOfType(BonusType::UNLIMITED_RETALIATIONS));
	EXPECT_TRUE(vstd::contains_if(*projected, [](const auto & bonus)
	{
		return bonus->type == BonusType::UNLIMITED_RETALIATIONS;
	}));
	const auto result = project();
	EXPECT_EQ(result.stop, heroOrderValue::MeleeSequenceStop::INPUT_OR_MOVEMENT_UNAVAILABLE);
	EXPECT_FALSE(result.branch);
	EXPECT_TRUE(result.hits.empty());
	EXPECT_FALSE(attackerSideHero->hasBonusOfType(BonusType::UNLIMITED_RETALIATIONS));
}
