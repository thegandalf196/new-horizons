/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#if ENABLE_BATTLE_AI
#include "../server/battles/CastleSpecialtyFixture.h"
#include "../../AI/BattleAI/AttackPossibility.h"
#include "../../lib/battle/BattleAttackInfo.h"
#include "../../lib/callback/GameRandomizer.h"
#include "../../lib/battle/NewHorizonsCoordinatedMarks.h"
#include "../../lib/battle/NewHorizonsDungeonCreatureSpecialties.h"
#include "../../lib/bonuses/BonusList.h"
#include "../../AI/BattleAI/SpellTargetsEvaluator.h"
#include "../../lib/battle/NewHorizonsSoulChain.h"
#include "../../lib/spells/CSpell.h"
#include "../../lib/spells/ISpellMechanics.h"

namespace
{
class DungeonSpecialtyAITest : public CastleSpecialtyTest {};
}
TEST_F(DungeonSpecialtyAITest, JedditeUsesSharedExtraVictimLimitWithBoundedOrderedCandidates)
{
	ASSERT_NO_FATAL_FAILURE(specialist("core:jeddite", 5, false));
	const SpellID spell(SpellID::decode("new-horizons:soulChain"));
	ASSERT_NO_FATAL_FAILURE(book(attackerSideHero, spell, "new-horizons:shadowMagic"));
	ASSERT_NO_FATAL_FAILURE(emptyField());
	active = place(BattleSide::ATTACKER, "core:grandElf", BattleHex(3, 5), 40, 1000);
	std::vector<CStack *> enemies;
	for(int index = 0; index < 4; ++index)
		enemies.push_back(place(BattleSide::DEFENDER, "core:ogre", BattleHex(12, 3 + index * 2), 20, 100));
	ASSERT_NO_FATAL_FAILURE(beginCombat());
	ASSERT_NO_FATAL_FAILURE(activate(active));
	spells::BattleCast probe(battle(), attackerSideHero, spells::Mode::HERO, spell.toSpell());
	const auto mechanics = spell.toSpell()->battleMechanics(&probe);
	const auto targets = SpellTargetEvaluator::getViableTargets(mechanics.get());
	ASSERT_EQ(newHorizonsSoulChain::maximumTargets(*battle(), BattleSide::ATTACKER), 4);
	EXPECT_LE(targets.size(), enemies.size() * 4);
	float shorter = 0, extended = 0;
	spells::Target best;
	for(const auto & target : targets)
	{
		ASSERT_LE(target.size(), 4u);
		EXPECT_TRUE(mechanics->canBeCastAt(target));
		const auto value = SpellTargetEvaluator::soulChainDelayedDamageValue(mechanics.get(), target);
		if(target.size() < 4) shorter = std::max(shorter, value);
		else if(value > extended) { extended = value; best = target; }
	}
	ASSERT_EQ(best.size(), 4u);
	EXPECT_GT(extended, shorter);
	BattleAction action;
	action.actionType = EActionType::HERO_SPELL;
	action.side = BattleSide::ATTACKER;
	action.spell = spell;
	for(const auto & destination : best) action.aimToUnit(destination.unitValue);
	ASSERT_TRUE(submit(action));
	for(size_t index = 1; index < best.size(); ++index)
	{
		const auto link = newHorizonsSoulChain::linkFor(best[index].unitValue);
		ASSERT_TRUE(link);
		EXPECT_EQ(link->primaryUnitId, best.front().unitValue->unitId());
	}
}

