/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "../../battle/ResistanceTestRules.h"

#include "HeroCommandFixture.h"
#include "../../SpellPointTestUtils.h"

#include "../../../lib/IGameSettings.h"
#include "../../../lib/battle/CPlayerBattleCallback.h"
#include "../../../lib/battle/HeroCommand.h"
#include "../../../lib/battle/NewHorizonsFrostMantle.h"
#include "../../../lib/battle/CObstacleInstance.h"
#include "../../../lib/battle/ObstacleTriggerQueries.h"
#include "../../../lib/battle/BattleAttackInfo.h"
#include "../../../lib/battle/PassiveDivineMandate.h"
#include "../../../lib/bonuses/BonusParameters.h"
#include "../../../lib/battle/NewHorizonsCommandResources.h"
#include "../../../lib/battle/NewHorizonsPlague.h"
#include "../../../lib/battle/NewHorizonsSoulChain.h"
#include "../../../lib/battle/resistance/ResistanceCollect.h"
#include "../../../lib/battle/resistance/ResistanceMath.h"
#include "../../../lib/bonuses/Bonus.h"
#include "../../../lib/combatScripts/nativeEvents/NativeEventCommon.h"
#include "../../../lib/gameState/CGameState.h"
#include "../../../lib/mapping/CMap.h"
#include "../../../lib/modding/CModHandler.h"
#include "../../../lib/spells/CSpell.h"
#include "../../../lib/spells/CSpellHandler.h"
#include "../../../lib/spells/ISpellMechanics.h"
#include "../../../lib/spells/MagicHitForCast.h"
#include "../../../lib/spells/MagicalDamageReduction.h"
#include "../../../lib/spells/NewHorizonsDivineRetribution.h"
#include "../../../lib/spells/NewHorizonsMetamagicCompletion.h"
#include "../../../lib/spells/NewHorizonsNaturesWrath.h"
#include "../../../lib/spells/NewHorizonsPandemonium.h"
#include "../../../lib/spells/NewHorizonsSorcerySpells.h"

#include <vcmi/Environment.h>

// Each producer of spell damage that takes its record from a helper of
// MagicHitForCast, run under the Resistance rules through its own function:
// the damage meets Magic Resistance once, Unbroken Ranks is one of its sources
// and is not taken off a second time, and Spell Grounding asks whose damage it
// is. A target of Magic Resistance 30 under an active Unbroken Ranks therefore
// takes the unprotected number less 40 percent.

namespace
{
class ProducerSeamEnvironment final : public Environment
{
	std::shared_ptr<CGameState> state;
public:
	explicit ProducerSeamEnvironment(std::shared_ptr<CGameState> state) : state(std::move(state)) {}
	const Services * services() const override { return LIBRARY; }
	const BattleCb * battle(const BattleID & id) const override { return state->getBattle(id); }
	const GameCb * game() const override { return state.get(); }
};
}

class ResistanceProducersTest : public HeroCommandFixture
{
protected:
	CStack * target = nullptr;
	CStack * ours = nullptr;

	void SetUp() override
	{
		HeroCommandFixture::SetUp();
		useRevisedOrders = true;
		if(!vstd::contains(LIBRARY->modh->getActiveMods(), GameConstants::NEW_HORIZONS_MOD_SCOPE))
			GTEST_SKIP() << "Requires shipped New Horizons content";
	}

	void mapLoaded(CMap * loaded) override
	{
		HeroCommandFixture::mapLoaded(loaded);
		JsonNode magic(JsonPath::builtin("config/newHorizonsMagic"));
		resistanceRulesForTests::optIn(magic);
		magic.setOverrideFlag(true);
		loaded->overrideGameSetting(EGameSettings::MAGIC_NEW_HORIZONS, magic);
	}

