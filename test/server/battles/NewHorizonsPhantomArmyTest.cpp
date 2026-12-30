/*
 * NewHorizonsPhantomArmyTest.cpp, part of VCMI engine
 * License: GNU General Public License v2.0 or later; see license.txt
 */
#include "StdInc.h"
#include "../../../lib/battle/resistance/ResistanceAttack.h"
#include "../../SpellPointTestUtils.h"
#include "../../spells/HistoricalCrusadeRules.h"

#include "BattleTestFixture.h"
#include "../../../server/CGameHandler.h"
#include "../../../server/battles/BattleProcessor.h"

#include "../../../lib/GameConstants.h"
#include "../../../lib/CCreatureHandler.h"
#include "../../../lib/battle/BattleAttackInfo.h"
#include "../../../lib/battle/BattleAction.h"
#include "../../../lib/battle/Unit.h"
#include "../../../lib/bonuses/Bonus.h"
#include "../../../lib/bonuses/BonusParameters.h"
#include "../../../lib/modding/CModHandler.h"
#include "../../../lib/mapObjects/CGHeroInstance.h"
#include "../../../lib/networkPacks/PacksForClientBattle.h"
#include "../../../lib/spells/CSpell.h"
#include "../../../lib/spells/NewHorizonsMagic.h"
#include "../../../lib/spells/NewHorizonsSpellAvailability.h"
#include "../../../lib/spells/NewHorizonsSorcery.h"
#include "../../../lib/spells/SpellEffectPreview.h"
#include "../../../lib/spells/effects/Effect.h"

namespace newHorizonsPhantomArmyTest
{

namespace
{
SpellID phantomArmySpell()
{
	return SpellID(SpellID::decode(newHorizonsSorcery::PHANTOM_ARMY_SPELL));
}

JsonNode magicRulesForVersion(int version)
{
	JsonNode rules(JsonPath::builtin("config/newHorizonsMagic"));
	if(version == newHorizonsMagic::CURRENT_RULESET_VERSION)
		return rules;
	rules["rulesetVersion"].Integer() = version;
	if(version != newHorizonsMagic::RULESET_VERSION
		&& version != newHorizonsMagic::DIRECT_DAMAGE_RULESET_VERSION)
	{
		newHorizonsMagic::validateRules(rules); // Never sanitize an unknown version.
		return rules;
	}
	// Share the captured pre-v3 roster projection: retain Crusade, exclude The
	// Chosen, and restore historical spell clauses instead of relabeling v3 data.
	rules = historicalCrusadeRules(std::move(rules), version);
	if(version == newHorizonsMagic::RULESET_VERSION)
	{
		rules.Struct().erase("warcasting");
		rules.Struct().erase("spellPoints");
		rules.Struct().erase("mageGuildGeneration");
		rules.Struct().erase("physicalDamageReductionCapPercent");
		for(auto & [name, faction] : rules["factions"].Struct())
		{
			(void)name;
			faction["major"] = faction["preferredA"];
			faction["minor"] = faction["preferredB"];
			faction.Struct().erase("preferredA");
			faction.Struct().erase("preferredB");
		}
		// Version 1 predates all New Horizons common spells, including Phantom Army.
		auto & spells = rules["spells"].Struct();
		for(auto it = spells.begin(); it != spells.end();)
			if(it->first.starts_with(GameConstants::NEW_HORIZONS_MOD_SCOPE + ':'))
				it = spells.erase(it);
			else
				++it;
		for(auto & [name, spell] : spells)
		{
			(void)name;
			spell.Struct().erase("active");
			spell.Struct().erase("directDamage");
			spell.Struct().erase("cureAfflictions");
		}
	}
	rules.setModScope(GameConstants::NEW_HORIZONS_MOD_SCOPE);
	newHorizonsMagic::validateRules(rules);
	return rules;
}

int64_t sourceDamageToLeaveHealth(int32_t sourceCount, int64_t availableHealth)
{
	const auto maxHealth = BattleTestFixture::creatureByName("core:pikeman").toCreature()->getMaxHealth();
	return static_cast<int64_t>(sourceCount) * maxHealth - availableHealth;
}

class NewHorizonsPhantomArmyTest : public BattleTestFixture
{
protected:
	bool useIllusionistPerkRules = false;
	bool useExtendSpellPerkRules = false;
	bool startCombatBeforeCast = false;
	int magicRulesVersion = 0;

	bool withoutLeadership = false;

	void configureWorldInitialization(StartInfo & info, GameRandomizer &) const override
	{
		if(withoutLeadership)
			info.extraOptionsInfo.leadershipMode = LeadershipMode::NO;
	}

	void mapLoaded(CMap * loaded) override
	{
		BattleTestFixture::mapLoaded(loaded);
		if(useIllusionistPerkRules || useExtendSpellPerkRules)
			loaded->overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS_PERKS,
				JsonNode(JsonPath::builtin("config/newHorizonsPerks")));
		if(magicRulesVersion > 0)
			loaded->overrideGameSetting(EGameSettings::MAGIC_NEW_HORIZONS,
				magicRulesForVersion(magicRulesVersion));
		else if(useExtendSpellPerkRules)
			loaded->overrideGameSetting(EGameSettings::MAGIC_NEW_HORIZONS,
				JsonNode(JsonPath::builtin("config/newHorizonsMagic")));
	}

	void SetUp() override
	{
		BattleTestFixture::SetUp();
		if(!vstd::contains(LIBRARY->modh->getActiveMods(), GameConstants::NEW_HORIZONS_MOD_SCOPE))
			GTEST_SKIP() << "Requires the New Horizons content module";
	}

