/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "CastleSpecialtyFixture.h"
#include "BattleStartSnapshotFixture.h"
#include "../../../lib/entities/hero/NewHorizonsDungeonSpecialties.h"
#include "../../../lib/entities/hero/NewHorizonsSchoolSpellcraft.h"
#include "../../../lib/battle/NewHorizonsPlague.h"
#include "../../../lib/battle/NewHorizonsSoulChain.h"
#include "../../../lib/battle/NewHorizonsIronAndShadow.h"
#include "../../../lib/battle/BattleAttackInfo.h"
#include "../../../lib/battle/CUnitState.h"
#include "../../../lib/bonuses/BonusList.h"
#include "../../../lib/networkPacks/PacksForClientBattle.h"
#include "../../../lib/spells/NewHorizonsMindtap.h"
#include "../../../lib/spells/ISpellMechanics.h"
#include "../../../lib/spells/CSpell.h"
#include "../../../lib/spells/SpellEffectPreview.h"
#include "../../../lib/spells/RecipientSpellEffectPreview.h"
#include <array>
#include <utility>
#include <vector>
namespace
{
class DungeonSpellSpecialtiesTest : public CastleSpecialtyTest
{
protected:
	void arena(const char * hero, int level)
	{
		ASSERT_NO_FATAL_FAILURE(specialist(hero, level, false));
		ASSERT_NO_FATAL_FAILURE(emptyField());
		active = place(BattleSide::ATTACKER, "core:pikeman", BattleHex(4, 5), 100, 1000);
		enemy = place(BattleSide::DEFENDER, "core:halberdier", BattleHex(9, 5), 1000, 100);
		ASSERT_TRUE(active && enemy);
		ASSERT_NO_FATAL_FAILURE(beginCombat());
		ASSERT_NO_FATAL_FAILURE(activate(active));
	}
	std::vector<Bonus> ironShadowMarks() const
	{
		std::vector<Bonus> result;
		const auto bonuses = enemy->getBonusesOfType(BonusType::NONE);
		for(const auto & bonus : *bonuses)
			if(bonus->stacking == "new-horizons:dungeon-specialty:iron-and-shadow")
				result.push_back(*bonus);
		return result;
	}
	void replaceIronShadow(const Bonus & mark)
	{
		SetStackEffect packet;
		packet.battleID = BattleID(0);
		packet.toRemove.emplace_back(enemy->unitId(), ironShadowMarks());
		packet.toAdd.emplace_back(enemy->unitId(), std::vector<Bonus>{mark});
		gameHandler->sendAndApply(packet);
	}
	void expectAcceptedEnemyMindtap(bool known, bool captured)
	{
		ASSERT_NO_FATAL_FAILURE(arena("core:geon", 1));
		attackerSideHero->setPrimarySkill(PrimarySkill::KNOWLEDGE, 100, ChangeValueMode::ABSOLUTE);
		ASSERT_GE(attackerSideHero->manaLimit(), 100);
		attackerSideHero->initializeSpellPoints(10, 7);
		attackerSideHero->removeAllSpells();
		if(known) attackerSideHero->addSpellToSpellbook(SpellID::FIREBALL);
		ASSERT_EQ(attackerSideHero->spellbookContainsSpell(SpellID::FIREBALL), known);
		EXPECT_EQ(newHorizonsHeroes::mindtapManaPermille(attackerSideHero), captured ? 250 : 0);
		ASSERT_NO_FATAL_FAILURE(book(defenderSideHero, SpellID::FIREBALL, "new-horizons:havocMagic"));
		defenderSideHero->setPrimarySkill(PrimarySkill::KNOWLEDGE, 100, ChangeValueMode::ABSOLUTE);
		defenderSideHero->setPrimarySkill(PrimarySkill::SPELL_POWER, 0, ChangeValueMode::ABSOLUTE);
		ASSERT_GE(defenderSideHero->manaLimit(), 100);
		defenderSideHero->initializeSpellPoints(100, 0);
		ASSERT_NO_FATAL_FAILURE(activate(enemy));
		const auto cost = battle()->battleGetSpellCost(SpellID(SpellID::FIREBALL).toSpell(), defenderSideHero);
		const int expected = known && captured ? cost * 250 / 1000 : 0;
		if(known && captured) ASSERT_GT(expected, 0);
		const auto recipientNormal = attackerSideHero->getNormalSpellPoints();
		const auto recipientBuffer = attackerSideHero->getBufferSpellPoints();
		const auto casterMana = defenderSideHero->getManaAvailable();
		const auto targetHealth = active->getAvailableHealth();
		const auto casts = server.casts.size();
		const auto action = spellAt(BattleSide::DEFENDER, SpellID::FIREBALL, active);
		ASSERT_TRUE(submit(action, battle()->sideToPlayer(BattleSide::DEFENDER)));
		ASSERT_EQ(server.casts.size(), casts + 1);
		EXPECT_EQ(server.casts.back().announcement.paidHeroManaCost, cost);
		EXPECT_LT(active->getAvailableHealth(), targetHealth);
		// This ordinary enemy has no refund perk. Mindtap is independent recovery,
		// not a refund or a transfer from the caster's already-paid resources.
		EXPECT_EQ(defenderSideHero->getManaAvailable(), casterMana - cost);
		EXPECT_EQ(defenderSideHero->getNormalSpellPoints(), 100 - cost);
		EXPECT_EQ(defenderSideHero->getBufferSpellPoints(), 0);
		EXPECT_EQ(attackerSideHero->getNormalSpellPoints(), recipientNormal + expected);
		EXPECT_EQ(attackerSideHero->getBufferSpellPoints(), recipientBuffer);
		EXPECT_EQ(attackerSideHero->getManaAvailable(), recipientNormal + recipientBuffer + expected);
	}
	void prepareSoulChain(const char * hero, int level)
	{
		ASSERT_NO_FATAL_FAILURE(specialist(hero, level, false));
		const SpellID spell(SpellID::decode("new-horizons:soulChain"));
		ASSERT_NO_FATAL_FAILURE(book(attackerSideHero, spell, "new-horizons:shadowMagic"));
		ASSERT_NO_FATAL_FAILURE(emptyField());
		active = place(BattleSide::ATTACKER, "core:pikeman", BattleHex(4, 5), 100, 1000);
		ASSERT_NE(active, nullptr);
		for(const auto hex : {BattleHex(9, 3), BattleHex(11, 3), BattleHex(13, 3), BattleHex(10, 7), BattleHex(12, 7)})
		{
			auto * victim = place(BattleSide::DEFENDER, "core:pikeman", hex, 1000, 100);
			ASSERT_NE(victim, nullptr);
			chainTargets.push_back(victim);
		}
		ASSERT_NO_FATAL_FAILURE(beginCombat());
		ASSERT_NO_FATAL_FAILURE(activate(active));
	}
	BattleAction chainAction(size_t count) const
	{
		BattleAction action;
		action.actionType = EActionType::HERO_SPELL;
		action.side = BattleSide::ATTACKER;
		action.spell = SpellID(SpellID::decode("new-horizons:soulChain"));
		for(size_t index = 0; index < count; ++index) action.aimToUnit(chainTargets.at(index));
		return action;
	}
	void expectSoulChainPreviewMatchesLink(const BattleAction & action)
	{
		const auto link = newHorizonsSoulChain::linkFor(chainTargets[1]);
		ASSERT_TRUE(link);
		const int growth = newHorizonsHeroes::soulBinderEchoPercent(attackerSideHero);
		EXPECT_EQ(link->damageMultiplierPercent, 100 + growth);
		const int64_t expected = growth == 0 ? link->echoBasisPoints
			: static_cast<int64_t>(link->echoBasisPoints) * (100 + growth);
		const int scale = growth == 0 ? 100 : 10000;
		const auto book = newHorizonsMagic::spellEffectPreview(*attackerSideHero, *action.spell.toSpell(), battle());
		ASSERT_TRUE(book.primary);
		EXPECT_EQ(book.primary->value, expected);
		EXPECT_EQ(book.primary->scale, scale);
		spells::BattleCast probe(battle(), attackerSideHero, spells::Mode::HERO, action.spell.toSpell());
		const auto mechanics = action.spell.toSpell()->battleMechanics(&probe);
		const auto recipient = newHorizonsMagic::recipientSpellEffectPreview(*mechanics, chainTargets[1]);
		ASSERT_TRUE(recipient && recipient->effect.primary);
		EXPECT_EQ(recipient->effect.primary->value, expected);
		EXPECT_EQ(recipient->effect.primary->scale, scale);
	}
	std::vector<CStack *> chainTargets;
	CStack * active = nullptr;
	CStack * enemy = nullptr;
};
}
TEST_F(DungeonSpellSpecialtiesTest, AlamarSpreadNeverSelectsHisOwnTroops)
{
	arena("core:alamar", 10);
	EXPECT_FALSE(newHorizonsPlague::isSpreadRecipientReceptive(*battle(), BattleSide::ATTACKER, active));
	EXPECT_TRUE(newHorizonsPlague::isSpreadRecipientReceptive(*battle(), BattleSide::ATTACKER, enemy));
	EXPECT_EQ(newHorizonsHeroes::plaguebearerDamagePercent(attackerSideHero), 30);
	attackerSideHero->level = 30;
	EXPECT_EQ(newHorizonsHeroes::plaguebearerDamagePercent(attackerSideHero), 60);
}
TEST_F(DungeonSpellSpecialtiesTest, JedditeAddsVictimsAndCapsEchoGrowth)
{
	arena("core:jeddite", 1);
	for(const auto [level, maximum] : std::array<std::pair<int, int>, 9>{{
		{1, 3}, {4, 3}, {5, 4}, {9, 4}, {10, 5}, {14, 5}, {15, 6}, {19, 6}, {20, 7}}})
	{
		attackerSideHero->level = level;
		EXPECT_EQ(newHorizonsSoulChain::maximumTargets(*battle(), BattleSide::ATTACKER), maximum);
	}
	EXPECT_EQ(newHorizonsHeroes::soulBinderEchoPercent(attackerSideHero), 60);
}
TEST_F(DungeonSpellSpecialtiesTest, DeemerLearnsMeteorShowerAtTenAndSpellPolicyIsCaptured)
{
	specialist("core:deemer", 9, false);
	newHorizonsHeroes::learnStonefallSpells(*attackerSideHero);
	EXPECT_FALSE(attackerSideHero->spellbookContainsSpell(SpellID::METEOR_SHOWER));
	EXPECT_FALSE(newHorizonsHeroes::stonefallAllowsSpell(*attackerSideHero, SpellID::METEOR_SHOWER));
	attackerSideHero->level = 10;
	newHorizonsHeroes::learnStonefallSpells(*attackerSideHero);
	EXPECT_TRUE(attackerSideHero->spellbookContainsSpell(SpellID::METEOR_SHOWER));
	EXPECT_TRUE(newHorizonsHeroes::stonefallAllowsSpell(*attackerSideHero, SpellID::METEOR_SHOWER));
	EXPECT_EQ(newHorizonsHeroes::stonefallDamagePercent(attackerSideHero), 30);
}
TEST_F(DungeonSpellSpecialtiesTest, SephinrothThresholdPreservesHalfManaAndCombatCap)
{
	specialist("core:sephinroth", 2, false);
	EXPECT_EQ(newHorizonsHeroes::crystallizedManaCrystal(attackerSideHero, 19), 0);
	EXPECT_EQ(newHorizonsHeroes::crystallizedManaCrystal(attackerSideHero, 20), 1);
	EXPECT_EQ(newHorizonsHeroes::crystallizedManaCrystal(attackerSideHero, 39), 2);
	EXPECT_EQ(newHorizonsHeroes::crystallizedManaCrystal(attackerSideHero, std::numeric_limits<int64_t>::max()), 5);
	attackerSideHero->level = 30;
	EXPECT_EQ(newHorizonsHeroes::crystallizedManaCrystal(attackerSideHero, 49), 4);
	EXPECT_EQ(newHorizonsHeroes::crystallizedManaCrystal(attackerSideHero, 50), 5);
}
TEST_F(DungeonSpellSpecialtiesTest, MindtapRequiresKnownSpellAndUsesPaidCostWithoutChangingCaster)
{
	arena("core:geon", 1);
	attackerSideHero->addSpellToSpellbook(SpellID::FIREBALL);
	// Normal recovery needs real Knowledge-derived headroom; the TinyMap hero
	// starts at zero capacity after the battle fixture strips primary skills.
	attackerSideHero->setPrimarySkill(PrimarySkill::KNOWLEDGE, 100, ChangeValueMode::ABSOLUTE);
	ASSERT_GE(attackerSideHero->manaLimit(), 1);
	ASSERT_EQ(newHorizonsHeroes::mindtapManaPermille(attackerSideHero), 250);
	attackerSideHero->setNormalSpellPoints(0);
	const auto enemyMana = defenderSideHero->getManaAvailable();
	newHorizonsMindtap::apply(*gameHandler->spellcastEnvironment(), *battle(), BattleSide::DEFENDER, SpellID::FIREBALL, 7);
	EXPECT_EQ(attackerSideHero->getNormalSpellPoints(), 1);
	EXPECT_EQ(defenderSideHero->getManaAvailable(), enemyMana);
	newHorizonsMindtap::apply(*gameHandler->spellcastEnvironment(), *battle(), BattleSide::DEFENDER, SpellID::FIREBALL, 0);
	EXPECT_EQ(attackerSideHero->getNormalSpellPoints(), 1);
}
TEST_F(DungeonSpellSpecialtiesTest, DarkstornMarksOnlyEnemyPhysicalDamageUntilRoundEnd)
{
	arena("core:darkstorn", 10);
	ASSERT_NO_FATAL_FAILURE(book(attackerSideHero, SpellID::CURSE, "new-horizons:shadowMagic"));
	BattleAttackInfo attack(active, enemy, 0, false);
	EXPECT_DOUBLE_EQ(newHorizonsIronAndShadow::attackDamageMultiplier(*battle(), attack), 1.0);
	ASSERT_TRUE(submit(spellAt(BattleSide::ATTACKER, SpellID::CURSE, enemy)));
	EXPECT_DOUBLE_EQ(newHorizonsIronAndShadow::attackDamageMultiplier(*battle(), attack), 1.19);
	attack.physicalDamage = false;
	EXPECT_DOUBLE_EQ(newHorizonsIronAndShadow::attackDamageMultiplier(*battle(), attack), 1.0);
}

