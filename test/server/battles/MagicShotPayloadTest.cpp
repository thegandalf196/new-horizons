/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "MagicShotPayloadFixture.h"
#include "../../hero/HistoricalHeroEpochFixture.h"

#include "../../../lib/battle/ArcaneInspiration.h"
#include "../../../lib/battle/NewHorizonsSylvanAmbush.h"
#include "../../../lib/battle/resistance/ResistanceAttackPreparation.h"
#include "../../../lib/battle/resistance/ResistanceMath.h"

class MagicShotPayloadTest : public MagicShotPayloadFixture
{
protected:
	bool flankRoster = false;

	void mapLoaded(CMap * map) override
	{
		MagicShotPayloadFixture::mapLoaded(map);
		if(!flankRoster)
			return;

		// Flank belongs to the eight-Order roster. Retain the Resistance block for this attack.
		const JsonNode file(JsonPath::builtin("config/newHorizonsCombatV3"));
		auto orders = file["combat"]["heroCommands"];
		orders["commandResourcePolicyVersion"].Integer() = 1;
		heroCommands::validateRules(orders);
		map->overrideGameSetting(EGameSettings::COMBAT_HERO_COMMANDS, orders);
		map->overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS,
			historicalHeroFixture::rules(ESerializationVersion::NEW_HORIZONS_HERO_LUCK));
		map->overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS_CAPABILITIES, historicalCapabilityRulesV4());
		JsonNode perks(JsonPath::builtin("test/newHorizonsHistoricalHeroLuckPerks"));
		perks["commandPolicyVersion"].Integer() = 1;
		perks.setOverrideFlag(true);
		map->overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS_PERKS, perks);
	}
};

TEST_F(MagicShotPayloadTest, ArcheryRaisesAMagicShot)
{
	ASSERT_NO_FATAL_FAILURE(world());
	ASSERT_NO_FATAL_FAILURE(field());
	target->setPosition(BattleHex(shooter->getPosition().getX() + 3, 5));
	grant(shooter, BonusType::MAGIC_SHOT, 1);
	ASSERT_NO_FATAL_FAILURE(begin());
	ASSERT_EQ(newHorizonsCombatSkills::archeryDamagePercent(attackerSideHero), 0);
	const auto untrained = shot();
	ASSERT_GT(untrained.min, 0);
	ASSERT_NO_FATAL_FAILURE(learn(attackerSideHero, "new-horizons:archery", {"targetCaller", "highArc"}));
	ASSERT_GT(newHorizonsCombatSkills::archeryDamagePercent(attackerSideHero), 0);
	const auto trained = shot();
	EXPECT_GT(trained.min, untrained.max);
	target->setPosition(BattleHex(shooter->getPosition().getX() + 6, 5));
	ASSERT_TRUE(battle()->battleHasDistancePenalty(shooter, shooter->getPosition(), target->getPosition()));
	// High Arc reduces the distance penalty to a quarter.
	EXPECT_NEAR(shot().min, trained.min * 0.75, 1.0);
	ASSERT_NO_FATAL_FAILURE(expectShots());
}

TEST_F(MagicShotPayloadTest, ARangedOrderRiderAppliesToAMagicShot)
{
	flankRoster = true;
	ASSERT_NO_FATAL_FAILURE(world());
	ASSERT_NO_FATAL_FAILURE(combinedArms());
	ASSERT_NO_FATAL_FAILURE(field("core:lich"));
	grant(shooter, BonusType::MAGIC_SHOT, 1);
	ASSERT_TRUE(shooter->hasBonusOfType(BonusType::SPELL_LIKE_ATTACK));
	ASSERT_NO_FATAL_FAILURE(begin());
	const BattleAttackInfo shotInfo(shooter, target, 0, true);
	ASSERT_TRUE(shotInfo.magicShot);
	ASSERT_FALSE(shotInfo.physicalDamage);
	ASSERT_TRUE(battle()->battleCanBeginHeroCommand(BattleSide::ATTACKER, HeroCommand::FLANK));
	const auto ordinary = battle()->calculateDmgRange(shotInfo);
	ASSERT_EQ(ordinary.attackerOrderCause, HeroCommand::NONE);
	ASSERT_TRUE(submit(BattleAction::makeTargetedHeroCommand(BattleSide::ATTACKER, HeroCommand::FLANK, target->unitId())));
	const auto ordered = battle()->calculateDmgRange(shotInfo);
	EXPECT_EQ(ordered.attackerOrderCause, HeroCommand::FLANK);
	EXPECT_GT(ordered.damage.min, ordinary.damage.max);
	ASSERT_NO_FATAL_FAILURE(expectShots());
}