	bool startPhantomBattle(CStack *& source, CStack *& phantom, int32_t sourceCount = 1000,
		bool sourceHasExtraHealth = false, bool selectIllusionist = false,
		int32_t spellPower = 100, int64_t sourceDamageBeforeCast = 0, bool selectExtendSpell = false,
		int sorceryRank = MasteryLevel::NONE, std::string_view sourceCreatureName = "core:pikeman",
		bool castImmediately = true)
	{
		const SpellID spell = phantomArmySpell();
		if(spell == SpellID::NONE)
			return false;

		useIllusionistPerkRules = selectIllusionist;
		useExtendSpellPerkRules = selectExtendSpell;
		startGame();
		const auto sorcery = SecondarySkill::decode("new-horizons:sorceryMagic");
		if(sorcery < 0)
			return false;
		attackerSideHero->setSecSkillLevel(SecondarySkill(sorcery), sorceryRank, ChangeValueMode::ABSOLUTE);
		if(selectIllusionist)
		{
			attackerSideHero->setSecSkillLevel(SecondarySkill(sorcery), MasteryLevel::EXPERT, ChangeValueMode::ABSOLUTE);
			// Magic Arrow's Overcharger is inert for the Phantom Integrity formula.
			attackerSideHero->applyPerkSelection({
				"new-horizons:sorceryMagic", "new-horizons:sorceryMagic.overcharger"});
			attackerSideHero->applyPerkSelection({
				"new-horizons:sorceryMagic", "new-horizons:sorceryMagic.illusionist"});
			if(!attackerSideHero->hasActivePerk(
				"new-horizons:sorceryMagic", "new-horizons:sorceryMagic.illusionist"))
				return false;
		}
		if(selectExtendSpell)
		{
			const std::string skill = "new-horizons:spellcraft";
			attackerSideHero->setSecSkillLevel(SecondarySkill(SecondarySkill::decode(skill)),
				MasteryLevel::ADVANCED, ChangeValueMode::ABSOLUTE);
			// Meet the Basic prerequisite without altering the friendly spell's power or duration.
			attackerSideHero->applyPerkSelection({skill, "new-horizons:spellcraft.spellPenetration"});
			attackerSideHero->applyPerkSelection({skill, "new-horizons:spellcraft.extendSpell"});
			if(!attackerSideHero->hasActivePerk(skill, "new-horizons:spellcraft.extendSpell"))
				return false;
		}
		giveArtifact(attackerSideHero, ArtifactID::SPELLBOOK, ArtifactPosition::SPELLBOOK);
		attackerSideHero->addSpellToSpellbook(spell);
		setTestSpellPointTotal(attackerSideHero, 9999);
		setSpellPowerRating(attackerSideHero, spellPower);
		startBattle();

		source = addStack(BattleSide::ATTACKER, creatureByName(std::string(sourceCreatureName)),
			BattleHex(leftHex), sourceCount);
		if(!source)
			return false;
		if(sourceHasExtraHealth)
			source->editHealth()->addTemporaryHitPoints(source->getTotalHealth() * 3);
		if(sourceDamageBeforeCast > 0)
		{
			int64_t damage = sourceDamageBeforeCast;
			source->editHealth()->damage(damage);
			if(damage != sourceDamageBeforeCast)
				return false;
		}
		// Hero Actions are granted when the first playable round begins, not
		// during the round-zero battle construction phase.
		if(startCombatBeforeCast || selectExtendSpell)
		{
			beginCombat();
			if(selectExtendSpell)
				activateStack(source);
		}
		else
			battle()->nextRound();
		if(selectExtendSpell)
		{
			if(!submitHeroSpellAction(spell, source))
				return false;
		}
		else if(castImmediately && !castOn(attackerSideHero, spell, source))
			return false;

		const auto phantoms = battle()->battleGetStacksIf([](const CStack * unit)
		{
			return unit->getPhantomInitialIntegrity() > 0;
		});
		if(phantoms.size() != (castImmediately ? 1u : 0u))
			return false;
		if(!phantoms.empty())
			phantom = const_cast<CStack *>(phantoms.front());
		return true;
	}