	static void learn(CGHeroInstance * hero, const char * skillName, std::initializer_list<const char *> perks)
	{
		const SecondarySkill skill(SecondarySkill::decode(skillName));
		int tier = 0;
		for(const auto * perk : perks)
		{
			hero->setSecSkillLevel(skill, ++tier, ChangeValueMode::ABSOLUTE);
			ASSERT_NO_THROW(hero->applyPerkSelection({skillName, perk})) << perk;
			ASSERT_TRUE(hero->hasActivePerk(skillName, perk)) << perk;
		}
	}

	/// One stack on each side; the defender's hero can give Unbroken Ranks.
	void arena()
	{
		startGame();
		ASSERT_NO_FATAL_FAILURE(learn(defenderSideHero, "new-horizons:command",
			{"new-horizons:command.aggressiveCommander", "new-horizons:command.crisisCommand"}));
		giveArtifact(attackerSideHero, ArtifactID::SPELLBOOK, ArtifactPosition::SPELLBOOK);
		attackerSideHero->addSpellToSpellbook(SpellID::LIGHTNING_BOLT);
		attackerSideHero->setPrimarySkill(PrimarySkill::SPELL_POWER, 10, ChangeValueMode::ABSOLUTE);
		attackerSideHero->setPrimarySkill(PrimarySkill::KNOWLEDGE, 10, ChangeValueMode::ABSOLUTE);
		setTestSpellPointTotal(attackerSideHero, 1000);
		startBattle();
		BattleUnitsChanged remove;
		remove.battleID = BattleID(0);
		for(const auto * unit : battle()->battleGetAllUnits(false))
			remove.changedStacks.emplace_back(unit->unitId(), UnitChanges::EOperation::REMOVE);
		gameHandler->sendAndApply(remove);
		target = addStack(BattleSide::DEFENDER, creatureByName("core:pikeman"), BattleHex(11, 5), 1000);
		ours = addStack(BattleSide::ATTACKER, creatureByName("core:pikeman"), BattleHex(1, 1), 1000);
		ASSERT_NE(target, nullptr);
		ASSERT_NE(ours, nullptr);
		beginCombat();
	}

	static void give(CStack * stack, BonusType type, int32_t value, BonusSubtypeID subtype = BonusSubtypeID())
	{
		stack->addNewBonus(std::make_shared<Bonus>(BonusDuration::ONE_BATTLE, type, BonusSource::OTHER, value, BonusSourceID(), subtype));
	}

	/// Magic Resistance 30 and an active Unbroken Ranks: 40 in all.
	void protect()
	{
		give(target, BonusType::RESISTANCE, 3000, resistance::subtypeFor(resistance::Kind::MAGIC));
		BattleSetActiveStack active;
		active.battleID = BattleID(0);
		active.stack = target->unitId();
		active.reason = BattleUnitTurnReason::TURN_QUEUE;
		gameHandler->sendAndApply(active);
		ASSERT_TRUE(gameHandler->battles->makePlayerBattleAction(BattleID(0), PlayerColor(1),
			BattleAction::makeTargetedHeroCommand(BattleSide::DEFENDER, HeroCommand::FEINT, target->unitId())));
		ASSERT_TRUE(newHorizonsCommand::unbrokenRanks(*battle(), target));
	}

	/// The next round begins and the target's hero takes the stance in it.
	void defenderTakes(HeroCommand stance)
	{
		advanceRound();
		BattleSetActiveStack active;
		active.battleID = BattleID(0);
		active.stack = target->unitId();
		active.reason = BattleUnitTurnReason::TURN_QUEUE;
		gameHandler->sendAndApply(active);
		ASSERT_TRUE(gameHandler->battles->makePlayerBattleAction(BattleID(0), PlayerColor(1),
			BattleAction::makeHeroCommand(BattleSide::DEFENDER, stance)));
	}