TEST_F(DungeonSpellSpecialtiesTest, IronShadowPacketRoundtripPreservesOwnerAndFinalizedDamage)
{
	ASSERT_NO_FATAL_FAILURE(arena("core:darkstorn", 10));
	ASSERT_NO_FATAL_FAILURE(book(attackerSideHero, SpellID::CURSE, "new-horizons:shadowMagic"));
	auto * eye = place(BattleSide::ATTACKER, "core:evilEye", BattleHex(3, 4), 25, 500);
	ASSERT_TRUE(eye && eye->isShooter());
	const BattleAttackInfo physical(eye, enemy, 0, true);
	const auto baseline = battle()->calculateDmgRange(physical);
	ASSERT_TRUE(submit(spellAt(BattleSide::ATTACKER, SpellID::CURSE, enemy)));
	const auto marks = ironShadowMarks();
	ASSERT_EQ(marks.size(), 1u);
	EXPECT_EQ(marks.front().spellCasterOwner, attackerSideHero->getOwner());
	EXPECT_EQ(marks.front().bonusOwner, PlayerColor::CANNOT_DETERMINE);
	const auto native = battle()->calculateDmgRange(physical);
	EXPECT_GT(native.damage.min, baseline.damage.min);
	EXPECT_GT(native.damage.max, baseline.damage.max);
	SetStackEffect outgoing;
	outgoing.battleID = BattleID(0);
	outgoing.toAdd.emplace_back(enemy->unitId(), marks);
	for(const auto version : {ESerializationVersion::NEW_HORIZONS_NECROPOLIS_SPECIALTIES,
		ESerializationVersion::CURRENT})
	{
		CMemorySerializer wire;
		wire.oser.version = wire.iser.version = version;
		ASSERT_NO_THROW(wire.oser & outgoing);
		SetStackEffect incoming;
		ASSERT_NO_THROW(wire.iser & incoming);
		ASSERT_EQ(incoming.toAdd.size(), 1u);
		ASSERT_EQ(incoming.toAdd.front().second.size(), 1u);
		const auto & decoded = incoming.toAdd.front().second.front();
		EXPECT_EQ(decoded.spellCasterOwner, attackerSideHero->getOwner());
		EXPECT_EQ(decoded.turnsRemain, 1);
		ASSERT_NO_FATAL_FAILURE(replaceIronShadow(decoded));
		EXPECT_DOUBLE_EQ(newHorizonsIronAndShadow::attackDamageMultiplier(*battle(), physical), 1.19);
		const auto remote = battle()->calculateDmgRange(physical);
		EXPECT_EQ(remote.damage.min, native.damage.min);
		EXPECT_EQ(remote.damage.max, native.damage.max);
	}
	environment = std::make_shared<heroQueueTest::QueueEnvironment>(gameState());
	live = std::make_shared<CPlayerBattleCallback>(battle(), PlayerColor(0));
	parent = std::make_shared<HypotheticBattle>(environment.get(), live);
	const BattleAttackInfo projected(parent->battleGetUnitByID(eye->unitId()),
		parent->battleGetUnitByID(enemy->unitId()), 0, true);
	EXPECT_DOUBLE_EQ(newHorizonsIronAndShadow::attackDamageMultiplier(*parent, projected), 1.19);
	const auto projection = parent->calculateDmgRange(projected);
	EXPECT_EQ(projection.damage.min, native.damage.min);
	EXPECT_EQ(projection.damage.max, native.damage.max);
	auto magical = physical;
	magical.physicalDamage = false;
	EXPECT_DOUBLE_EQ(newHorizonsIronAndShadow::attackDamageMultiplier(*battle(), magical), 1.0);
	auto otherOwner = marks.front();
	otherOwner.spellCasterOwner = defenderSideHero->getOwner();
	ASSERT_NO_FATAL_FAILURE(replaceIronShadow(otherOwner));
	EXPECT_DOUBLE_EQ(newHorizonsIronAndShadow::attackDamageMultiplier(*battle(), physical), 1.0);
	// A historical wire record with no surviving owner must not acquire one from installed rules.
	otherOwner.spellCasterOwner = PlayerColor::CANNOT_DETERMINE;
	otherOwner.bonusOwner = attackerSideHero->getOwner(); // The preceding producer's transient field.
	CMemorySerializer historical;
	historical.oser & otherOwner;
	Bonus unknownOwner;
	historical.iser & unknownOwner;
	EXPECT_EQ(unknownOwner.bonusOwner, PlayerColor::CANNOT_DETERMINE);
	EXPECT_EQ(unknownOwner.spellCasterOwner, PlayerColor::CANNOT_DETERMINE);
	ASSERT_NO_FATAL_FAILURE(replaceIronShadow(unknownOwner));
	EXPECT_DOUBLE_EQ(newHorizonsIronAndShadow::attackDamageMultiplier(*battle(), physical), 1.0);
}

