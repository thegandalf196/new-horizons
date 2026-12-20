/*
 * NewHorizonsRangeAndFocusMagicTest.cpp, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later; see license.txt file
 */
#include "StdInc.h"
#include "HeroCommandFixture.h"
#include "../../../lib/CStack.h"
#include "../../../lib/battle/BattleAction.h"
#include "../../../lib/battle/NewHorizonsDungeonCreatureSpecialties.h"
#include "../../../lib/battle/NewHorizonsFocusMagic.h"
#include "../../../lib/battle/engagement/Engagement.h"
#include "../../../lib/battle/resistance/ResistanceCollect.h"
#include "../../../lib/bonuses/Bonus.h"
#include "../../../lib/mapObjects/CGHeroInstance.h"
#include "../../../lib/networkPacks/PacksForClientBattle.h"
#include "../../../lib/spells/CSpell.h"
#include "../../../server/CGameHandler.h"
#include "../../../server/battles/BattleProcessor.h"

class NewHorizonsRangeAndFocusMagicTest : public HeroCommandFixture
{
protected:
	void activate(const battle::Unit * stack)
	{
		BattleSetActiveStack active;
		active.battleID = BattleID(0);
		active.stack = stack->unitId();
		gameHandler->sendAndApply(active);
	}

	void place(const battle::Unit * stack, BattleHex hex)
	{
		BattleStackMoved move;
		move.battleID = BattleID(0);
		move.stack = stack->unitId();
		move.tilesToMove = {hex};
		move.teleporting = true;
		gameHandler->sendAndApply(move);
	}
};

TEST_F(NewHorizonsRangeAndFocusMagicTest, HardRangeLimitAndHalfRangeBoundaryApplyToOrdinaryAndMagicShooters)
{
	startGame();
	attackerSideHero->clearSlots();
	defenderSideHero->clearSlots();
	// Archer: Range 7 -> ceil(7/2) = 4 full damage, 5..7 half damage, >= 8 out of range.
	ASSERT_TRUE(attackerSideHero->setCreature(SlotID(0), creatureByName("core:archer"), 20));
	// Monk: Magic Shot, Range 8 -> ceil(8/2) = 4 full damage, 5..8 half damage, >= 9 out of range.
	ASSERT_TRUE(attackerSideHero->setCreature(SlotID(1), creatureByName("core:monk"), 20));
	ASSERT_TRUE(defenderSideHero->setCreature(SlotID(0), creatureByName("core:pikeman"), 200));
	startBattle();
	beginCombat();

	const auto find = [this](BattleSide side, const char * key) -> const CStack *
	{
		const auto cid = creatureByName(key);
		for(const auto * u : battle()->battleGetUnitsIf([](const battle::Unit * x) { return x && x->alive(); }))
			if(u->unitSide() == side && u->creatureId() == cid)
				return battle()->battleGetStackByID(u->unitId());
		return nullptr;
	};

	const auto * archer = find(BattleSide::ATTACKER, "core:archer");
	const auto * monk = find(BattleSide::ATTACKER, "core:monk");
	const auto * target = find(BattleSide::DEFENDER, "core:pikeman");
	ASSERT_NE(archer, nullptr);
	ASSERT_NE(monk, nullptr);
	ASSERT_NE(target, nullptr);

	EXPECT_EQ(archer->getShootingRangeDistance(), 7);
	EXPECT_EQ(archer->getRangedFullDamageDistance(), 4);
	EXPECT_EQ(monk->getShootingRangeDistance(), 8);
	EXPECT_EQ(monk->getRangedFullDamageDistance(), 4);

	place(archer, BattleHex(2, 5));
	place(monk, BattleHex(2, 7));

	// Distance 4: within ceil(7/2) = 4 -> shootable, NO distance penalty.
	place(target, BattleHex(6, 5));
	EXPECT_TRUE(battle()->battleCanShoot(archer, target->getPosition()));
	EXPECT_FALSE(battle()->battleHasDistancePenalty(archer, archer->getPosition(), target->getPosition()));

	// Distance 5: beyond ceil(7/2) = 4, within Range 7 -> shootable, WITH distance penalty.
	place(target, BattleHex(7, 5));
	EXPECT_TRUE(battle()->battleCanShoot(archer, target->getPosition()));
	EXPECT_TRUE(battle()->battleHasDistancePenalty(archer, archer->getPosition(), target->getPosition()));

	// Distance 8: beyond Range 7 -> CANNOT shoot!
	place(target, BattleHex(10, 5));
	EXPECT_FALSE(battle()->battleCanShoot(archer, target->getPosition()));

	// Monk (Magic Shot, Range 8): distance 4 full, distance 5 half, distance 9 out of range.
	place(target, BattleHex(6, 7));
	EXPECT_TRUE(battle()->battleCanShoot(monk, target->getPosition()));
	EXPECT_FALSE(battle()->battleHasDistancePenalty(monk, monk->getPosition(), target->getPosition()));
	place(target, BattleHex(7, 7));
	EXPECT_TRUE(battle()->battleCanShoot(monk, target->getPosition()));
	EXPECT_TRUE(battle()->battleHasDistancePenalty(monk, monk->getPosition(), target->getPosition()));
	place(target, BattleHex(11, 7));
	EXPECT_FALSE(battle()->battleCanShoot(monk, target->getPosition()));
}