	/// The damage of an obstacle of the attacker's side to the target that enters it.
	int64_t obstacleDamage(SpellID left, const char * trigger, CObstacleInstance::EObstacleType type, const JsonNode & captured) const
	{
		// The trigger casts only from an obstacle that lies on the field.
		const auto placed = std::make_shared<SpellCreatedObstacle>();
		auto & obstacle = *placed;
		obstacle.obstacleType = type;
		obstacle.ID = left.getNum();
		obstacle.trigger = SpellID(SpellID::decode(trigger));
		obstacle.casterSide = BattleSide::ATTACKER;
		obstacle.uniqueID = 1000;
		obstacle.pos = target->getPosition();
		obstacle.turnsRemaining = 3;
		obstacle.spellLevel = 1;
		obstacle.casterSpellPower = 1;
		obstacle.passable = true;
		obstacle.customSize.insert(target->getPosition());
		obstacle.minimalDamage = 1000;
		obstacle.damageSnapshot = true;
		obstacle.hidden = false;
		obstacle.capturedMdrPenetration = captured;
		const auto state = target->acquireState();
		battle()->obstacles.push_back(placed);
		EXPECT_TRUE(obstacleTriggers::withCast(*battle(), *state, obstacle, [](spells::BattleCast &, const battle::Target &) {})) << trigger;
		const auto dealt = obstacleTriggers::strike(*battle(), *state, obstacle);
		battle()->obstacles.pop_back();
		return dealt;
	}

	void ground()
	{
		give(target, BonusType::SPELL_GROUNDING, 5);
	}

	static const CSpell * spell(std::string_view key)
	{
		return SpellID(SpellID::decode(std::string(key))).toSpell();
	}

	std::unique_ptr<spells::Mechanics> heroCast(const CSpell * cast, spells::Mode mode = spells::Mode::HERO) const
	{
		spells::BattleCast event(battle(), attackerSideHero, mode, cast);
		return cast->battleMechanics(&event);
	}

	/// What a hero's cast of the spell leaves on the effects it creates.
	JsonNode leftByTheHero(const CSpell * cast) const
	{
		return heroCast(cast)->getCapturedMdrPenetration();
	}

	/// Health the target loses to a real cast of the hero through the server.
	int64_t castAtTheTarget(SpellID cast)
	{
		const auto before = target->getAvailableHealth();
		BattleAction action;
		action.actionType = EActionType::HERO_SPELL;
		action.side = BattleSide::ATTACKER;
		action.spell = cast;
		action.aimToUnit(target);
		EXPECT_TRUE(gameHandler->battles->makePlayerBattleAction(BattleID(0), PlayerColor(0), action));
		return before - target->getAvailableHealth();
	}

	/// The forecast on the battle, the same on the AI's copy of it, and the cast.
	void expectForecastCopyAndCastToAgree(int64_t expected)
	{
		const auto * bolt = spell("core:lightningBolt");
		EXPECT_EQ(heroCast(bolt)->adjustEffectValue(target), expected);
		EXPECT_EQ(castAtTheTarget(bolt->getId()), expected);
	}

	/// The producer before and after the protection: 40 percent less, and
	/// nothing at all once the target grounds the spell, when it is a hero's.
	void expectOneReduction(const std::function<int64_t()> & producer, bool heroSpell)
	{
		const auto open = producer();
		ASSERT_GT(open, 0);
		ASSERT_NO_FATAL_FAILURE(protect());
		EXPECT_EQ(producer(), resistance::applyToDamage(open, 4000));
		ground();
		EXPECT_EQ(producer(), heroSpell ? 0 : resistance::applyToDamage(open, 4000));
	}
};

TEST_F(ResistanceProducersTest, ARecordNobodyResolvedLeavesTheOlderReductionInPlace)
{
	ASSERT_NO_FATAL_FAILURE(arena());
	const auto * bolt = spell("core:lightningBolt");
	ASSERT_NE(bolt, nullptr);
	give(target, BonusType::SPELL_DAMAGE_REDUCTION, 40, BonusSubtypeID(SpellSchool::ANY));

	constexpr int64_t raw = 1000;
	for(const bool independent : {false, true})
	{
		resistance::MagicHitRecord unresolved;
		const auto withoutRecord = bolt->adjustRawDamage(nullptr, target, raw, 0, 0, 100,
			independent, independent, false);
		const auto withRecord = bolt->adjustRawDamage(nullptr, target, raw, 0, 0, 100,
			independent, independent, false, 0, {}, &unresolved);
		EXPECT_GT(withoutRecord, 0);
		EXPECT_LT(withoutRecord, raw);
		EXPECT_EQ(withRecord, withoutRecord);
	}
}