TEST_F(DungeonSpellSpecialtiesTest, IronShadowSurvivesDescriptorReattachmentAndExpiresOnRoundBoundary)
{
	ASSERT_NO_FATAL_FAILURE(arena("core:darkstorn", 10));
	ASSERT_NO_FATAL_FAILURE(book(attackerSideHero, SpellID::CURSE, "new-horizons:shadowMagic"));
	ASSERT_TRUE(submit(spellAt(BattleSide::ATTACKER, SpellID::CURSE, enemy)));
	const auto native = battle()->calculateDmgRange(BattleAttackInfo(active, enemy, 0, false));
	// World saves do not resume a battle. Reconstruct the remote battle through
	// the maintained descriptor codec and real BattleStart reattachment instead.
	auto replica = std::make_shared<CGameState>();
	replica->preInit(LIBRARY);
	replica->loadFromMemory(gameState()->saveToMemory());
	const auto restoredId = replica->nextBattleID;
	BattleStart outgoing;
	outgoing.battleID = restoredId;
	outgoing.info = battleStartFixture::snapshot(*battle(), replica.get());
	CMemorySerializer wire;
	wire.oser & outgoing;
	wire.iser.cb = replica.get();
	BattleStart incoming;
	wire.iser & incoming;
	RecordingGameServer remoteServer;
	remoteServer.gameState = replica;
	auto handler = std::make_shared<CGameHandler>(remoteServer, replica);
	handler->sendAndApply(incoming);
	const auto * restored = replica->getBattle(restoredId);
	ASSERT_TRUE(restored);
	EXPECT_EQ(restored->getBattleID(), restoredId);
	EXPECT_EQ(replica->nextBattleID, BattleID(restoredId.getNum() + 1));
	const auto * restoredActor = restored->battleGetUnitByID(active->unitId());
	const auto * restoredTarget = restored->battleGetUnitByID(enemy->unitId());
	ASSERT_TRUE(restoredActor && restoredTarget);
	const BattleAttackInfo attack(restoredActor, restoredTarget, 0, false);
	EXPECT_DOUBLE_EQ(newHorizonsIronAndShadow::attackDamageMultiplier(*restored, attack), 1.19);
	const auto remote = restored->calculateDmgRange(attack);
	EXPECT_EQ(remote.damage.min, native.damage.min);
	EXPECT_EQ(remote.damage.max, native.damage.max);
	BattleNextRound next;
	next.battleID = restoredId;
	handler->sendAndApply(next);
	EXPECT_DOUBLE_EQ(newHorizonsIronAndShadow::attackDamageMultiplier(*restored, attack), 1.0);
	EXPECT_DOUBLE_EQ(newHorizonsIronAndShadow::attackDamageMultiplier(*battle(),
		BattleAttackInfo(active, enemy, 0, false)), 1.19);
}

