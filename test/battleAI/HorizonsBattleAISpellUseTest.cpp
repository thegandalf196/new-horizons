/* Part of New Horizons. GPL-2.0-or-later; see license.txt. */
#include "../StdInc.h"
#include "../server/battles/HeroCommandFixture.h"
#include "../PerkStateFixture.h"
#include "../hero/NewHorizonsHeroRulesFixture.h"
#include "../../lib/CStack.h"
#include "../../lib/battle/BattleInfo.h"
#include "../../lib/callback/AIFactory.h"
#include "../../lib/callback/CBattleCallback.h"
#include "../../lib/callback/CBattleGameInterface.h"
#include "../../lib/spells/CSpell.h"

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

	void lineUp()
	{
		useCommands = keepHeroRules;
		startGame();
		giveArtifact(attackerSideHero, ArtifactID::SPELLBOOK, ArtifactPosition::SPELLBOOK);
		for(const auto * school : {"light", "shadow", "nature", "sorcery", "chaos", "havoc"})
			if(const auto skill = SecondarySkill::decode("new-horizons:" + std::string(school) + "Magic"); skill >= 0)
				attackerSideHero->setSecSkillLevel(SecondarySkill(skill), MasteryLevel::EXPERT, ChangeValueMode::ABSOLUTE);
		attackerSideHero->setPrimarySkill(PrimarySkill::SPELL_POWER, 60, ChangeValueMode::ABSOLUTE);
		setTestSpellPointTotal(attackerSideHero, 300);
		startBattle();
		const auto swordsman = creatureByName("core:swordsman");
		infantry = addStack(BattleSide::ATTACKER, swordsman, BattleHex(6, 5), 40);
		marksmen = addStack(BattleSide::ATTACKER, CreatureID::ARCHER, BattleHex(2, 8), 60);
		hostileInfantry = addStack(BattleSide::DEFENDER, swordsman, BattleHex(7, 5), 45);
		hostileMarksmen = addStack(BattleSide::DEFENDER, CreatureID::ARCHER, BattleHex(8, 6), 60);
		beginCombat();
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

TEST_F(HorizonsBattleAISpellUse, HolyArmorIsWorthItsManaAgainstAHostileHero)
{
	lineUp();
	const auto spell = learn("new-horizons:holyArmor");
	decide(infantry);
	expectCast(spell);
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