TEST_F(ResistanceProducersTest, ThePlagueTickOfAHeroIsAHeroSpell)
{
	ASSERT_NO_FATAL_FAILURE(arena());
	const auto left = leftByTheHero(spell(newHorizonsPlague::SPELL_ID));
	ASSERT_TRUE(resistance::leftByHeroCast(&left));
	expectOneReduction([&] { return newHorizonsPlague::adjustedTickDamage(*battle(), BattleSide::ATTACKER, target, 1000, &left); }, true);
}

TEST_F(ResistanceProducersTest, APlagueNoHeroLeftIsNot)
{
	ASSERT_NO_FATAL_FAILURE(arena());
	// The side has a hero now; the effect records none.
	const JsonNode nobody;
	ASSERT_FALSE(resistance::leftByHeroCast(&nobody));
	ASSERT_FALSE(resistance::leftByHeroCast(nullptr));
	expectOneReduction([&] { return newHorizonsPlague::adjustedTickDamage(*battle(), BattleSide::ATTACKER, target, 1000, &nobody); }, false);
}

TEST_F(ResistanceProducersTest, HexOfPainIsTheDelayedDamageOfItsHeroLikeAPlagueTick)
{
	ASSERT_NO_FATAL_FAILURE(arena());
	const auto * hex = spell("new-horizons:hexOfPain");
	ASSERT_NE(hex, nullptr);
	JsonNode parameters;
	parameters["mdrPenetration"] = leftByTheHero(hex);
	ASSERT_TRUE(resistance::leftByHeroCast(&parameters["mdrPenetration"]));
	const CombatEventPayload payload;
	const nativeEvents::Context event{*gameHandler->spellEnv, *battle(), target, ours, parameters, payload};
	expectOneReduction([&] { return nativeEvents::adjustDamage(event, *hex, *ours, *target, 1000); }, true);
}

TEST_F(ResistanceProducersTest, AReturnNoHeroCastLeftIsACreatureCast)
{
	ASSERT_NO_FATAL_FAILURE(arena());
	const auto * shield = spell("core:fireShield");
	ASSERT_NE(shield, nullptr);
	const JsonNode parameters;
	const CombatEventPayload payload;
	const nativeEvents::Context event{*gameHandler->spellEnv, *battle(), ours, target, parameters, payload};
	expectOneReduction([&] { return nativeEvents::adjustDamage(event, *shield, *ours, *target, 1000); }, false);
}

TEST_F(ResistanceProducersTest, TheDelayedJudgmentOfDivineRetributionFollowsItsHero)
{
	ASSERT_NO_FATAL_FAILURE(arena());
	const auto * retribution = spell("new-horizons:divineRetribution");
	ASSERT_NE(retribution, nullptr);
	const auto left = leftByTheHero(retribution);
	ASSERT_TRUE(resistance::leftByHeroCast(&left));
	expectOneReduction([&] { return newHorizonsDivineRetribution::recipientDamage(*battle(), target, 1000, PlayerColor(0), &left); }, true);
}

TEST_F(ResistanceProducersTest, TheSoulChainShareIsNotReducedOrGroundedAgain)
{
	ASSERT_NO_FATAL_FAILURE(arena());
	// The other stack took 500 of 1000 behind its own Magic Resistance 50; the
	// link passes 40 percent of that on.
	ASSERT_EQ(resistance::applyToDamage(1000, 5000), 500);
	const auto left = leftByTheHero(spell(newHorizonsSoulChain::SPELL_ID));
	const auto share = [&] { return newHorizonsSoulChain::adjustedEchoDamage(*battle(), BattleSide::ATTACKER, target, 500, 4000, &left); };
	ASSERT_EQ(share(), 200);
	give(target, BonusType::RESISTANCE, 2000, resistance::subtypeFor(resistance::Kind::MAGIC));
	ASSERT_NO_FATAL_FAILURE(protect());
	const auto met = resistance::magicHitFor(*battle(), *spell("core:lightningBolt"), attackerSideHero, spells::Mode::HERO, *target);
	ASSERT_TRUE(met.has_value());
	ASSERT_EQ(met->usedBasisPoints, 5000);
	EXPECT_EQ(share(), 200);
	ground();
	EXPECT_EQ(share(), 200);
}