TEST_F(MagicShotPayloadTest, WallAndDistancePenaltiesApplyToAMagicShot)
{
	ASSERT_NO_FATAL_FAILURE(world(true));
	const auto towns = gameState()->getPlayerState(PlayerColor(1))->getTowns();
	ASSERT_EQ(towns.size(), 1u);
	ASSERT_GT(towns.front()->fortificationsLevel().wallsHealth, 0);
	ASSERT_NO_FATAL_FAILURE(field("core:titan", BattleHex(14, 5), "core:pikeman", towns.front()));
	grant(shooter, BonusType::MAGIC_SHOT, 1);
	ASSERT_NO_FATAL_FAILURE(begin());
	const auto from = shooter->getPosition();
	const auto to = target->getPosition();
	ASSERT_TRUE(battle()->battleHasDistancePenalty(shooter, from, to));
	ASSERT_TRUE(battle()->battleHasWallPenalty(shooter, from, to));
	const auto both = shot();
	ASSERT_NO_FATAL_FAILURE(expectProjection(BattleAttackInfo(shooter, target, 0, true)));
	const auto ignoreWall = grant(shooter, BonusType::NO_WALL_PENALTY, 0);
	ASSERT_FALSE(battle()->battleHasWallPenalty(shooter, from, to));
	const auto distance = shot();
	const auto ignoreDistance = grant(shooter, BonusType::NO_DISTANCE_PENALTY, 0);
	ASSERT_FALSE(battle()->battleHasDistancePenalty(shooter, from, to));
	const auto open = shot();
	ASSERT_GT(open.min, 50);
	EXPECT_NEAR(distance.min, open.min / 2.0, 1.0);
	EXPECT_NEAR(both.min, open.min / 2.0, 1.0);
	shooter->removeBonus(ignoreDistance);
	shooter->removeBonus(ignoreWall);
	ASSERT_EQ(shot().min, both.min);
	ASSERT_NO_FATAL_FAILURE(expectShots());
}

TEST_F(MagicShotPayloadTest, AnAdjacentMagicShotTakesThePenaltyUnlessPointBlank)
{
	ASSERT_NO_FATAL_FAILURE(world());
	giveArtifact(attackerSideHero, ArtifactID(ArtifactID::decode("core:bowOfTheSharpshooter")), ArtifactPosition::MISC1);
	const std::string skill(newHorizonsArchery::SKILL);
	attackerSideHero->setSecSkillLevel(SecondarySkill(SecondarySkill::decode(skill)), MasteryLevel::BASIC, ChangeValueMode::ABSOLUTE);
	ASSERT_NO_FATAL_FAILURE(field());
	grant(shooter, BonusType::MAGIC_SHOT, 1);
	ASSERT_TRUE(shooter->hasBonusOfType(BonusType::FREE_SHOOTING));
	ASSERT_FALSE(newHorizonsArchery::hasPointBlankShot(attackerSideHero));
	ASSERT_NO_FATAL_FAILURE(begin());
	const auto open = shot();
	target->setPosition(BattleHex(leftHex - 4));
	ASSERT_TRUE(battle()->battleCanShootAction(shooter, target->getPosition()));
	ASSERT_NO_FATAL_FAILURE(expectProjection(BattleAttackInfo(shooter, target, 0, true)));
	EXPECT_NEAR(shot().min, open.min / 2.0, 1.0);
	attackerSideHero->applyPerkSelection({skill, std::string(newHorizonsArchery::POINT_BLANK_SHOT)});
	ASSERT_TRUE(newHorizonsArchery::hasPointBlankShot(attackerSideHero));
	EXPECT_EQ(shot().min, open.min);
	ASSERT_NO_FATAL_FAILURE(expectShots());
}