TEST_F(DungeonSpecialtyAITest, FeatheredFeintForecastDeniesResponseAndKeepsRemainingChargesOnItsBranch)
{
	ASSERT_NO_FATAL_FAILURE(specialist("core:lorelei", 10, false));
	ASSERT_NO_FATAL_FAILURE(emptyField());
	auto * harpy = place(BattleSide::ATTACKER, "core:harpyHag", BattleHex(4, 5), 10, 300);
	active = place(BattleSide::ATTACKER, "core:swordsman", BattleHex(7, 5), 30, 1000);
	enemy = place(BattleSide::DEFENDER, "core:ogre", BattleHex(8, 5), 100, 100);
	ASSERT_TRUE(harpy && active && enemy);
	ASSERT_NO_FATAL_FAILURE(beginCombat());
	ASSERT_NO_FATAL_FAILURE(activate(active));
	const auto mark = newHorizonsCoordinatedMarks::prepareReturn(*battle(), *harpy, *enemy);
	ASSERT_FALSE(mark.add.empty());
	SetStackEffect effect;
	effect.battleID = BattleID(0);
	effect.toAdd.emplace_back(enemy->unitId(), mark.add);
	gameHandler->sendAndApply(effect);
	environment = std::make_shared<heroQueueTest::QueueEnvironment>(gameState());
	live = std::make_shared<CPlayerBattleCallback>(battle(), PlayerColor(0));
	parent = std::make_shared<HypotheticBattle>(environment.get(), live);
	sibling = std::make_shared<HypotheticBattle>(environment.get(), parent);
	DamageCache damage;
	const auto * actor = parent->battleGetUnitByID(active->unitId());
	const auto * victim = parent->battleGetUnitByID(enemy->unitId());
	const BattleAttackInfo attack(actor, victim, 0, false);
	ASSERT_TRUE(newHorizonsCoordinatedMarks::deniesRetaliation(*parent, attack));
	const auto liveHealth = active->getAvailableHealth();
	const auto preview = AttackPossibility::evaluate(attack, actor->getPosition(), damage, parent);
	ASSERT_NE(preview.effectPreview, nullptr);
	const auto * afterActor = preview.effectPreview->battleGetUnitByID(active->unitId());
	const auto * afterVictim = preview.effectPreview->battleGetUnitByID(enemy->unitId());
	const auto marks = newHorizonsCoordinatedMarks::consumed(*preview.effectPreview,
		BattleAttackInfo(afterActor, afterVictim, 0, false));
	ASSERT_EQ(marks.size(), 1u);
	EXPECT_EQ(marks.front().val, 1);
	EXPECT_EQ(preview.attackerState->getAvailableHealth(), liveHealth);
	EXPECT_FALSE(std::ranges::any_of(preview.fortuneStrikes,
		[](const auto & strike) { return strike.retaliation; }));
	EXPECT_EQ(active->getAvailableHealth(), liveHealth);
	EXPECT_TRUE(newHorizonsCoordinatedMarks::deniesRetaliation(*sibling,
		BattleAttackInfo(sibling->battleGetUnitByID(active->unitId()), sibling->battleGetUnitByID(enemy->unitId()), 0, false)));
	ASSERT_TRUE(submit(BattleAction::makeMeleeAttack(active, enemy, active->getPosition())));
	EXPECT_EQ(active->getAvailableHealth(), liveHealth);
}
TEST_F(DungeonSpecialtyAITest, MutatedBroodForecastUsesLegalNonshootingReachWithoutOrdinaryRetaliation)
{
	ASSERT_NO_FATAL_FAILURE(specialist("core:ajit", 10, false));
	attackerSideHero->initHero(*gameHandler->randomizer);
	ASSERT_EQ(attackerSideHero->level, 10);
	ASSERT_NO_FATAL_FAILURE(emptyField());
	active = place(BattleSide::ATTACKER, "core:beholder", BattleHex(5, 5), 30, 1000);
	enemy = place(BattleSide::DEFENDER, "core:ogre", BattleHex(8, 5), 100, 100);
	ASSERT_TRUE(active && enemy);
	ASSERT_NO_FATAL_FAILURE(beginCombat());
	ASSERT_NO_FATAL_FAILURE(activate(active));
	ASSERT_FALSE(active->isShooter());
	ASSERT_EQ(active->shots.total(), 0);
	ASSERT_FALSE(battle()->battleCanShoot(active, enemy->getPosition()));
	ASSERT_TRUE(active->hasBonusOfType(BonusType::FLYING));
	ASSERT_EQ(active->valOfBonuses(BonusType::LONG_REACH), 2);
	environment = std::make_shared<heroQueueTest::QueueEnvironment>(gameState());
	live = std::make_shared<CPlayerBattleCallback>(battle(), PlayerColor(0));
	parent = std::make_shared<HypotheticBattle>(environment.get(), live);
	const auto * actor = parent->battleGetUnitByID(active->unitId());
	const auto * victim = parent->battleGetUnitByID(enemy->unitId());
	const auto health = active->getAvailableHealth();
	DamageCache cache;
	const auto preview = AttackPossibility::evaluate(BattleAttackInfo(actor, victim, 0, false), actor->getPosition(), cache, parent);
	EXPECT_FALSE(preview.attack.shooting);
	ASSERT_FALSE(preview.fortuneStrikes.empty());
	EXPECT_FALSE(std::ranges::any_of(preview.fortuneStrikes,
		[](const auto & strike) { return strike.retaliation; }));
	EXPECT_TRUE(preview.fortuneStrikes.front().paralyzingGazeAdmitted);
	EXPECT_EQ(active->getAvailableHealth(), health);
	ASSERT_TRUE(submit(BattleAction::makeMeleeAttack(active, enemy, active->getPosition())));
	EXPECT_EQ(active->getAvailableHealth(), health);
}