TEST_F(ResistanceProducersTest, NaturesWrathMeetsMagicResistanceOnce)
{
	ASSERT_NO_FATAL_FAILURE(arena());
	const auto mechanics = heroCast(spell(newHorizonsNaturesWrath::SPELL_KEY));
	expectOneReduction([&] { return mechanics->getNaturesWrathDamage(target, 0); }, true);
}

TEST_F(ResistanceProducersTest, PandemoniumMeetsMagicResistanceOnce)
{
	ASSERT_NO_FATAL_FAILURE(arena());
	const auto mechanics = heroCast(spell(newHorizonsPandemonium::SPELL_KEY));
	expectOneReduction([&] { return mechanics->getPandemoniumDamage(target, 2); }, true);
}


TEST_F(ResistanceProducersTest, AMirrorCopyIsTheHeroSpellOfItsLevelWithoutThePerks)
{
	ASSERT_NO_FATAL_FAILURE(arena());
	ASSERT_NO_FATAL_FAILURE(learn(attackerSideHero, "new-horizons:spellcraft", {"new-horizons:spellcraft.spellPenetration"}));
	const auto * bolt = spell("core:lightningBolt");
	give(target, BonusType::RESISTANCE, 4000, resistance::subtypeFor(resistance::Kind::MAGIC));
	const auto own = heroCast(bolt);
	const auto first = resistance::magicHitFor(*battle(), *bolt, *own, *target);
	ASSERT_TRUE(first.has_value());
	EXPECT_EQ(first->hit.dealer, attackerSideHero);
	EXPECT_EQ(first->usedBasisPoints, 3000);

	const auto mirrored = heroCast(bolt, spells::Mode::MAGIC_MIRROR);
	ASSERT_TRUE(mirrored->isMagicMirror());
	const auto copy = resistance::magicHitFor(*battle(), *bolt, *mirrored, *target);
	ASSERT_TRUE(copy.has_value());
	EXPECT_EQ(copy->hit.origin, resistance::MagicOrigin::HERO_SPELL);
	EXPECT_EQ(copy->hit.spellLevel, battle()->battleGetSpellLevel(bolt->getId()));
	EXPECT_EQ(copy->hit.dealer, nullptr);
	EXPECT_EQ(copy->hit.penetrationOfTheHitBasisPoints, 0);
	EXPECT_EQ(copy->usedBasisPoints, 4000);
	const auto open = mirrored->adjustRecipientDamage(ours, 1000);
	ASSERT_GT(open, 0);
	EXPECT_EQ(mirrored->adjustRecipientDamage(target, 1000), resistance::applyToDamage(open, 4000));
	ground();
	EXPECT_TRUE(resistance::magicHitFor(*battle(), *bolt, *mirrored, *target)->grounded);
	EXPECT_EQ(mirrored->adjustRecipientDamage(target, 1000), 0);
}

TEST_F(ResistanceProducersTest, TheForecastTheCopyOfTheAIAndTheRealCastAgreeBehindMagicResistance)
{
	ASSERT_NO_FATAL_FAILURE(arena());
	const auto open = heroCast(spell("core:lightningBolt"))->adjustEffectValue(target);
	ASSERT_GT(open, 0);
	ASSERT_LT(open, target->getAvailableHealth());
	give(target, BonusType::RESISTANCE, 3000, resistance::subtypeFor(resistance::Kind::MAGIC));
	expectForecastCopyAndCastToAgree(resistance::applyToDamage(open, 3000));
}