TEST_F(MagicShotPayloadTest, TheOrbLiftsTheHalfDamageOfAnImmuneTarget)
{
	ASSERT_NO_FATAL_FAILURE(world());
	ASSERT_NO_FATAL_FAILURE(field());
	grant(shooter, BonusType::MAGIC_SHOT, 1);
	ASSERT_NO_FATAL_FAILURE(begin());
	const auto full = shot();
	ASSERT_GT(full.min, 50);
	grant(target, BonusType::LEVEL_SPELL_IMMUNITY, 5);
	EXPECT_NEAR(shot().min, full.min / 2.0, 1.0);
	grant(target, BonusType::NEGATE_ALL_NATURAL_IMMUNITIES, 0, BonusCustomSubtype::immunityEnemyHero);
	EXPECT_NEAR(shot().min, full.min / 2.0, 1.0);
	EXPECT_EQ(resistance::magicShotShareDamage(*target, 35), 17);
	grant(target, BonusType::NEGATE_ALL_NATURAL_IMMUNITIES, 0, BonusCustomSubtype::immunityBattleWide);
	EXPECT_EQ(shot().min, full.min);
	EXPECT_EQ(resistance::magicShotShareDamage(*target, 35), 35);
	ASSERT_NO_FATAL_FAILURE(expectShots());
	grant(target, BonusType::MAGICAL_DAMAGE_IMMUNITY, 1);
	EXPECT_EQ(shot().max, 0);
	EXPECT_EQ(resistance::magicShotShareDamage(*target, 35), 0);
}

TEST_F(MagicShotPayloadTest, StartleHalvesABearersCounterfire)
{
	ASSERT_NO_FATAL_FAILURE(world());
	ASSERT_NO_FATAL_FAILURE(learn(attackerSideHero, "new-horizons:sylvanLuck", {"elvenPrecision", "startle"}));
	ASSERT_NO_FATAL_FAILURE(learn(defenderSideHero, "new-horizons:archery", {"counterfire"}));
	// The first shot wounds a Titan without killing it, so both forecasts use the same count.
	ASSERT_NO_FATAL_FAILURE(field("core:archer", BattleHex(11, 5), "core:titan", nullptr, 25, 5));
	grant(target, BonusType::MAGIC_SHOT, 1);
	grant(shooter, BonusType::STACK_HEALTH, 100);
	ASSERT_NO_FATAL_FAILURE(begin());
	BattleAttackInfo ordinary(target, shooter, 0, true);
	ASSERT_TRUE(ordinary.magicShot);
	ordinary.retaliation = true;
	ordinary.archeryRangedDamageMultiplierPercent = newHorizonsArchery::COUNTERFIRE_DAMAGE_PERCENT;
	const auto full = battle()->calculateDmgRange(ordinary).damage;
	ASSERT_GT(full.min, 20);
	ASSERT_TRUE(submit(BattleAction::makeWait(shooter)));
	ASSERT_TRUE(shooter->sylvanAmbush.concealed);
	ASSERT_EQ(battle()->battleActiveUnit(), target);
	ASSERT_TRUE(submit(BattleAction::makeMove(target, BattleHex(9, 5)), PlayerColor(1)));
	ASSERT_EQ(battle()->battleActiveUnit(), shooter);
	ASSERT_TRUE(newHorizonsSylvanAmbush::ambushStrike(*battle(), BattleAttackInfo(shooter, target, 0, true)));
	BattleAttackInfo answer(target, shooter, 0, true);
	answer.retaliation = true;
	answer.archeryRangedDamageMultiplierPercent = newHorizonsArchery::COUNTERFIRE_DAMAGE_PERCENT;
	ASSERT_TRUE(newHorizonsSylvanAmbush::startled(*battle(), answer));
	const auto forecast = battle()->calculateDmgRange(answer).damage;
	EXPECT_NEAR(forecast.min, full.min / 2.0, 1.0);
	ASSERT_EQ(forecast.min, forecast.max);
	// Counterfire belongs to one hero and Startle to the other.
	ASSERT_NO_FATAL_FAILURE(expectProjection(answer, true));
	ASSERT_TRUE(submit(BattleAction::makeShotAttack(shooter, target)));
	ASSERT_EQ(target->getCount(), 5);
	ASSERT_EQ(server.attacks.size(), 2u);
	const auto & counter = server.attacks.back();
	EXPECT_TRUE(counter.counter());
	EXPECT_TRUE(counter.shot());
	EXPECT_EQ(counter.stackAttacking, target->unitId());
	ASSERT_EQ(counter.bsa.size(), 1u);
	EXPECT_EQ(counter.bsa.front().stackAttacked, shooter->unitId());
	EXPECT_EQ(counter.bsa.front().damageKind, battle::DamageKind::MAGIC);
	EXPECT_EQ(counter.bsa.front().damageAmount, forecast.min);
}

