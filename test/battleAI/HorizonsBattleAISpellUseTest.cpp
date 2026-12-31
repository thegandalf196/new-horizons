/* Part of New Horizons. GPL-2.0-or-later; see license.txt. */
#include "../StdInc.h"
#include "../server/battles/HeroCommandFixture.h"
#include "../server/battles/HiddenObstacleTestUtils.h"
#include "../PerkStateFixture.h"
#include "../hero/NewHorizonsHeroRulesFixture.h"
#include "../../AI/HorizonsBattleAI/RoundOutlook.h"
#include "../../AI/HorizonsBattleAI/SpellAims.h"
#include "../../AI/HorizonsBattleAI/CastFollowUps.h"
#include "../../lib/CPlayerState.h"
#include "../../lib/CStack.h"
#include "../../lib/battle/CObstacleInstance.h"
#include "../../lib/battle/CPlayerBattleCallback.h"
#include "../../lib/battle/BattleInfo.h"
#include "../../lib/bonuses/BonusParameters.h"
#include "../../lib/callback/AIFactory.h"
#include "../../lib/callback/CBattleCallback.h"
#include "../../lib/callback/CBattleGameInterface.h"
#include "../../lib/mapObjects/CGTownInstance.h"
#include "../../lib/mapObjects/army/CStackBasicDescriptor.h"
#include "../../lib/spells/CSpell.h"
#include "../../lib/spells/ISpellMechanics.h"
#include "../../lib/spells/NewHorizonsMagic.h"

namespace
{
class SpellCapture final : public CBattleCallback
{
public:
	SpellCapture() : CBattleCallback(PlayerColor(0), nullptr) {}
	std::optional<BattleAction> sent;
	void battleMakeUnitAction(const BattleID &, const BattleAction & action) override { sent = action; }
	void battleMakeSpellAction(const BattleID &, const BattleAction & action) override { sent = action; }
};
}

/// Two lines about to meet, and a hero who knows exactly one spell.
class HorizonsBattleAISpellUse : public HeroCommandFixture
{
protected:
	std::shared_ptr<SpellCapture> callback;
	std::shared_ptr<CBattleGameInterface> controller;
	bool keepHeroRules = false;
	CStack * infantry = nullptr;
	CStack * marksmen = nullptr;
	CStack * hostileInfantry = nullptr;
	CStack * hostileMarksmen = nullptr;

	void mapLoaded(CMap * map) override
	{
		HeroCommandFixture::mapLoaded(map);
		if(!useCommands)
			captureLegacyPerkOfferPolicy(*map);
	}

	SpellID learn(const std::string & key)
	{
		const SpellID spell(SpellID::decode(key));
		EXPECT_TRUE(spell.hasValue()) << key;
		attackerSideHero->addSpellToSpellbook(spell);
		return spell;
	}

	void grantPerk(const std::string & skill, const std::string & perk)
	{
		auto & state = const_cast<newHorizonsHeroes::PerkState &>(attackerSideHero->getPerkState());
		perkStateFixture::editSelected(state, [&](auto & selected)
		{
			std::erase_if(selected, [&](const auto & selection) { return selection.skillId == skill; });
		});
		perkStateFixture::selectWithPrerequisites(state, skill, perk);
		state.validate();
		ASSERT_TRUE(attackerSideHero->hasActivePerk(skill, perk));
	}

	void prepareCaster(bool fortifiedTown = false)
	{
		useCommands = keepHeroRules;
		startGame(fortifiedTown);
		giveArtifact(attackerSideHero, ArtifactID::SPELLBOOK, ArtifactPosition::SPELLBOOK);
		for(const auto * school : {"light", "shadow", "nature", "sorcery", "chaos", "havoc"})
			if(const auto skill = SecondarySkill::decode("new-horizons:" + std::string(school) + "Magic"); skill >= 0)
				attackerSideHero->setSecSkillLevel(SecondarySkill(skill), MasteryLevel::EXPERT, ChangeValueMode::ABSOLUTE);
		attackerSideHero->setPrimarySkill(PrimarySkill::SPELL_POWER, 3, ChangeValueMode::ABSOLUTE);
		setTestSpellPointTotal(attackerSideHero, 300);
	}