TEST_F(ResistanceProducersTest, TheForecastTheCopyOfTheAIAndTheRealCastAgreeOnAGroundedTarget)
{
	ASSERT_NO_FATAL_FAILURE(arena());
	ASSERT_GT(heroCast(spell("core:lightningBolt"))->adjustEffectValue(target), 0);
	ground();
	expectForecastCopyAndCastToAgree(0);
}

TEST_F(ResistanceProducersTest, ForceLanceIsANamedFullBypassOfMagicResistanceAndGrounding)
{
	ASSERT_NO_FATAL_FAILURE(arena());
	const auto * lance = spell(newHorizonsSorcerySpells::FORCE_LANCE);
	const auto mechanics = heroCast(lance);
	const auto open = newHorizonsSorcerySpells::forceLanceDamage(*mechanics);
	ASSERT_GT(open, 0);
	EXPECT_EQ(newHorizonsSorcerySpells::forceLanceDamage(*mechanics, target), open);
	// Magic Resistance at its cap, the rows of the battlefield and a Grounding
	// above every spell level: the whole lance still lands.
	ASSERT_NO_FATAL_FAILURE(protect());
	give(target, BonusType::RESISTANCE, 5000, resistance::subtypeFor(resistance::Kind::MAGIC));
	ASSERT_EQ(resistance::shownMagicResistance(*battle(), *target), std::optional<int32_t>(5000));
	EXPECT_EQ(newHorizonsSorcerySpells::forceLanceDamage(*mechanics, target), open);
	ground();
	EXPECT_EQ(newHorizonsSorcerySpells::forceLanceDamage(*mechanics, target), open);
	// Its record says so: nothing used, not grounded, nothing kept out.
	auto record = resistance::magicHitForFullBypass(*battle(), *lance, *target);
	ASSERT_TRUE(record.has_value());
	EXPECT_EQ(resistance::applyResolvedMagicHit(*record, 1000), 1000);
	// Any other hero spell of the same cast is reduced and then grounded.
	auto ordinary = resistance::magicHitFor(*battle(), *lance, *mechanics, *target);
	ASSERT_TRUE(ordinary.has_value());
	EXPECT_EQ(resistance::applyResolvedMagicHit(*ordinary, 1000), 0);
}

TEST_F(ResistanceProducersTest, TheReadoutsShowTheMagicResistanceAHitMeets)
{
	ASSERT_NO_FATAL_FAILURE(arena());
	const auto & rules = battle()->getBattle()->getMagicRules();
	EXPECT_EQ(spells::spellMagicalProtectionBasisPoints(*battle(), *target), std::optional<int>(0));
	ASSERT_NO_FATAL_FAILURE(protect());
	// One number for spells and abilities, the rows of the battlefield included.
	EXPECT_EQ(spells::spellMagicalProtectionBasisPoints(*battle(), *target), std::optional<int>(4000));
	EXPECT_EQ(spells::commonMagicalProtectionBasisPoints(*battle(), *target), std::optional<int>(4000));
	EXPECT_EQ(resistance::shownMagicResistance(*battle(), *target), std::optional<int32_t>(4000));
	// Outside a battle the battlefield adds nothing.
	EXPECT_EQ(resistance::shownMagicResistance(rules, *target), std::optional<int32_t>(3000));
	give(target, BonusType::RESISTANCE, 9000, resistance::subtypeFor(resistance::Kind::MAGIC));
	EXPECT_EQ(spells::spellMagicalProtectionBasisPoints(*battle(), *target), std::optional<int>(5000));
}