	void expectPreviewLandingMatchesSpawn(std::string_view sourceCreatureName, bool doubleWide,
		bool blockFirstLanding = false)
	{
		CStack * source = nullptr;
		CStack * phantom = nullptr;
		ASSERT_TRUE(startPhantomBattle(source, phantom, 100, false, false, 40, 0, false,
			MasteryLevel::NONE, sourceCreatureName, false));
		ASSERT_NE(source, nullptr);
		ASSERT_EQ(phantom, nullptr);
		ASSERT_EQ(source->unitType()->isDoubleWide(), doubleWide);
		ASSERT_TRUE(source->alive());
		ASSERT_TRUE(source->isValidTarget(false));
		ASSERT_FALSE(source->isClone());
		ASSERT_EQ(source->getPhantomInitialIntegrity(), 0);

		const auto firstLanding = battle()->getAvailableHex(source->unitType(), BattleSide::ATTACKER,
			source->getPosition());
		ASSERT_TRUE(firstLanding.isValid());
		if(blockFirstLanding)
		{
			auto * blocker = addStack(BattleSide::DEFENDER, creatureByName("core:peasant"), firstLanding, 1);
			ASSERT_NE(blocker, nullptr);
		}
		const auto expectedLanding = battle()->getAvailableHex(source->unitType(), BattleSide::ATTACKER,
			source->getPosition());
		ASSERT_TRUE(expectedLanding.isValid());
		if(blockFirstLanding)
		{
			EXPECT_NE(expectedLanding, firstLanding)
				<< "The legal landing query must avoid the occupied candidate";
		}

		const auto unitCountBeforePreview = battle()->battleGetAllUnits(false).size();
		const auto additionsBeforePreview = server.unitAdditionRounds.size();
		const auto sourceCountBeforePreview = source->getCount();
		const auto sourceHealthBeforePreview = source->getAvailableHealth();
		const auto manaBeforePreview = attackerSideHero->getManaAvailable();
		const auto roundBeforePreview = battle()->getRound();
		const auto * definition = phantomArmySpell().toSpell();
		ASSERT_NE(definition, nullptr);
		const auto preview = battle()->getSpellEffectValue(definition, attackerSideHero,
			spells::Mode::HERO, source->getPosition());
		ASSERT_NE(preview, nullptr);
		ASSERT_GT(preview->hpDelta, 0);
		ASSERT_EQ(preview->unitsDelta, sourceCountBeforePreview);
		ASSERT_EQ(preview->unitType, source->unitType());
		EXPECT_EQ(battle()->battleGetAllUnits(false).size(), unitCountBeforePreview);
		EXPECT_EQ(server.unitAdditionRounds.size(), additionsBeforePreview);
		EXPECT_EQ(source->getCount(), sourceCountBeforePreview);
		EXPECT_EQ(source->getAvailableHealth(), sourceHealthBeforePreview);
		EXPECT_EQ(attackerSideHero->getManaAvailable(), manaBeforePreview);
		EXPECT_FALSE(battle()->hasCompletedHeroSpellCast(BattleSide::ATTACKER));
		EXPECT_EQ(battle()->getRound(), roundBeforePreview);

		ASSERT_TRUE(castOn(attackerSideHero, phantomArmySpell(), source));
		const auto phantoms = battle()->battleGetStacksIf([](const CStack * unit)
		{
			return unit->getPhantomInitialIntegrity() > 0;
		});
		ASSERT_EQ(phantoms.size(), 1u);
		phantom = const_cast<CStack *>(phantoms.front());
		const auto expectedFootprint = battle::Unit::getHexes(expectedLanding, doubleWide, BattleSide::ATTACKER);
		EXPECT_EQ(phantom->getPosition(), expectedLanding);
		EXPECT_EQ(phantom->getHexes(), expectedFootprint);
		EXPECT_EQ(phantom->getCount(), preview->unitsDelta);
		EXPECT_EQ(phantom->getPhantomIntegrity(), preview->hpDelta);
	}

	void activateStack(const CStack * stack)
	{
		BattleSetActiveStack activate;
		activate.battleID = BattleID(0);
		activate.stack = stack->unitId();
		activate.reason = BattleUnitTurnReason::TURN_QUEUE;
		gameHandler->sendAndApply(activate);
	}

	bool submitHeroSpellAction(SpellID spell, const CStack * target)
	{
		BattleAction action;
		action.actionType = EActionType::HERO_SPELL;
		action.side = BattleSide::ATTACKER;
		action.spell = spell;
		action.aimToUnit(target);
		return gameHandler->battles->makePlayerBattleAction(BattleID(0), PlayerColor(0), action);
	}
};
}

TEST_F(NewHorizonsPhantomArmyTest, RealCastPreservesCountAndIntegrityAcrossUnitAndStateJson)
{
	CStack * source = nullptr;
	CStack * phantom = nullptr;
	ASSERT_TRUE(startPhantomBattle(source, phantom));
	ASSERT_NE(source, nullptr);
	ASSERT_NE(phantom, nullptr);

	const auto spell = phantomArmySpell();
	// Under the Resistance rules a Phantom has double Integrity.
	const auto expectedIntegrity = newHorizonsSorcery::phantomArmyIntegrity(
		source->getAvailableHealth(), attackerSideHero->getEffectPower(spell.toSpell()))
		* resistance::summonHealthFactor(battle()->getMagicRules());
	EXPECT_EQ(phantom->getCount(), source->getCount());
	EXPECT_EQ(phantom->getTotalHealth(), source->getTotalHealth());
	EXPECT_EQ(phantom->getAvailableHealth(), expectedIntegrity);
	EXPECT_EQ(phantom->getPhantomIntegrity(), expectedIntegrity);
	EXPECT_EQ(phantom->getPhantomInitialIntegrity(), expectedIntegrity);
	EXPECT_TRUE(phantom->summoned);
	EXPECT_EQ(phantom->getUnusableRemains(), 0);
	// The spellbook states the Integrity per 10,000 Health of the source.
	const auto shown = newHorizonsMagic::spellEffectPreview(*attackerSideHero, *spell.toSpell());
	ASSERT_TRUE(shown.primary);
	EXPECT_NEAR(expectedIntegrity, source->getAvailableHealth() * shown.primary->value / 10000,
		source->getAvailableHealth() / 10000 + 1);

	// The spawn profile is carried by the authoritative UnitInfo packet.
	battle::UnitInfo outgoing;
	outgoing.id = phantom->unitId();
	outgoing.count = phantom->getCount();
	outgoing.type = phantom->creatureId();
	outgoing.side = phantom->unitSide();
	outgoing.position = phantom->getPosition();
	outgoing.summoned = true;
	outgoing.phantomIntegrity = expectedIntegrity;
	outgoing.phantomDuration = newHorizonsSorcery::PHANTOM_ARMY_DURATION_ROUNDS;
	JsonNode packetData;
	outgoing.save(packetData);
	battle::UnitInfo incoming;
	incoming.load(outgoing.id, packetData);
	EXPECT_EQ(incoming.phantomIntegrity, outgoing.phantomIntegrity);
	EXPECT_EQ(incoming.phantomDuration, outgoing.phantomDuration);
	EXPECT_EQ(incoming.count, outgoing.count);

	// Runtime damage changes only Integrity; CUnitState persistence must preserve that
	// separate ledger while the copied stack still reports its complete creature count.
	auto damaged = phantom->acquireState();
	int64_t damage = std::max<int64_t>(1, expectedIntegrity / 4);
	damaged->damage(damage);
	const auto stateData = damaged->save();
	EXPECT_EQ(stateData["state"]["phantomRoundsRemaining"].Integer(),
		newHorizonsSorcery::PHANTOM_ARMY_DURATION_ROUNDS);
	auto restored = phantom->acquireState();
	restored->load(stateData);
	EXPECT_EQ(restored->getPhantomInitialIntegrity(), expectedIntegrity);
	EXPECT_EQ(restored->getPhantomIntegrity(), expectedIntegrity - damage);
	EXPECT_EQ(restored->save()["state"]["phantomRoundsRemaining"].Integer(),
		newHorizonsSorcery::PHANTOM_ARMY_DURATION_ROUNDS);
	EXPECT_EQ(restored->getCount(), source->getCount());
	EXPECT_EQ(restored->getTotalHealth(), source->getTotalHealth());
}