	void lineUp()
	{
		prepareCaster();
		startBattle();
		const auto swordsman = creatureByName("core:swordsman");
		infantry = addStack(BattleSide::ATTACKER, swordsman, BattleHex(6, 5), 40);
		marksmen = addStack(BattleSide::ATTACKER, CreatureID::ARCHER, BattleHex(2, 8), 60);
		hostileInfantry = addStack(BattleSide::DEFENDER, swordsman, BattleHex(7, 5), 45);
		hostileMarksmen = addStack(BattleSide::DEFENDER, CreatureID::ARCHER, BattleHex(8, 6), 60);
		beginCombat();
		if(keepHeroRules)
			leaveOnlyASpell();
	}

	/// These scenarios compare spells, so no stance or Order may compete with them.
	void leaveOnlyASpell()
	{
		auto & allowances = battle()->getSide(BattleSide::ATTACKER).heroActionAllowances;
		allowances.grants.clear();
		allowances.grantAllowance(HeroActionAllowanceState::AllowanceKind::SPELL, HeroActionAllowanceState::GrantSource::OTHER, battle()->getRound());
	}

	void decide(const CStack * unit)
	{
		callback = std::make_shared<SpellCapture>();
		callback->onBattleStarted(battle());
		controller = AIFactory::createBattleAI("HorizonsBattleAI");
		ASSERT_TRUE(controller);
		controller->initBattleInterface(nullptr, callback);
		BattleSetActiveStack activation;
		activation.battleID = BattleID(0);
		activation.stack = unit->unitId();
		activation.reason = BattleUnitTurnReason::TURN_QUEUE;
		gameHandler->sendAndApply(activation);
		controller->activeStack(BattleID(0), unit);
	}

	void expectCast(SpellID spell)
	{
		ASSERT_TRUE(callback->sent);
		ASSERT_EQ(callback->sent->actionType, EActionType::HERO_SPELL);
		EXPECT_EQ(callback->sent->spell, spell);
		EXPECT_TRUE(gameHandler->battles->makePlayerBattleAction(BattleID(0), PlayerColor(0), *callback->sent))
			<< callback->sent->toString();
	}

	void enchant(CStack * unit, const std::string & spell, BonusType type, int value)
	{
		unit->addNewBonus(std::make_shared<Bonus>(BonusDuration::N_TURNS, type, BonusSource::SPELL_EFFECT, value,
			BonusSourceID(SpellID(SpellID::decode(spell)))));
	}
};

class HorizonsBattleAISingleSpell : public HorizonsBattleAISpellUse, public ::testing::WithParamInterface<const char *>
{
};

TEST_P(HorizonsBattleAISingleSpell, HeroCastsItAndTheServerAcceptsTheAim)
{
	lineUp();
	const auto spell = learn(GetParam());
	int64_t wound = 25;
	infantry->damage(wound);
	decide(infantry);
	expectCast(spell);
}

INSTANTIATE_TEST_SUITE_P(FormerlyUnusedSpells, HorizonsBattleAISingleSpell, ::testing::Values(
	"new-horizons:confusion", "new-horizons:puppetMaster", "new-horizons:polymorph", "new-horizons:handOfFate",
	"new-horizons:divineRetribution", "new-horizons:theChosen",
	"new-horizons:poison", "new-horizons:hydrasVitality", "new-horizons:verdantPrison", "new-horizons:vengefulVines",
	"new-horizons:regeneration", "new-horizons:naturesWrath",
	"new-horizons:elementalConvergence", "new-horizons:summonTrolls",
	"new-horizons:lifeDrain", "new-horizons:doom", "new-horizons:plague", "new-horizons:hexOfPain", "new-horizons:frailty",
	"new-horizons:soulChain", "new-horizons:soulReaper", "new-horizons:vampirism",
	"new-horizons:summonLivingArmor", "new-horizons:phantomArmy", "new-horizons:forceLance",
	"new-horizons:disintegrate", "new-horizons:masterChainLightning",
	"new-horizons:shieldOfChaos", "new-horizons:stormOfDaggers"),
	[](const ::testing::TestParamInfo<const char *> & info)
	{
		const std::string key = info.param;
		return key.substr(key.find(':') + 1);
	});

TEST_F(HorizonsBattleAISpellUse, PurifyNamesTheMagicItLifts)
{
	lineUp();
	const auto spell = learn("new-horizons:purify");
	enchant(infantry, "new-horizons:doom", BonusType::STACKS_SPEED, -2);
	decide(infantry);
	ASSERT_TRUE(callback->sent);
	EXPECT_FALSE(callback->sent->spellPurifyChoices.empty());
	expectCast(spell);
}