TEST_F(ResistanceProducersTest, TheFrostMantleCloakRecordsTheHeroWhoseCastLeftIt)
{
	ASSERT_NO_FATAL_FAILURE(arena());
	attackerSideHero->setHeroType(HeroTypeID(HeroTypeID::decode("core:adelaide")));
	const auto cloak = newHorizonsFrostMantle::cloak(attackerSideHero);
	if(!cloak)
		GTEST_SKIP() << "the hero rules in use give no Frost Mantle";
	ASSERT_NE(cloak->parameters, nullptr);
	const auto recorded = cloak->parameters->toCustom<JsonNode>();
	EXPECT_TRUE(resistance::leftByHeroCast(&recorded["mdrPenetration"]));
}

/// Spread Out promises less damage from hero spells and Volley more. That holds for each way a hero's
/// spell deals damage, at once or later, and for nothing else.
TEST_F(ResistanceProducersTest, EveryWayAHeroSpellDealsDamageMeetsTheStanceAndNothingElseDoes)
{
	ASSERT_NO_FATAL_FAILURE(arena());
	const JsonNode nobody;
	const auto plague = leftByTheHero(spell(newHorizonsPlague::SPELL_ID));
	const auto chain = leftByTheHero(spell(newHorizonsSoulChain::SPELL_ID));
	const auto retribution = leftByTheHero(spell("new-horizons:divineRetribution"));
	const auto wall = leftByTheHero(spell("core:fireWall"));
	const auto mine = leftByTheHero(spell("core:landMine"));
	const auto * hex = spell("new-horizons:hexOfPain");
	JsonNode stored;
	stored["mdrPenetration"] = leftByTheHero(hex);
	const CombatEventPayload payload;
	const nativeEvents::Context byHero{*gameHandler->spellEnv, *battle(), target, ours, stored, payload};
	const nativeEvents::Context byCreature{*gameHandler->spellEnv, *battle(), ours, target, nobody, payload};
	const auto wrath = heroCast(spell(newHorizonsNaturesWrath::SPELL_KEY));
	const auto pandemonium = heroCast(spell(newHorizonsPandemonium::SPELL_KEY));
	const auto lance = heroCast(spell(newHorizonsSorcerySpells::FORCE_LANCE));
	const auto bolt = heroCast(spell("core:lightningBolt"));

	struct Way { std::string name; bool heroSpell; std::function<int64_t()> damage; };
	std::vector<Way> ways{
		{"a direct hit", true, [&] { return bolt->adjustEffectValue(target); }},
		{"a share of a cast", true, [&] { return bolt->adjustRecipientDamage(target, 1000); }},
		{"Nature's Wrath", true, [&] { return wrath->getNaturesWrathDamage(target, 0); }},
		{"Pandemonium", true, [&] { return pandemonium->getPandemoniumDamage(target, 2); }},
		{"Force Lance", true, [&] { return newHorizonsSorcerySpells::forceLanceDamage(*lance, target); }},
		{"a Metamagic discharge", true, [&] { return newHorizonsMetamagic::dischargeDamage(*battle(), *spell("core:lightningBolt"), *target, 1000); }},
		{"a Plague tick", true, [&] { return newHorizonsPlague::adjustedTickDamage(*battle(), BattleSide::ATTACKER, target, 1000, &plague); }},
		{"Divine Retribution", true, [&] { return newHorizonsDivineRetribution::recipientDamage(*battle(), target, 1000, PlayerColor(0), &retribution); }},
		{"a stored effect", true, [&] { return nativeEvents::adjustDamage(byHero, *hex, *ours, *target, 1000); }},
		{"Fire Wall", true, [&] { return obstacleDamage(SpellID::FIRE_WALL, "core:fireWallTrigger", CObstacleInstance::SPELL_CREATED, wall); }},
		{"Land Mine", true, [&] { return obstacleDamage(SpellID::LAND_MINE, "core:landMineTrigger", CObstacleInstance::SPELL_CREATED, mine); }},
		{"a Plague no hero left", false, [&] { return newHorizonsPlague::adjustedTickDamage(*battle(), BattleSide::ATTACKER, target, 1000, &nobody); }},
		{"a creature's fire shield", false, [&] { return nativeEvents::adjustDamage(byCreature, *spell("core:fireShield"), *ours, *target, 1000); }},
		{"the Soul Chain share", false, [&] { return newHorizonsSoulChain::adjustedEchoDamage(*battle(), BattleSide::ATTACKER, target, 500, 4000, &chain); }},
		{"a mine no hero left", false, [&] { return obstacleDamage(SpellID::LAND_MINE, "core:landMineTrigger", CObstacleInstance::SPELL_CREATED, nobody); }},
		{"a moat", false, [&] { return obstacleDamage(SpellID::NONE, "core:castleMoatTrigger", CObstacleInstance::MOAT, nobody); }}};
	// And every damage spell of the game, so that a new one with a way of its own shows up here.
	std::vector<std::unique_ptr<spells::Mechanics>> casts;
	for(const auto & object : LIBRARY->spellh->objects)
	{
		if(!object || !object->isCombat() || !object->isDamage() || object->isSpecial() || object->isCreatureAbility())
			continue;
		casts.push_back(heroCast(object.get()));
		const auto * cast = casts.back().get();
		if(cast->adjustEffectValue(target) > 0)
			ways.push_back({object->getJsonKey(), true, [&, cast] { return cast->adjustEffectValue(target); }});
	}
	EXPECT_GT(casts.size(), 5u);

	std::vector<int64_t> open;
	for(const auto & way : ways)
	{
		open.push_back(way.damage());
		EXPECT_GT(open.back(), 0) << way.name;
	}
	for(const auto & [stance, percent] : {std::pair{HeroCommand::SPREAD_OUT, 85}, std::pair{HeroCommand::VOLLEY, 110},
		std::pair{HeroCommand::HOLD_THE_LINE, 100}, std::pair{HeroCommand::PRESS_THE_ATTACK, 100}})
	{
		ASSERT_NO_FATAL_FAILURE(defenderTakes(stance));
		for(size_t i = 0; i < ways.size(); ++i)
			EXPECT_EQ(ways[i].damage(), ways[i].heroSpell ? open[i] / 100 * percent + open[i] % 100 * percent / 100 : open[i])
				<< ways[i].name << " under " << heroCommands::key(stance);
	}
}