TEST_F(NewHorizonsPhantomArmyTest, SchoolRankScalesOnlySpellPowerIntegrityAndPreviewMatchesCast)
{
	magicRulesVersion = newHorizonsMagic::CURRENT_RULESET_VERSION;
	CStack * source = nullptr;
	CStack * phantom = nullptr;
	constexpr int32_t spellPower = 40;
	ASSERT_TRUE(startPhantomBattle(source, phantom, 100, false, false, spellPower));
	ASSERT_EQ(source->getAvailableHealth(), 1000);
	const auto spell = phantomArmySpell();
	const auto * definition = spell.toSpell();
	ASSERT_NE(definition, nullptr);
	const auto sorcery = SecondarySkill(SecondarySkill::decode("new-horizons:sorceryMagic"));
	const std::array<int, 4> ranks{
		MasteryLevel::NONE, MasteryLevel::BASIC, MasteryLevel::ADVANCED, MasteryLevel::EXPERT};
	const std::array<int, 4> coefficients{100, 115, 130, 145};
	const std::array<int64_t, 4> expectedIntegrity{520, 538, 556, 574}; // doubled under the Resistance rules

	ASSERT_EQ(attackerSideHero->getEffectPower(definition), spellPower);
	for(size_t index = 0; index < ranks.size(); ++index)
	{
		if(index > 0)
		{
			// A new real round grants a new Hero Action; never erase its spent receipt.
			BattleNextRound next;
			next.battleID = BattleID(0);
			gameHandler->sendAndApply(next);
		}
		attackerSideHero->setSecSkillLevel(sorcery, ranks[index], ChangeValueMode::ABSOLUTE);
		EXPECT_EQ(newHorizonsMagic::spellPowerCoefficientPercent(
			battle()->getMagicRules(), attackerSideHero, spell), coefficients[index]);

		const auto preview = battle()->getSpellEffectValue(definition, attackerSideHero,
			spells::Mode::HERO, source->getPosition());
		ASSERT_NE(preview, nullptr);
		EXPECT_EQ(preview->hpDelta, expectedIntegrity[index]) << "school rank " << ranks[index];
		EXPECT_EQ(preview->unitsDelta, source->getCount()) << "school rank " << ranks[index];

		// startPhantomBattle already casts at no rank. Higher ranks use the same
		// eligible source to prove the forecast and authoritative spawn agree.
		if(index > 0)
		{
			ASSERT_TRUE(castOn(attackerSideHero, spell, source)) << "school rank " << ranks[index];
		}

		const auto matchingPhantoms = battle()->battleGetStacksIf([&](const CStack * unit)
		{
			return unit->getPhantomInitialIntegrity() == expectedIntegrity[index];
		});
		ASSERT_EQ(matchingPhantoms.size(), 1u) << "school rank " << ranks[index];
		EXPECT_EQ(matchingPhantoms.front()->getCount(), source->getCount());
		EXPECT_EQ(matchingPhantoms.front()->getPhantomIntegrity(), preview->hpDelta);
	}

	const auto description = newHorizonsMagic::spellDescriptionForHero(attackerSideHero, definition, 0);
	EXPECT_NE(description.find("Expert School: 145% of normal Phantom Integrity from Spell Power."), std::string::npos);
}

TEST_F(NewHorizonsPhantomArmyTest, SingleHexLandingPreviewMatchesTheActualCloneAndSkipsAnOccupiedLanding)
{
	expectPreviewLandingMatchesSpawn("core:pikeman", false, true);
}

TEST_F(NewHorizonsPhantomArmyTest, DoubleHexLandingPreviewMatchesTheActualClone)
{
	expectPreviewLandingMatchesSpawn("core:cavalier", true);
}