TEST_F(HorizonsBattleAISpellUse, SanctuaryHidesAStackThatHasActed)
{
	lineUp();
	const auto spell = learn("new-horizons:sanctuary");
	infantry->movedThisRound = true;
	decide(marksmen);
	expectCast(spell);
	ASSERT_EQ(callback->sent->target.size(), 1u);
	EXPECT_TRUE(infantry->coversPos(callback->sent->target.front().hexValue));
}

TEST_F(HorizonsBattleAISpellUse, HeroKeepsItsManaWhenTheSpellWinsNothing)
{
	lineUp();
	learn("new-horizons:purify");
	learn("new-horizons:realityWarp");
	decide(infantry);
	ASSERT_TRUE(callback->sent);
	EXPECT_NE(callback->sent->actionType, EActionType::HERO_SPELL);
}

TEST_F(HorizonsBattleAISpellUse, ForcedRecallSendsBackAStackThatHasAdvanced)
{
	lineUp();
	const auto spell = learn("new-horizons:forcedRecall");
	hostileInfantry->initialPosition = BattleHex(15, 5);
	decide(infantry);
	expectCast(spell);
	ASSERT_EQ(callback->sent->target.size(), 1u);
	EXPECT_LE(BattleHex::getDistance(hostileInfantry->getPosition(), BattleHex(15, 5)), 2) << "the nearest free hex to its start";
}

namespace
{
struct MassVariant
{
	const char * name;
	const char * base;
	const char * mass;
	const char * skill;
	const char * perk;
	/// A mass version that is weaker on each stack needs a longer enemy line to pay.
	bool longLine;
};
}

/// A perk opens the mass version of a spell the hero already knows.
class HorizonsBattleAIMassSpell : public HorizonsBattleAISpellUse, public ::testing::WithParamInterface<MassVariant>
{
};

TEST_P(HorizonsBattleAIMassSpell, HeroPrefersTheWholeLineWhenManaAllows)
{
	const auto & variant = GetParam();
	keepHeroRules = true;
	lineUp();
	const auto mass = SpellID(SpellID::decode(variant.mass));
	if(variant.longLine)
		for(const auto place : {BattleHex(8, 4), BattleHex(8, 8)})
			addStack(BattleSide::DEFENDER, creatureByName("core:swordsman"), place, 45);
	learn(variant.base);
	grantPerk(variant.skill, variant.perk);
	int64_t wound = 25;
	infantry->damage(wound);
	wound = 5;
	marksmen->damage(wound);
	decide(infantry);
	expectCast(mass);
}

INSTANTIATE_TEST_SUITE_P(PerkVariants, HorizonsBattleAIMassSpell, ::testing::Values(
	MassVariant{"massBless", "core:bless", "new-horizons:massBless", "new-horizons:lightMagic", "new-horizons:lightMagic.litany", false},
	MassVariant{"massRegeneration", "new-horizons:regeneration", "new-horizons:massRegeneration", "new-horizons:natureMagic", "new-horizons:natureMagic.verdantCommunion", false},
	MassVariant{"massCurse", "core:curse", "new-horizons:massCurse", "new-horizons:shadowMagic", "new-horizons:shadowMagic.grandMalediction", false},
	MassVariant{"massSlow", "core:slow", "new-horizons:massSlow", "new-horizons:sorceryMagic", "new-horizons:sorceryMagic.temporalField", true}),
	[](const ::testing::TestParamInfo<MassVariant> & info) { return std::string(info.param.name); });