TEST_F(DungeonSpecialtyAITest, MutatedBroodAmmoQueryTracksRemovedAndRestoredChildMarkers)
{
	ASSERT_NO_FATAL_FAILURE(specialist("core:ajit", 10, false));
	attackerSideHero->initHero(*gameHandler->randomizer);
	ASSERT_NO_FATAL_FAILURE(emptyField());
	active = place(BattleSide::ATTACKER, "core:beholder", BattleHex(5, 5), 30, 1000);
	enemy = place(BattleSide::DEFENDER, "core:ogre", BattleHex(8, 5), 100, 100);
	ASSERT_TRUE(active && enemy);
	ASSERT_NO_FATAL_FAILURE(beginCombat());
	environment = std::make_shared<heroQueueTest::QueueEnvironment>(gameState());
	live = std::make_shared<CPlayerBattleCallback>(battle(), PlayerColor(0));
	parent = std::make_shared<HypotheticBattle>(environment.get(), live);
	sibling = std::make_shared<HypotheticBattle>(environment.get(), parent);
	child = std::make_shared<HypotheticBattle>(environment.get(), parent);
	auto eye = child->getForUpdate(active->unitId());
	const auto markers = eye->getBonusesOfType(BonusType::CANNOT_SHOOT);
	std::vector<Bonus> saved;
	for(const auto & bonus : *markers) saved.push_back(*bonus);
	ASSERT_FALSE(saved.empty());
	EXPECT_TRUE(newHorizonsDungeonCreatures::mutatedBrood(*eye));
	EXPECT_EQ(eye->shots.total(), 0);
	eye->removeUnitBonus(saved);
	// An inherited raw marker keeps presence uncertain after its effective removal.
	EXPECT_TRUE(eye->mayHaveBonusType(BonusType::CANNOT_SHOOT));
	EXPECT_FALSE(newHorizonsDungeonCreatures::mutatedBrood(*eye));
	EXPECT_GT(eye->shots.total(), 0);
	auto restored = std::make_shared<HypotheticBattle>(environment.get(), child);
	auto restoredEye = restored->getForUpdate(active->unitId());
	restoredEye->addUnitBonus(saved);
	EXPECT_TRUE(newHorizonsDungeonCreatures::mutatedBrood(*restoredEye));
	EXPECT_EQ(restoredEye->shots.total(), 0);
	EXPECT_EQ(sibling->battleGetUnitByID(active->unitId())->acquireState()->shots.total(), 0);
	EXPECT_EQ(active->shots.total(), 0);
	EXPECT_FALSE(newHorizonsDungeonCreatures::mutatedBrood(*parent->battleGetUnitByID(enemy->unitId())));
}

#endif