TEST_F(MagicShotPayloadTest, EachShotOfATwoShotBearerIsAMagicShot)
{
	ASSERT_NO_FATAL_FAILURE(world());
	ASSERT_NO_FATAL_FAILURE(field("core:marksman"));
	grant(shooter, BonusType::MAGIC_SHOT, 1);
	ASSERT_NO_FATAL_FAILURE(begin());
	ASSERT_EQ(shooter->getTotalAttacks(true), 2);
	const auto full = shot();
	grant(target, BonusType::RESISTANCE, 4000, resistance::subtypeFor(resistance::Kind::MAGIC));
	EXPECT_EQ(shot().min, resistance::applyToDamage(full.min, 4000));
	ASSERT_NO_FATAL_FAILURE(expectShots(2));
}

TEST_F(MagicShotPayloadTest, ArcaneSupremacyPiercesTenPointsThroughARealInspiration)
{
	ASSERT_NO_FATAL_FAILURE(world());
	ASSERT_NO_FATAL_FAILURE(learn(attackerSideHero, arcaneInspiration::SKILL,
		{"spellward", "arcaneBulwark", "arcaneSupremacy"}));
	const auto light = SecondarySkill(SecondarySkill::decode("new-horizons:lightMagic"));
	ASSERT_TRUE(light.hasValue());
	attackerSideHero->setSecSkillLevel(light, MasteryLevel::BASIC, ChangeValueMode::ABSOLUTE);
	attackerSideHero->setPrimarySkill(PrimarySkill::SPELL_POWER, 100, ChangeValueMode::ABSOLUTE);
	attackerSideHero->setPrimarySkill(PrimarySkill::KNOWLEDGE, 100, ChangeValueMode::ABSOLUTE);
	giveArtifact(attackerSideHero, ArtifactID::SPELLBOOK, ArtifactPosition::SPELLBOOK);
	attackerSideHero->addSpellToSpellbook(SpellID::BLESS);
	setTestSpellPointTotal(attackerSideHero, 100);
	ASSERT_NO_FATAL_FAILURE(field());
	grant(shooter, BonusType::MAGIC_SHOT, 1);
	ASSERT_NO_FATAL_FAILURE(begin());
	ASSERT_EQ(arcaneInspiration::activeProfile(*shooter, PlayerColor(0)).corePercent, 0);
	const BattleAttackInfo attackInfo(shooter, target, 0, true);
	auto protection = std::make_shared<Bonus>(BonusDuration::ONE_BATTLE, BonusType::RESISTANCE,
		BonusSource::OTHER, 5000, BonusSourceID(), resistance::subtypeFor(resistance::Kind::MAGIC));
	target->addNewBonus(protection);
	const auto before = resistance::forMagicalAttack(*battle(), attackInfo);
	ASSERT_TRUE(before);
	EXPECT_EQ(before->usedBasisPoints, 5000);
	BattleAction cast;
	cast.actionType = EActionType::HERO_SPELL;
	cast.side = BattleSide::ATTACKER;
	cast.spell = SpellID::BLESS;
	cast.aimToUnit(shooter);
	ASSERT_TRUE(submit(cast));
	ASSERT_EQ(server.castsOf(SpellID(SpellID::BLESS)).size(), 1u);
	const auto profile = arcaneInspiration::activeProfile(*shooter, PlayerColor(0));
	ASSERT_EQ(profile.corePercent, 15);
	ASSERT_NE(profile.riders & arcaneInspiration::SUPREMACY, 0u);
	const auto after = resistance::forMagicalAttack(*battle(), attackInfo);
	ASSERT_TRUE(after);
	EXPECT_EQ(after->usedBasisPoints, 4000);
	target->removeBonus(protection);
	const auto open = shot();
	target->addNewBonus(protection);
	EXPECT_EQ(shot().min, resistance::applyToDamage(open.min, 4000));
	ASSERT_NO_FATAL_FAILURE(expectShots());
}