/// Spread Out lowers a shot as a factor of its own; the Resistance that a rider gives still counts beside it.
TEST_F(ResistanceProducersTest, ShieldOfFaithCountsUnderEveryStance)
{
	ASSERT_NO_FATAL_FAILURE(arena());
	const auto strikeUnder = [&](bool shooting, uint16_t perks)
	{
		auto states = battle()->getHeroOrderStates(BattleSide::DEFENDER);
		HeroOrderState feint;
		feint.command = HeroCommand::FEINT;
		feint.issuedRound = battle()->getRound();
		feint.primaryTargetUnitId = target->unitId();
		if(perks)
			feint.passiveDivineMandate = newHorizonsPassiveDivineMandate::Policy{1, perks};
		auto with = states;
		with.push_back(feint);
		battle()->setHeroOrderStates(BattleSide::DEFENDER, with);
		const auto damage = battle()->calculateDmgRange(BattleAttackInfo(ours, target, 0, shooting)).damage.max;
		battle()->setHeroOrderStates(BattleSide::DEFENDER, states);
		return static_cast<double>(damage);
	};
	for(const auto stance : {HeroCommand::NONE, HeroCommand::PRESS_THE_ATTACK, HeroCommand::SPREAD_OUT})
	{
		if(stance != HeroCommand::NONE)
			ASSERT_NO_FATAL_FAILURE(defenderTakes(stance));
		// Unbroken Ranks gives 10 beside any Order, so Shield of Faith raises 10 to 20.
		for(const bool shooting : {false, true})
			EXPECT_NEAR(strikeUnder(shooting, static_cast<uint16_t>(newHorizonsPassiveDivineMandate::Perk::SHIELD_OF_FAITH))
				/ strikeUnder(shooting, 0), 80.0 / 90.0, 0.005) << heroCommands::key(stance) << (shooting ? " shot" : " blow");
	}
}