TEST_F(DungeonSpellSpecialtiesTest, JedditeFourTargetCastPublishesEveryLinkAndEchoesFromTheFourthVictim)
{
	ASSERT_NO_FATAL_FAILURE(prepareSoulChain("core:jeddite", 5));
	ASSERT_EQ(newHorizonsSoulChain::maximumTargets(*battle(), BattleSide::ATTACKER), 4);
	const auto mana = attackerSideHero->getManaAvailable();
	const auto actions = server.startedActions.size();
	const auto casts = server.casts.size();
	EXPECT_FALSE(submit(chainAction(5)));
	auto duplicate = chainAction(4);
	duplicate.target.back() = duplicate.target.front();
	EXPECT_FALSE(submit(duplicate));
	auto friendly = chainAction(3);
	friendly.aimToUnit(active);
	EXPECT_FALSE(submit(friendly));
	EXPECT_EQ(attackerSideHero->getManaAvailable(), mana);
	EXPECT_EQ(server.startedActions.size(), actions);
	EXPECT_EQ(server.casts.size(), casts);
	const auto action = chainAction(4);
	spells::BattleCast probe(battle(), attackerSideHero, spells::Mode::HERO, action.spell.toSpell());
	const auto mechanics = action.spell.toSpell()->battleMechanics(&probe);
	ASSERT_TRUE(mechanics->canBeCastAt(action.getTarget(battle())));
	const auto cost = battle()->battleGetSpellCost(action.spell.toSpell(), attackerSideHero);
	ASSERT_TRUE(submit(action));
	EXPECT_EQ(attackerSideHero->getManaAvailable(), mana - cost);
	EXPECT_EQ(server.casts.size(), casts + 1);
	EXPECT_FALSE(newHorizonsSoulChain::linkFor(chainTargets[0]));
	for(size_t index = 1; index < 4; ++index)
	{
		const auto link = newHorizonsSoulChain::linkFor(chainTargets[index]);
		ASSERT_TRUE(link) << "selected secondary " << index;
		EXPECT_EQ(link->primaryUnitId, chainTargets[0]->unitId());
		EXPECT_EQ(link->casterSide, BattleSide::ATTACKER);
	}
	EXPECT_FALSE(newHorizonsSoulChain::linkFor(chainTargets[4]));
	ASSERT_NO_FATAL_FAILURE(expectSoulChainPreviewMatchesLink(action));
	const auto link = newHorizonsSoulChain::linkFor(chainTargets[3]);
	ASSERT_TRUE(link);
	const auto primaryHealth = chainTargets[0]->getAvailableHealth();
	const int64_t damage = 200;
	const auto echo = newHorizonsSoulChain::adjustedEchoDamage(*battle(), link->casterSide,
		chainTargets[0], damage, link->echoBasisPoints, &link->mdrPenetration, link->damageMultiplierPercent);
	ASSERT_GT(echo, 0);
	BattleStackAttacked hit;
	hit.attackerID = active->unitId();
	hit.stackAttacked = chainTargets[3]->unitId();
	hit.damageAmount = damage;
	CStack::prepareAttacked(hit, gameHandler->getRandomGenerator(), chainTargets[3]->acquireState(), battle::DamageKind::UNCLASSIFIED);
	StacksInjured injury;
	injury.battleID = BattleID(0);
	injury.stacks.push_back(hit);
	const auto injuries = server.injuries.size();
	gameHandler->sendAndApply(injury);
	EXPECT_EQ(primaryHealth - chainTargets[0]->getAvailableHealth(), echo);
	ASSERT_EQ(server.injuries.size(), injuries + 2);
	EXPECT_TRUE(newHorizonsSoulChain::isEchoHit(server.injuries.back().stacks.front()));
}