TEST_F(NewHorizonsPhantomArmyTest, BasicRankPreservesFractionalBasisPointsUntilFinalHealthFloor)
{
	magicRulesVersion = newHorizonsMagic::CURRENT_RULESET_VERSION;
	CStack * source = nullptr;
	CStack * phantom = nullptr;
	constexpr int32_t spellPower = 20;
	ASSERT_TRUE(startPhantomBattle(source, phantom, 10000, false, false, spellPower,
		0, false, MasteryLevel::BASIC));
	ASSERT_EQ(source->getAvailableHealth(), 100000);
	ASSERT_EQ(attackerSideHero->getEffectPower(phantomArmySpell().toSpell()), spellPower);

	const auto preview = battle()->getSpellEffectValue(phantomArmySpell().toSpell(), attackerSideHero,
		spells::Mode::HERO, source->getPosition());
	ASSERT_NE(preview, nullptr);
	EXPECT_EQ(preview->hpDelta, 46900); // 20% + 3% x 115% = 23.45%, doubled under the Resistance rules
	EXPECT_EQ(phantom->getPhantomIntegrity(), preview->hpDelta);
}

TEST_F(NewHorizonsPhantomArmyTest, VersionOneRejectsPhantomArmyAndKeepsCoreSchoolRankUnapplied)
{
	// This is a profile query, not a new game pairing v1 magic with today's
	// starting-book rules. Keep both explicit profiles independent of a world.
	const auto rules = magicRulesForVersion(newHorizonsMagic::RULESET_VERSION);
	ASSERT_EQ(rules["rulesetVersion"].Integer(), newHorizonsMagic::RULESET_VERSION);
	ASSERT_NO_THROW(newHorizonsMagic::validateRules(rules));
	EXPECT_FALSE(rules.Struct().contains("schoolRankPowerCoefficientPercent"));

	// The maintained historical projection contains core Haste, but cannot
	// represent a Phantom Army cast: NH common spells start at magic version 2.
	const auto phantom = phantomArmySpell();
	ASSERT_TRUE(phantom.hasValue());
	EXPECT_FALSE(newHorizonsMagic::spellAllowedBySavedRoster(rules, phantom));
	const JsonNode current(JsonPath::builtin("config/newHorizonsMagic"));
	auto invalid = rules;
	invalid["spells"][std::string(newHorizonsSorcery::PHANTOM_ARMY_SPELL)] =
		current["spells"][std::string(newHorizonsSorcery::PHANTOM_ARMY_SPELL)];
	try
	{
		newHorizonsMagic::validateRules(invalid);
		FAIL() << "Version 1 must reject the Phantom Army spell row";
	}
	catch(const std::runtime_error & error)
	{
		EXPECT_STREQ(error.what(), "Unsupported New Horizons magic rules: NH common spells require ruleset version 2 or later");
	}

	// Preserve meaningful v1 coefficient coverage with a valid established
	// core spell/profile. The current-profile control proves Expert rank is live.
	const SpellID haste(SpellID::HASTE);
	ASSERT_TRUE(newHorizonsMagic::spellAllowedBySavedRoster(rules, haste));
	const auto decoded = SecondarySkill::decode("new-horizons:sorceryMagic");
	ASSERT_GE(decoded, 0);
	// Reuse NewHorizonsMagicV2RulesTest's standalone real-hero construction.
	// Only the coefficient API's rank lookup is under test; no initHero or callback.
	CGHeroInstance hero(nullptr);
	hero.secSkills.clear();
	hero.secSkills.emplace_back(SecondarySkill(decoded), MasteryLevel::EXPERT);
	EXPECT_EQ(hero.getSecSkillLevel(SecondarySkill(decoded)), MasteryLevel::EXPERT);
	EXPECT_EQ(newHorizonsMagic::spellPowerCoefficientPercent(rules, &hero, haste), 100);
	EXPECT_EQ(newHorizonsMagic::spellPowerCoefficientPercent(current, &hero, haste), 145);
}

TEST_F(NewHorizonsPhantomArmyTest, VersionTwoSnapshotKeepsSchoolRankUnapplied)
{
	magicRulesVersion = newHorizonsMagic::DIRECT_DAMAGE_RULESET_VERSION;
	CStack * source = nullptr;
	CStack * phantom = nullptr;
	ASSERT_TRUE(startPhantomBattle(source, phantom, 100, false, false, 40, 0, false, MasteryLevel::EXPERT));
	ASSERT_EQ(battle()->getMagicRules()["rulesetVersion"].Integer(), newHorizonsMagic::DIRECT_DAMAGE_RULESET_VERSION);
	EXPECT_FALSE(battle()->getMagicRules()["spells"].Struct().contains("new-horizons:theChosen"));
	EXPECT_FALSE(battle()->getMagicRules().Struct().contains("schoolRankPowerCoefficientPercent"));
	EXPECT_EQ(newHorizonsMagic::spellPowerCoefficientPercent(
		battle()->getMagicRules(), attackerSideHero, phantomArmySpell()), 100);
	EXPECT_EQ(phantom->getPhantomIntegrity(), 260);
	const auto preview = battle()->getSpellEffectValue(phantomArmySpell().toSpell(), attackerSideHero,
		spells::Mode::HERO, source->getPosition());
	ASSERT_NE(preview, nullptr);
	EXPECT_EQ(preview->hpDelta, 260);
}