TEST_F(NewHorizonsRangeAndFocusMagicTest, MarksmanDoubleShotOnlyWhenStationary)
{
	startGame();
	attackerSideHero->clearSlots();
	defenderSideHero->clearSlots();
	ASSERT_TRUE(attackerSideHero->setCreature(SlotID(0), creatureByName("core:marksman"), 20));
	ASSERT_TRUE(defenderSideHero->setCreature(SlotID(0), creatureByName("core:pikeman"), 200));
	startBattle();
	beginCombat();

	const auto * marksman = battle()->battleGetStackByID(
		battle()->battleGetUnitsIf([](const battle::Unit * u) { return u && u->unitSide() == BattleSide::ATTACKER; }).front()->unitId());
	const auto * target = battle()->battleGetStackByID(
		battle()->battleGetUnitsIf([](const battle::Unit * u) { return u && u->unitSide() == BattleSide::DEFENDER; }).front()->unitId());
	ASSERT_NE(marksman, nullptr);
	ASSERT_NE(target, nullptr);

	place(marksman, BattleHex(2, 5));
	place(target, BattleHex(6, 5));

	// Stationary: 2 shots.
	EXPECT_EQ(battle::engagement::blowCount(*battle(), *marksman, BattleSide::ATTACKER, true), 2);

	// Move 1 hex -> turn stays open -> blowCount drops to 1 shot!
	activate(marksman);
	ASSERT_TRUE(gameHandler->battles->makePlayerBattleAction(BattleID(0), PlayerColor(0),
		BattleAction::makeMove(marksman, BattleHex(3, 5))));
	ASSERT_TRUE(marksman->hasMovedThisActivation());
	EXPECT_EQ(battle::engagement::blowCount(*battle(), *marksman, BattleSide::ATTACKER, true), 1);

	const int ammoBefore = marksman->shots.available();
	ASSERT_TRUE(gameHandler->battles->makePlayerBattleAction(BattleID(0), PlayerColor(0),
		BattleAction::makeShotAttack(marksman, target)));
	// Only 1 shot was fired (ammo decremented by 1, not 2).
	EXPECT_EQ(marksman->shots.available(), ammoBefore - 1);
}