TEST_F(DungeonSpellSpecialtiesTest, OrdinaryCasterStillRejectsFourTargetsBeforePaymentAndLinksThree)
{
	ASSERT_NO_FATAL_FAILURE(prepareSoulChain("core:geon", 20));
	ASSERT_EQ(newHorizonsSoulChain::maximumTargets(*battle(), BattleSide::ATTACKER), 3);
	const auto mana = attackerSideHero->getManaAvailable();
	const auto actions = server.startedActions.size();
	EXPECT_FALSE(submit(chainAction(4)));
	EXPECT_EQ(attackerSideHero->getManaAvailable(), mana);
	EXPECT_EQ(server.startedActions.size(), actions);
	const auto action = chainAction(3);
	const auto cost = battle()->battleGetSpellCost(action.spell.toSpell(), attackerSideHero);
	ASSERT_TRUE(submit(action));
	EXPECT_EQ(attackerSideHero->getManaAvailable(), mana - cost);
	EXPECT_FALSE(newHorizonsSoulChain::linkFor(chainTargets[0]));
	EXPECT_TRUE(newHorizonsSoulChain::linkFor(chainTargets[1]));
	EXPECT_TRUE(newHorizonsSoulChain::linkFor(chainTargets[2]));
	EXPECT_FALSE(newHorizonsSoulChain::linkFor(chainTargets[3]));
	ASSERT_NO_FATAL_FAILURE(expectSoulChainPreviewMatchesLink(action));
}