TEST_F(HorizonsBattleAISpellUse, WhatAChampionClassGainsFromASpellCounts)
{
	lineUp();
	auto * undead = addStack(BattleSide::ATTACKER, creatureByName("core:skeleton"), BattleHex(2, 3), 50);
	const auto & spell = *learn("core:magicArrow").toSpell();
	const auto gain = [&](BonusType type, int value, double benefit = 0, int most = 0)
	{
		const auto bonus = std::make_shared<Bonus>(BonusDuration::PERMANENT, type, BonusSource::OTHER, value, BonusSourceID());
		bonus->parameters = std::make_shared<BonusParameters>(most);
		attackerSideHero->addNewBonus(bonus);
		battle()->nodeHasChanged();
		EXPECT_TRUE(horizonsCombat::gainsFromCasting(*attackerSideHero));
		const CPlayerBattleCallback view(battle(), PlayerColor(0));
		const horizonsCombat::RoundOutlook outlook(view, *infantry);
		spells::BattleCast cast(&view, attackerSideHero, spells::Mode::HERO, &spell);
		const auto mechanics = spell.battleMechanics(&cast);
		const double result = horizonsCombat::castFollowUps(view, *attackerSideHero, outlook, *mechanics,
			{battle::Destination(hostileInfantry)}, {benefit, 5});
		attackerSideHero->removeBonus(bonus);
		battle()->nodeHasChanged();
		return result;
	};
	EXPECT_FALSE(horizonsCombat::gainsFromCasting(*attackerSideHero));
	EXPECT_GT(gain(BonusType::CAST_ROUND_DAMAGE, 15), 0);
	EXPECT_GT(gain(BonusType::SPELL_OPENS_WOUNDS, 20), 0);
	EXPECT_DOUBLE_EQ(gain(BonusType::SPELL_DAMAGE_MENDS_UNDEAD, 50), 0) << "no undead stack is wounded";
	int64_t wound = 100;
	undead->damage(wound);
	EXPECT_GT(gain(BonusType::SPELL_DAMAGE_MENDS_UNDEAD, 50), 0);

	const auto ramp = [&](double benefit) { return gain(BonusType::SPELL_STREAK_EFFECTIVENESS, 5, benefit, 50); };
	const double early = ramp(1000);
	EXPECT_GT(early, 0) << "a cast makes the later ones stronger";
	EXPECT_LT(early, 1000 * 0.05 * 10) << "at most one step for each of ten rounds";
	EXPECT_DOUBLE_EQ(ramp(-10), 0);
	auto & casts = battle()->getSide(BattleSide::ATTACKER).wisdomCombatState;
	for(int cast = 0; cast < 9; ++cast)
	{
		casts.recordCompletedCast(SpellID::BLESS, battle()->getRound());
		casts.recordOwnActionCast(battle()->getRound());
	}
	EXPECT_GT(ramp(1000), 0);
	EXPECT_LT(ramp(1000), early) << "one step is left";
	casts.recordCompletedCast(SpellID::BLESS, battle()->getRound());
	casts.recordOwnActionCast(battle()->getRound());
	EXPECT_DOUBLE_EQ(ramp(1000), 0) << "the limit is reached";
}

TEST_F(HorizonsBattleAISpellUse, AHealingSpellIsWorthLessWhereTheNextRoundHealsAnyway)
{
	lineUp();
	const auto & cure = *learn("core:cure").toSpell();
	const auto bonus = std::make_shared<Bonus>(BonusDuration::PERMANENT, BonusType::WOUNDED_STACKS_MENDING, BonusSource::OTHER, 3, BonusSourceID());
	bonus->parameters = std::make_shared<BonusParameters>(3);
	attackerSideHero->addNewBonus(bonus);
	battle()->nodeHasChanged();
	// A stack of the army; one from addStack() counts as summoned, and its fallen never return.
	const auto id = battle()->battleNextUnitId();
	battle()->generateNewStack(id, CStackBasicDescriptor(creatureByName("core:swordsman"), 40), BattleSide::ATTACKER, SlotID(0), BattleHex(3, 3));
	auto * regulars = battle()->getStack(id);
	regulars->localInit(battle());
	battle()->nodeHasChanged();
	int64_t wound = 10;
	regulars->damage(wound);
	const auto value = [&](const CStack * aim)
	{
		const CPlayerBattleCallback view(battle(), PlayerColor(0));
		const horizonsCombat::RoundOutlook outlook(view, *regulars);
		spells::BattleCast cast(&view, attackerSideHero, spells::Mode::HERO, &cure);
		return horizonsCombat::castFollowUps(view, *attackerSideHero, outlook, *cure.battleMechanics(&cast), {battle::Destination(aim)}, {100, 5});
	};
	EXPECT_LT(value(regulars), 0);
	EXPECT_DOUBLE_EQ(value(marksmen), 0) << "it has no wound";
	wound = regulars->getMaxHealth() * 30;
	regulars->damage(wound);
	EXPECT_DOUBLE_EQ(value(regulars), 0) << "it needs both";
}