TEST_F(NewHorizonsRangeAndFocusMagicTest, WispsPriestessAndAjitBeholdersMatchBeta26Specs)
{
	startGame();
	const auto ajit = HeroTypeID(HeroTypeID::decode("core:ajit"));
	ASSERT_TRUE(ajit.hasValue());
	attackerSideHero->setHeroType(ajit);
	for(const auto & bonus : newHorizonsDungeonCreatures::mutatedBroodBonuses(*attackerSideHero))
		attackerSideHero->addNewBonus(bonus);
	attackerSideHero->clearSlots();
	defenderSideHero->clearSlots();
	ASSERT_TRUE(attackerSideHero->setCreature(SlotID(0), creatureByName("core:beholder"), 10));
	ASSERT_TRUE(attackerSideHero->setCreature(SlotID(1), creatureByName("new-horizons:wisp"), 10));
	ASSERT_TRUE(attackerSideHero->setCreature(SlotID(2), creatureByName("core:pegasus"), 10));
	ASSERT_TRUE(attackerSideHero->setCreature(SlotID(3), creatureByName("core:silverPegasus"), 10));
	ASSERT_TRUE(defenderSideHero->setCreature(SlotID(0), creatureByName("core:pikeman"), 100));
	startBattle();
	beginCombat();

	const auto find = [this](const char * key) -> const CStack *
	{
		const auto cid = creatureByName(key);
		for(const auto * u : battle()->battleGetUnitsIf([](const battle::Unit * x) { return x && x->alive(); }))
			if(u->creatureId() == cid)
				return battle()->battleGetStackByID(u->unitId());
		return nullptr;
	};

	const auto * beholder = find("core:beholder");
	const auto * wisp = find("new-horizons:wisp");
	const auto * priestess = find("core:pegasus");
	const auto * archpriestess = find("core:silverPegasus");
	ASSERT_NE(beholder, nullptr);
	ASSERT_NE(wisp, nullptr);
	ASSERT_NE(priestess, nullptr);
	ASSERT_NE(archpriestess, nullptr);

	// Ajit's Beholders: keep shot + ammo at Range 2, gain Flying.
	EXPECT_TRUE(beholder->isShooter());
	EXPECT_TRUE(beholder->hasBonusOfType(BonusType::FLYING));
	EXPECT_EQ(beholder->getShootingRangeDistance(), 2);

	// Wisp: Range 6 shooter with 12 shots.
	EXPECT_TRUE(wisp->isShooter());
	EXPECT_EQ(wisp->getShootingRangeDistance(), 6);
	EXPECT_EQ(wisp->shots.total(), 12);

	// Priestess / Archpriestess: renamed, Range 3, Magic Shot, flying, strong melee Attack.
	EXPECT_EQ(priestess->unitType()->getNameSingularTranslated(), "Priestess");
	EXPECT_EQ(archpriestess->unitType()->getNameSingularTranslated(), "Archpriestess");
	EXPECT_TRUE(priestess->isShooter());
	EXPECT_TRUE(priestess->hasBonusOfType(BonusType::MAGIC_SHOT));
	EXPECT_TRUE(priestess->hasBonusOfType(BonusType::FLYING));
	EXPECT_EQ(priestess->getShootingRangeDistance(), 3);
	EXPECT_EQ(archpriestess->getShootingRangeDistance(), 3);
	EXPECT_GE(priestess->getAttack(false), 9);
	EXPECT_GE(archpriestess->getAttack(false), 10);
	// Their shot sounds like the Monk's and the Zealot's; the rest of their sounds stay.
	const auto sounds = [](const char * key) { return CreatureID(CreatureID::decode(key)).toCreature()->sounds; };
	EXPECT_EQ(priestess->unitType()->sounds.shoot, sounds("core:monk").shoot);
	EXPECT_EQ(archpriestess->unitType()->sounds.shoot, sounds("core:zealot").shoot);
	EXPECT_FALSE(priestess->unitType()->sounds.shoot.empty());
	EXPECT_EQ(priestess->unitType()->sounds.attack, AudioPath::builtin("PEGAATTK.wav"));
	EXPECT_EQ(archpriestess->unitType()->sounds.attack, AudioPath::builtin("APEGATTK.wav"));
}