TEST_F(NewHorizonsPhantomArmyTest, SourceHealthIntegrityMayExceedNominalHealthAndInvalidProfileIsAtomic)
{
	CStack * source = nullptr;
	CStack * phantom = nullptr;
	ASSERT_TRUE(startPhantomBattle(source, phantom, 1000, true));
	ASSERT_GT(source->getAvailableHealth(), source->getTotalHealth());
	ASSERT_GT(phantom->getPhantomIntegrity(), phantom->getTotalHealth());
	auto savedState = phantom->acquireState()->save();
	auto restoredState = phantom->acquireState();
	restoredState->load(savedState);
	EXPECT_EQ(restoredState->getPhantomIntegrity(), phantom->getPhantomIntegrity());

	const auto initialStacks = battle()->battleGetStacksIf([](const CStack *) { return true; }).size();
	battle::UnitInfo invalid;
	invalid.id = battle()->nextUnitId();
	invalid.count = source->getCount();
	invalid.type = source->creatureId();
	invalid.side = BattleSide::ATTACKER;
	invalid.position = BattleHex(leftHex + 10);
	invalid.summoned = true;
	invalid.phantomDuration = newHorizonsSorcery::PHANTOM_ARMY_DURATION_ROUNDS;
	JsonNode packetData;
	invalid.save(packetData);

	// A malformed profile is rejected before the stack is attached to the battle.
	EXPECT_THROW(battle()->addUnit(invalid.id, packetData), std::runtime_error);
	EXPECT_EQ(battle()->battleGetStacksIf([](const CStack *) { return true; }).size(), initialStacks);
	EXPECT_EQ(battle()->getStack(invalid.id), nullptr);

	int32_t index = 0;
	for(const auto duration : {-1, 0,
		newHorizonsSorcery::PHANTOM_ARMY_MAX_DURATION_ROUNDS + 1})
	{
		battle::UnitInfo invalidDuration;
		invalidDuration.id = battle()->nextUnitId();
		invalidDuration.count = source->getCount();
		invalidDuration.type = source->creatureId();
		invalidDuration.side = BattleSide::ATTACKER;
		invalidDuration.position = BattleHex(leftHex + 11 + index++);
		invalidDuration.summoned = true;
		invalidDuration.phantomIntegrity = 1;
		invalidDuration.phantomDuration = duration;
		JsonNode invalidPacketData;
		invalidDuration.save(invalidPacketData);

		EXPECT_THROW(battle()->addUnit(invalidDuration.id, invalidPacketData), std::runtime_error);
		EXPECT_EQ(battle()->battleGetStacksIf([](const CStack *) { return true; }).size(), initialStacks);
		EXPECT_EQ(battle()->getStack(invalidDuration.id), nullptr);
	}
}

TEST_F(NewHorizonsPhantomArmyTest, ExtendSpellPreservesAppliedPhantomLifetimeThroughStateAndExpiry)
{
	startCombatBeforeCast = true;
	CStack * source = nullptr;
	CStack * phantom = nullptr;
	ASSERT_TRUE(startPhantomBattle(source, phantom, 1000, false, false, 100, 0, true));
	ASSERT_NE(source, nullptr);
	ASSERT_NE(phantom, nullptr);
	ASSERT_TRUE(attackerSideHero->hasActivePerk(
		"new-horizons:spellcraft", "new-horizons:spellcraft.extendSpell"));
	ASSERT_EQ(battle()->getRound(), 1);

	// Extend Spell adds one round to the ordinary two-round Phantom lifetime.
	constexpr int expectedDuration = newHorizonsSorcery::PHANTOM_ARMY_DURATION_ROUNDS + 1;
	static_assert(expectedDuration <= newHorizonsSorcery::PHANTOM_ARMY_MAX_DURATION_ROUNDS);
	const auto initialState = phantom->acquireState()->save();
	ASSERT_TRUE(initialState["state"]["phantomRoundsRemaining"].isNumber());
	EXPECT_EQ(initialState["state"]["phantomRoundsRemaining"].Integer(),
		expectedDuration);

	auto restored = phantom->acquireState();
	restored->load(initialState);
	EXPECT_EQ(restored->save()["state"]["phantomRoundsRemaining"].Integer(),
		expectedDuration);

	auto invalidSavedState = initialState;
	invalidSavedState["state"]["phantomRoundsRemaining"].Integer() =
		newHorizonsSorcery::PHANTOM_ARMY_MAX_DURATION_ROUNDS + 1;
	auto invalidRestored = phantom->acquireState();
	EXPECT_THROW(invalidRestored->load(invalidSavedState), std::runtime_error);

	const auto phantomId = phantom->unitId();
	endRound();
	ASSERT_NE(battle()->getStack(phantomId), nullptr);
	EXPECT_TRUE(battle()->getStack(phantomId)->alive());
	endRound();
	ASSERT_NE(battle()->getStack(phantomId), nullptr);
	EXPECT_TRUE(battle()->getStack(phantomId)->alive());
	endRound();
	EXPECT_EQ(battle()->getStack(phantomId), nullptr);
}