TEST_F(DungeonSpellSpecialtiesTest, HistoricalJedditeWithoutCapturedSoulBinderKeepsThreeTargetLimit)
{
	stripped = {"soulBinder"};
	ASSERT_NO_FATAL_FAILURE(prepareSoulChain("core:jeddite", 20));
	ASSERT_EQ(newHorizonsSoulChain::maximumTargets(*battle(), BattleSide::ATTACKER), 3);
	const auto mana = attackerSideHero->getManaAvailable();
	EXPECT_FALSE(submit(chainAction(4)));
	EXPECT_EQ(attackerSideHero->getManaAvailable(), mana);
	const auto action = chainAction(3);
	ASSERT_TRUE(submit(action));
	ASSERT_NO_FATAL_FAILURE(expectSoulChainPreviewMatchesLink(action));
	EXPECT_TRUE(newHorizonsSoulChain::linkFor(chainTargets[2]));
	EXPECT_FALSE(newHorizonsSoulChain::linkFor(chainTargets[3]));
}

TEST_F(DungeonSpellSpecialtiesTest, MindtapKnownEnemySpellUsesAcceptedCostAndDoesNotRefundCaster)
{
	ASSERT_NO_FATAL_FAILURE(expectAcceptedEnemyMindtap(true, true));
}
TEST_F(DungeonSpellSpecialtiesTest, MindtapUnknownEnemySpellGivesNothingAndCasterStillPaysItsCost)
{
	ASSERT_NO_FATAL_FAILURE(expectAcceptedEnemyMindtap(false, true));
}
TEST_F(DungeonSpellSpecialtiesTest, HistoricalGeonWithoutCapturedMindtapGainsNothingFromKnownEnemyCast)
{
	stripped = {"mindtap"};
	ASSERT_NO_FATAL_FAILURE(expectAcceptedEnemyMindtap(true, false));
}