TEST_F(HorizonsBattleAISpellUse, HolyArmorIsWorthItsManaAgainstAHostileHero)
{
	lineUp();
	const auto spell = learn("new-horizons:holyArmor");
	decide(infantry);
	expectCast(spell);
}

TEST_F(HorizonsBattleAISpellUse, AFewElementalsArmorAGreatAllyInsteadOfWalking)
{
	prepareCaster();
	startBattle();
	const auto * magma = addStack(BattleSide::ATTACKER, creatureByName("core:magmaElemental"), BattleHex(2, 5), 1);
	const auto * ally = addStack(BattleSide::ATTACKER, creatureByName("core:archangel"), BattleHex(2, 8), 100);
	addStack(BattleSide::DEFENDER, creatureByName("core:swordsman"), BattleHex(14, 5), 500);
	beginCombat();
	decide(magma);
	ASSERT_TRUE(callback->sent);
	ASSERT_EQ(callback->sent->actionType, EActionType::MONSTER_SPELL);
	EXPECT_EQ(callback->sent->spell, SpellID(SpellID::decode("new-horizons:holyArmor")));
	ASSERT_EQ(callback->sent->target.size(), 1u);
	EXPECT_TRUE(ally->coversPos(callback->sent->target.front().hexValue));
}

TEST_F(HorizonsBattleAISpellUse, StrongElementalsDoNotGiveUpTheirAdvanceForHolyArmor)
{
	prepareCaster();
	startBattle();
	const auto * magma = addStack(BattleSide::ATTACKER, creatureByName("core:magmaElemental"), BattleHex(2, 5), 100);
	addStack(BattleSide::DEFENDER, creatureByName("core:swordsman"), BattleHex(14, 5), 500);
	beginCombat();
	decide(magma);
	ASSERT_TRUE(callback->sent);
	EXPECT_NE(callback->sent->actionType, EActionType::MONSTER_SPELL);
}

TEST_F(HorizonsBattleAISpellUse, SanctuaryCoversASlowStackUntilItsTurn)
{
	lineUp();
	const auto spell = learn("new-horizons:sanctuary");
	infantry->addNewBonus(std::make_shared<Bonus>(BonusDuration::PERMANENT, BonusType::STACKS_INITIATIVE, BonusSource::OTHER, -30, BonusSourceID()));
	ASSERT_LT(infantry->getInitiative(), hostileInfantry->getInitiative());
	decide(marksmen);
	expectCast(spell);
	ASSERT_EQ(callback->sent->target.size(), 1u);
	EXPECT_TRUE(infantry->coversPos(callback->sent->target.front().hexValue));
}

TEST_F(HorizonsBattleAISpellUse, MassSorrowFollowsMassCurse)
{
	keepHeroRules = true;
	lineUp();
	const auto spell = SpellID(SpellID::decode("new-horizons:massSorrow"));
	learn("core:sorrow");
	grantPerk("new-horizons:shadowMagic", "new-horizons:shadowMagic.grandMalediction");
	// The same perk grants Mass Curse, the better of the two while nobody carries it.
	for(auto * unit : {hostileInfantry, hostileMarksmen})
		enchant(unit, "new-horizons:massCurse", BonusType::ALWAYS_MINIMUM_DAMAGE, 0);
	decide(infantry);
	expectCast(spell);
}

/// The enemy is worth far more, so the exchange of the armies looks like a gain; but nobody is left to win.
TEST_F(HorizonsBattleAISpellUse, HeroDoesNotKillTheLastOfItsOwnTroops)
{
	prepareCaster();
	startBattle();
	const auto pikeman = creatureByName("core:pikeman");
	infantry = addStack(BattleSide::ATTACKER, pikeman, BattleHex(2, 5), 2);
	for(const int row : {3, 7})
		addStack(BattleSide::DEFENDER, creatureByName("core:swordsman"), BattleHex(14, row), 7);
	beginCombat();
	const auto spell = learn("core:armageddon");
	decide(infantry);
	ASSERT_TRUE(callback->sent);
	EXPECT_NE(callback->sent->actionType, EActionType::HERO_SPELL);

	// Somebody outlives it now, and the same exchange wins the battle.
	addStack(BattleSide::ATTACKER, creatureByName("core:walkingDead"), BattleHex(2, 8), 40);
	decide(infantry);
	expectCast(spell);
}