TEST_F(NewHorizonsPhantomArmyTest, IllusionistBoostsCappedIntegrityByTwentyFivePercent)
{
	CStack * source = nullptr;
	CStack * phantom = nullptr;
	ASSERT_TRUE(startPhantomBattle(source, phantom, 309, false, true, 200,
		sourceDamageToLeaveHealth(309, 1234)));
	ASSERT_NE(source, nullptr);
	ASSERT_NE(phantom, nullptr);
	ASSERT_EQ(source->getAvailableHealth(), 1234);
	ASSERT_TRUE(attackerSideHero->hasActivePerk(
		"new-horizons:sorceryMagic", "new-horizons:sorceryMagic.illusionist"));

	const auto spell = phantomArmySpell();
	const auto spellPower = attackerSideHero->getEffectPower(spell.toSpell());
	ASSERT_EQ(newHorizonsSorcery::phantomArmyIntegrityBasisPoints(spellPower), 4000);
	ASSERT_EQ(newHorizonsSorcery::phantomArmyIntegrityBasisPoints(spellPower, true), 5000);
	const auto baseIntegrity = newHorizonsSorcery::phantomArmyIntegrity(source->getAvailableHealth(), spellPower);
	const auto expectedIntegrity = newHorizonsSorcery::phantomArmyIntegrity(
		source->getAvailableHealth(), spellPower, true);
	EXPECT_EQ(baseIntegrity, 493);
	EXPECT_EQ(expectedIntegrity, 617);
	EXPECT_EQ(expectedIntegrity, source->getAvailableHealth() * 5000 / 10000);
	EXPECT_EQ(phantom->getPhantomIntegrity(), expectedIntegrity * resistance::summonHealthFactor(battle()->getMagicRules()));
}

TEST_F(NewHorizonsPhantomArmyTest, IllusionistIntegrityUsesOneExactFloorForNonRoundHealth)
{
	CStack * source = nullptr;
	CStack * phantom = nullptr;
	ASSERT_TRUE(startPhantomBattle(source, phantom, 323, false, true, 0,
		sourceDamageToLeaveHealth(323, 1292)));
	ASSERT_NE(source, nullptr);
	ASSERT_NE(phantom, nullptr);
	ASSERT_EQ(source->getAvailableHealth(), 1292);

	const auto expectedIntegrity = newHorizonsSorcery::phantomArmyIntegrity(1292, 0, true);
	EXPECT_EQ(expectedIntegrity, 323);
	EXPECT_EQ(phantom->getPhantomIntegrity(), expectedIntegrity * resistance::summonHealthFactor(battle()->getMagicRules()));
}



TEST_F(NewHorizonsPhantomArmyTest, AttackPreviewAndAppliedHitUseThePhysicalDamageSplitOnce)
{
	// The oversized stack must deliver a lethal physical hit through the Integrity reduction.
	withoutLeadership = true;
	CStack * source = nullptr;
	CStack * phantom = nullptr;
	ASSERT_TRUE(startPhantomBattle(source, phantom));
	auto * attacker = addStack(BattleSide::DEFENDER, creatureByName("core:pikeman"), BattleHex(rightHex + 4), 100);
	ASSERT_NE(attacker, nullptr);

	BattleAttackInfo physical(attacker, phantom, 0, false);
	BattleAttackInfo magical = physical;
	magical.physicalDamage = false;
	const auto physicalRange = battle()->calculateDmgRange(physical).damage;
	const auto magicalRange = battle()->calculateDmgRange(magical).damage;
	ASSERT_GT(physicalRange.max, 0);
	// Phantom Form gives 50 Melee and Ranged Resistance; magical damage counts twice.
	EXPECT_NEAR(magicalRange.max, physicalRange.max * 4, 4);

	// A lethal forecast must count the complete copied stack as casualties; ordinary
	// per-creature HP prediction would otherwise report no kills for Integrity damage.
	auto * overwhelmingAttacker = addStack(BattleSide::DEFENDER,
		creatureByName("core:pikeman"), BattleHex(rightHex + 6), 100000);
	BattleAttackInfo lethalPreview(overwhelmingAttacker, phantom, 0, false);
	const auto lethalEstimate = battle()->calculateDmgRange(lethalPreview);
	ASSERT_GE(lethalEstimate.damage.min, phantom->getPhantomIntegrity());
	EXPECT_EQ(lethalEstimate.kills.min, source->getCount());
	EXPECT_EQ(lethalEstimate.kills.max, source->getCount());

	const auto integrityBefore = phantom->getPhantomIntegrity();
	BattleStackAttacked hit;
	hit.stackAttacked = phantom->unitId();
	hit.damageAmount = physicalRange.max;
	phantom->prepareAttacked(hit, gameHandler->getRandomGenerator());
	ASSERT_EQ(hit.killedAmount, 0);
	EXPECT_EQ(hit.damageAmount, physicalRange.max);

	StacksInjured injury;
	injury.battleID = BattleID(0);
	injury.stacks.push_back(std::move(hit));
	gameHandler->sendAndApply(injury);
	EXPECT_EQ(phantom->getPhantomIntegrity(), integrityBefore - physicalRange.max);
	EXPECT_EQ(phantom->getCount(), source->getCount());
}