TEST_F(NewHorizonsRangeAndFocusMagicTest, FocusMagicGrantsMagicShotAndUpgradesExistingMagicShotToSuperior)
{
	startGame();
	giveArtifact(attackerSideHero, ArtifactID::SPELLBOOK, ArtifactPosition::SPELLBOOK);
	const SpellID focusId(SpellID::decode("new-horizons:focusMagic"));
	ASSERT_TRUE(focusId.hasValue());
	attackerSideHero->addSpellToSpellbook(focusId);
	setTestSpellPointTotal(attackerSideHero, 100);
	const auto sorceryId = SecondarySkill::decode("new-horizons:sorceryMagic");
	if(sorceryId >= 0)
		attackerSideHero->setSecSkillLevel(SecondarySkill(sorceryId), 3, ChangeValueMode::ABSOLUTE);

	attackerSideHero->clearSlots();
	defenderSideHero->clearSlots();
	ASSERT_TRUE(attackerSideHero->setCreature(SlotID(0), creatureByName("core:pikeman"), 20));
	ASSERT_TRUE(attackerSideHero->setCreature(SlotID(1), creatureByName("core:monk"), 20));
	ASSERT_TRUE(defenderSideHero->setCreature(SlotID(0), creatureByName("core:pikeman"), 100));
	startBattle();
	beginCombat();

	const auto find = [this](BattleSide side, const char * key) -> const CStack *
	{
		const auto cid = creatureByName(key);
		for(const auto * u : battle()->battleGetUnitsIf([](const battle::Unit * x) { return x && x->alive(); }))
			if(u->unitSide() == side && u->creatureId() == cid)
				return battle()->battleGetStackByID(u->unitId());
		return nullptr;
	};

	const auto * pike = find(BattleSide::ATTACKER, "core:pikeman");
	const auto * monk = find(BattleSide::ATTACKER, "core:monk");
	ASSERT_NE(pike, nullptr);
	ASSERT_NE(monk, nullptr);
	ASSERT_FALSE(pike->isShooter());
	ASSERT_TRUE(monk->hasBonusOfType(BonusType::MAGIC_SHOT));

	// Cast Focus Magic on Pikeman (non-shooter): gains Shooter, Range 6, Magic Shot, ordinary ammo, +Ranged Attack.
	activate(pike);
	BattleAction castPike;
	castPike.actionType = EActionType::HERO_SPELL;
	castPike.side = BattleSide::ATTACKER;
	castPike.spell = focusId;
	castPike.aimToUnit(pike);
	ASSERT_TRUE(gameHandler->battles->makePlayerBattleAction(BattleID(0), PlayerColor(0), castPike));
	EXPECT_TRUE(pike->isShooter());
	EXPECT_TRUE(pike->hasBonusOfType(BonusType::MAGIC_SHOT));
	EXPECT_EQ(pike->getShootingRangeDistance(), 6);
	EXPECT_GE(pike->shots.available(), 3);

	// Advance round, spend 2 shots on Monk, and cast Focus Magic: upgrades to Superior Magic Shot
	// (+15% Magic Penetration) and adds +3 ammo without refilling already-spent shots.
	advanceRound();
	const int32_t monkShotsBeforeSpend = monk->shots.available();
	{
		auto state = monk->acquireState();
		state->shots.use(2);
		BattleUnitsChanged pack;
		pack.battleID = BattleID(0);
		UnitChanges ch(monk->unitId(), UnitChanges::EOperation::UPDATE);
		ch.data = state->save();
		pack.changedStacks.push_back(std::move(ch));
		gameHandler->sendAndApply(pack);
	}
	ASSERT_EQ(monk->shots.available(), monkShotsBeforeSpend - 2);
	activate(monk);
	BattleAction castMonk;
	castMonk.actionType = EActionType::HERO_SPELL;
	castMonk.side = BattleSide::ATTACKER;
	castMonk.spell = focusId;
	castMonk.aimToUnit(monk);
	ASSERT_TRUE(gameHandler->battles->makePlayerBattleAction(BattleID(0), PlayerColor(0), castMonk));
	const int32_t expectedAddedAmmo = newHorizonsFocusMagic::ammoForRank(
		attackerSideHero->getSpellSchoolLevel(focusId.toSpell()));
	EXPECT_EQ(monk->shots.available(), monkShotsBeforeSpend - 2 + expectedAddedAmmo);
	EXPECT_TRUE(newHorizonsFocusMagic::active(*monk));
	const auto pen = resistance::collectPenetration(monk, resistance::Kind::MAGIC,
		resistance::Rules::fromCapturedRules(battle()->getMagicRules()));
	EXPECT_GE(pen.appliedBasisPoints, 1500);
}