/// An assault on a town whose moat lies in the way the enemy on foot is about to take.
class HorizonsBattleAIPlacedSpell : public HorizonsBattleAISpellUse, public ::testing::WithParamInterface<const char *>
{
protected:
	void besiege()
	{
		prepareCaster(true);
		const auto towns = gameState()->getPlayerState(PlayerColor(1))->getTowns();
		ASSERT_EQ(towns.size(), 1u);
		ASSERT_NO_FATAL_FAILURE(startBattle(towns.front()));
		ASSERT_TRUE(battle()->hasFortifications());
		const auto swordsman = creatureByName("core:swordsman");
		infantry = addStack(BattleSide::ATTACKER, swordsman, BattleHex(2, 5), 40);
		hostileInfantry = addStack(BattleSide::DEFENDER, swordsman, BattleHex(7, 5), 90);
		auto moat = std::make_shared<SpellCreatedObstacle>();
		moat->uniqueID = 731;
		moat->ID = SpellID(SpellID::decode("core:castleMoat"));
		moat->obstacleType = CObstacleInstance::MOAT;
		moat->casterSide = BattleSide::DEFENDER;
		moat->passable = true;
		moat->trap = true;
		moat->pos = BattleHex(6, 5);
		for(const int row : {3, 4, 5, 6, 7})
			moat->customSize.insert(BattleHex(6, row));
		battle()->obstacles.push_back(moat);
		beginCombat();
	}
};

TEST_P(HorizonsBattleAIPlacedSpell, EveryAimBesideAMoatIsOneTheServerTakes)
{
	ASSERT_NO_FATAL_FAILURE(besiege());
	const auto id = learn(GetParam());
	const auto * spell = id.toSpell();
	decide(infantry);
	const auto seen = callback->getBattle(BattleID(0));
	const horizonsCombat::RoundOutlook outlook(*seen, *infantry);
	const auto places = horizonsCombat::trapHexes(*seen, outlook);
	ASSERT_FALSE(places.empty());
	for(const auto & place : places)
		EXPECT_TRUE(newHorizonsMagic::placedSpellHexIsLegal(*battle(), place.hex, BattleSide::ATTACKER)) << place.hex.toInt();
	spells::BattleCast cast(seen.get(), attackerSideHero, spells::Mode::HERO, spell);
	const auto mechanics = spell->battleMechanics(&cast);
	// Quicksand takes neither fewer nor more places than the hero lays patches.
	const int patches = id == SpellID(SpellID::QUICKSAND) ? mechanics->getNewHorizonsQuicksandPatchCount() : 2;
	const auto aims = horizonsCombat::spellAims(*seen, outlook, *attackerSideHero, *spell, *mechanics, patches);
	ASSERT_FALSE(aims.empty());
	for(const auto & aim : aims)
	{
		const bool lawful = std::ranges::all_of(aim, [&](const auto & place)
		{
			return newHorizonsMagic::placedSpellHexIsLegal(*battle(), place.hexValue, BattleSide::ATTACKER);
		});
		EXPECT_EQ(mechanics->canBeCastAt(aim), lawful);
	}
	expectCast(id);
	for(const auto & obstacle : battle()->obstacles)
		if(obstacle->ID == SpellID::FIRE_WALL && obstacle->obstacleType == CObstacleInstance::SPELL_CREATED)
			EXPECT_EQ(obstacle->getRenderTiles(), obstacle->getAffectedTiles());
}

TEST_P(HorizonsBattleAIPlacedSpell, AnAimOverMinesTheHeroCannotSeeIsTaken)
{
	ASSERT_NO_FATAL_FAILURE(besiege());
	const auto id = learn(GetParam());
	for(int tile = 0; tile < GameConstants::BFIELD_SIZE; ++tile)
		if(const BattleHex hex(tile); hex.isAvailable() && !battle()->battleGetUnitByPos(hex, true))
			hiddenObstacles::place(*battle(), SpellID::LAND_MINE, BattleSide::DEFENDER, hex);
	decide(infantry);
	expectCast(id);
}

INSTANTIATE_TEST_SUITE_P(OnTheGround, HorizonsBattleAIPlacedSpell,
	::testing::Values("core:landMine", "core:quicksand", "core:fireWall"),
	[](const ::testing::TestParamInfo<const char *> & info)
	{
		const std::string key = info.param;
		return key.substr(key.find(':') + 1);
	});