TEST_F(NewHorizonsPhantomArmyTest, MagicalSpellAndPositiveFireShieldDamageDoubleIntegrityLoss)
{
	CStack * source = nullptr;
	CStack * phantom = nullptr;
	ASSERT_TRUE(startPhantomBattle(source, phantom));

	giveArtifact(defenderSideHero, ArtifactID::SPELLBOOK, ArtifactPosition::SPELLBOOK);
	defenderSideHero->addSpellToSpellbook(SpellID::MAGIC_ARROW);
	setTestSpellPointTotal(defenderSideHero, 9999);
	const auto copiedCount = source->getCount();
	const auto sourceHealthBefore = source->getAvailableHealth();
	const auto integrityBefore = phantom->getPhantomIntegrity();
	// Compare two real casts against the original copied stack and its phantom.
	// This deliberately uses the live saved Magic Arrow formula instead of the
	// legacy CSpell calculation, then verifies the Phantom-only damage multiplier.
	ASSERT_TRUE(castOn(defenderSideHero, SpellID::MAGIC_ARROW, source));
	const auto normalCasts = server.castsOf(SpellID::MAGIC_ARROW);
	ASSERT_EQ(normalCasts.size(), 1u);
	ASSERT_GT(normalCasts.back().damage, 0);
	EXPECT_EQ(source->getAvailableHealth(), sourceHealthBefore - normalCasts.back().damage);

	// The ordinary Hero Action is one per round. The next transition leaves
	// one round of Phantom Army duration and permits the matching second cast.
	battle()->nextRound();
	ASSERT_TRUE(castOn(defenderSideHero, SpellID::MAGIC_ARROW, phantom));
	const auto casts = server.castsOf(SpellID::MAGIC_ARROW);
	ASSERT_EQ(casts.size(), 2u);
	EXPECT_EQ(casts.back().damage, normalCasts.back().damage * 2);
	EXPECT_EQ(phantom->getPhantomIntegrity(), integrityBefore - casts.back().damage);
	EXPECT_EQ(phantom->getCount(), copiedCount);

	// Fire Shield is a positive timed spell (isDamage() is false) but its
	// adjustDamage path still applies the magical Phantom multiplier.
	const CSpell * fireShield = SpellID(SpellID::FIRE_SHIELD).toSpell();
	const auto reflectedToPhantom = fireShield->adjustRawDamage(source, phantom, 100);
	const auto reflectedToNormalStack = fireShield->adjustRawDamage(source, source, 100);
	EXPECT_EQ(reflectedToPhantom, reflectedToNormalStack * 2);
}

TEST_F(NewHorizonsPhantomArmyTest, PhantomExpiresAfterTwoRoundsAndLethalHitHasNoRebirthOrRemains)
{
	CStack * source = nullptr;
	CStack * phantom = nullptr;
	ASSERT_TRUE(startPhantomBattle(source, phantom));
	const uint32_t phantomId = phantom->unitId();
	const auto initialCount = phantom->getCount();
	const auto integrityBefore = phantom->getPhantomIntegrity();

	// Give the copied creature Rebirth so the lethal path proves the phantom
	// profile blocks conversion back into a permanent stack.
	phantom->addNewBonus(std::make_shared<Bonus>(
		BonusDuration::PERMANENT, BonusType::REBIRTH, BonusSource::CREATURE_ABILITY, 100, BonusSourceID()));

	BattleStackAttacked lethal;
	lethal.stackAttacked = phantomId;
	lethal.damageAmount = integrityBefore;
	phantom->prepareAttacked(lethal, gameHandler->getRandomGenerator());
	EXPECT_EQ(lethal.damageAmount, integrityBefore);
	EXPECT_EQ(lethal.killedAmount, initialCount);
	EXPECT_TRUE(lethal.killed());
	EXPECT_FALSE(lethal.willRebirth());

	StacksInjured injury;
	injury.battleID = BattleID(0);
	injury.stacks.push_back(std::move(lethal));
	gameHandler->sendAndApply(injury);
	EXPECT_EQ(phantom->getCount(), 0);
	EXPECT_EQ(phantom->getPhantomIntegrity(), 0);
	EXPECT_EQ(phantom->getAvailableHealth(), 0);
	EXPECT_TRUE(phantom->summoned);
}


TEST_F(NewHorizonsPhantomArmyTest, ExpiryRemovesPhantomAfterTwoFullBattleRounds)
{
	startCombatBeforeCast = true;
	CStack * source = nullptr;
	CStack * expiring = nullptr;
	ASSERT_TRUE(startPhantomBattle(source, expiring));
	const uint32_t expiringId = expiring->unitId();
	ASSERT_EQ(battle()->getRound(), 1);
	ASSERT_TRUE(battle()->getStack(expiringId)->alive());
	endRound();
	ASSERT_NE(battle()->getStack(expiringId), nullptr);
	EXPECT_TRUE(battle()->getStack(expiringId)->alive());
	endRound();
	EXPECT_EQ(battle()->getStack(expiringId), nullptr);
}

TEST_F(NewHorizonsPhantomArmyTest, ExtendedPositiveTimersAreAdmittedAndRoundTripWithoutTheRetiredFourRoundCap)
{
	CStack * source = nullptr;
	CStack * phantom = nullptr;
	ASSERT_TRUE(startPhantomBattle(source, phantom, 1000));
	for(const int duration : {1, 5, 7, 1000})
	{
		battle::UnitInfo info;
		info.id = battle()->nextUnitId();
		info.type = source->creatureId();
		info.count = 10;
		info.side = BattleSide::ATTACKER;
		info.position = battle()->getAvailableHex(source->unitType(), info.side);
		ASSERT_TRUE(info.position.isValid());
		info.summoned = true;
		info.phantomIntegrity = 1;
		info.phantomDuration = duration;
		JsonNode data;
		info.save(data);
		ASSERT_NO_THROW(battle()->addUnit(info.id, data));
		const auto * created = battle()->getStack(info.id, false);
		ASSERT_NE(created, nullptr);
		const auto saved = created->acquireState()->save();
		EXPECT_EQ(saved["state"]["phantomRoundsRemaining"].Integer(), duration);
		auto restored = created->acquireState();
		EXPECT_NO_THROW(restored->load(saved));
		EXPECT_EQ(restored->save()["state"]["phantomRoundsRemaining"].Integer(), duration);
	}
}
}
