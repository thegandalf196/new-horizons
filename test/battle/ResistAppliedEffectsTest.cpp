/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "ResistanceTestRules.h"

#include "../mock/BattleFake.h"
#include "../mock/mock_spells_Mechanics.h"
#include "../mock/mock_spells_Spell.h"
#include "../../lib/battle/resistance/ResistanceEffects.h"
#include "../../lib/bonuses/Bonus.h"
#include "../../lib/networkPacks/SetStackEffect.h"
#include "../../lib/spells/MagicHitForCast.h"
#include "../../lib/spells/NewHorizonsMagic.h"
#include "../../lib/spells/SpellBonusProvenance.h"

// The walker that shrinks a cast's hostile effects with Magic Resistance, on
// mocks only, so that the Windows job (which has no game data) runs it. It is
// the one place every cast's packet passes (through the provenance stamp of
// the recorder) and the previews use, so a wrong wiring here shows everywhere.

namespace
{
constexpr int32_t RESIST_EFFECTS_SLOW = 54;
constexpr int32_t RESIST_EFFECTS_BLIND = 62;

class BattleWithEffectRules : public test::battleFakes::BattleFake
{
public:
	JsonNode magicRules;
	const JsonNode & getMagicRules() const override { return magicRules; }
};

Bonus resistEffectsSlow(int32_t percent, int16_t rounds)
{
	Bonus result(BonusDuration::N_TURNS, BonusType::STACKS_INITIATIVE, BonusSource::SPELL_EFFECT, -percent,
		BonusSourceID(SpellID(RESIST_EFFECTS_SLOW)));
	result.turnsRemain = rounds;
	return result;
}

Bonus resistEffectsBlind(int16_t rounds)
{
	Bonus result(BonusDuration::N_TURNS, BonusType::NOT_ACTIVE, BonusSource::SPELL_EFFECT, 0,
		BonusSourceID(SpellID(RESIST_EFFECTS_BLIND)));
	result.turnsRemain = rounds;
	return result;
}

JsonNode resistEffectsNumericRow(std::initializer_list<const char *> types, const char * rounding)
{
	JsonNode row;
	row["kind"].String() = "numeric";
	for(const char * type : types)
		row["magnitude"].Vector().emplace_back(std::string(type));
	row["rounding"].String() = rounding;
	return row;
}
}

class ResistAppliedEffectsTest : public testing::Test
{
protected:
	testing::NiceMock<BattleWithEffectRules> battle;
	test::battleFakes::UnitsFake units;
	test::battleFakes::UnitFake * hostile = nullptr;
	test::battleFakes::UnitFake * friendly = nullptr;
	spells::EffectCast cast;

	void SetUp() override
	{
		battle.magicRules["rulesetVersion"].Integer() = newHorizonsMagic::CURRENT_RULESET_VERSION;
		resistanceRulesForTests::optIn(battle.magicRules);
		battle.magicRules["resistance"]["effects"]["core:slow"] = resistEffectsNumericRow({"STACKS_INITIATIVE", "STACKS_SPEED"}, "nearest");
		battle.magicRules["resistance"]["effects"]["core:blind"]["kind"].String() = "onOff";
		ON_CALL(battle, getSidePlayer(testing::_)).WillByDefault([](BattleSide side)
		{
			return PlayerColor(side == BattleSide::ATTACKER ? 0 : 1);
		});
		ON_CALL(battle, getUnitsIf(testing::_)).WillByDefault([this](const battle::UnitFilter & filter)
		{
			return units.getUnitsIf(filter);
		});
		friendly = &add(BattleSide::ATTACKER, 1);
		hostile = &add(BattleSide::DEFENDER, 2);
		cast.casterOwner = PlayerColor(0);
		cast.castSpell = SpellID(RESIST_EFFECTS_SLOW);
		cast.effectSpell = SpellID(RESIST_EFFECTS_SLOW);
		cast.castKey = "core:slow";
		cast.effectKey = "core:slow";
	}

	test::battleFakes::UnitFake & add(BattleSide side, uint32_t id)
	{
		auto & unit = units.add(side);
		ON_CALL(unit, unitId()).WillByDefault(testing::Return(id));
		ON_CALL(unit, alive()).WillByDefault(testing::Return(true));
		ON_CALL(unit, getPosition()).WillByDefault(testing::Return(BattleHex(id * 3, 5)));
		// Expected, so gmock never prints the returned bonuses: printing a bonus
		// needs the bonus type names, which a run without game data lacks.
		EXPECT_CALL(unit, getAllBonuses(testing::_, testing::_)).Times(testing::AnyNumber());
		// Magic Resistance 50: the older chance bonus is bridged into it under the rules.
		unit.addNewBonus(std::make_shared<Bonus>(BonusDuration::PERMANENT, BonusType::MAGIC_RESISTANCE,
			BonusSource::OTHER, 50, BonusSourceID()));
		return unit;
	}

	void useBlind()
	{
		cast.castSpell = cast.effectSpell = SpellID(RESIST_EFFECTS_BLIND);
		cast.castKey = cast.effectKey = "core:blind";
	}
};

TEST_F(ResistAppliedEffectsTest, TheHostileRecipientIsReducedAndTheFriendlyOneIsNot)
{
	ASSERT_EQ(resistance::shownMagicResistance(battle, *hostile), std::optional<int32_t>(5000));
	SetStackEffect packet;
	packet.toAdd.emplace_back(hostile->unitId(), std::vector<Bonus>{resistEffectsSlow(30, 2)});
	packet.toAdd.emplace_back(friendly->unitId(), std::vector<Bonus>{resistEffectsSlow(30, 2)});
	const auto report = spells::resistAppliedEffects(battle, cast, packet);
	EXPECT_EQ(report.reduced, 1);
	EXPECT_TRUE(report.missingRows.empty());
	// Slow 30 at Magic Resistance 50 is 15; the rounds of a numeric effect are kept.
	EXPECT_EQ(packet.toAdd[0].second[0].val, -15);
	EXPECT_EQ(packet.toAdd[0].second[0].turnsRemain, 2);
	EXPECT_EQ(packet.toAdd[1].second[0].val, -30);
}

TEST_F(ResistAppliedEffectsTest, ToUpdateIsReducedLikeToAdd)
{
	useBlind();
	SetStackEffect packet;
	packet.toUpdate.emplace_back(hostile->unitId(), std::vector<Bonus>{resistEffectsBlind(3)});
	EXPECT_EQ(spells::resistAppliedEffects(battle, cast, packet).reduced, 1);
	// On/off: max(1, ceil(3 x 0.5)) rounds; the value is kept.
	EXPECT_EQ(packet.toUpdate[0].second[0].turnsRemain, 2);
	EXPECT_EQ(packet.toUpdate[0].second[0].val, 0);
}

TEST_F(ResistAppliedEffectsTest, TheOrbLeavesStrengthAndDurationWhole)
{
	hostile->addNewBonus(std::make_shared<Bonus>(BonusDuration::PERMANENT, BonusType::NEGATE_ALL_NATURAL_IMMUNITIES,
		BonusSource::OTHER, 0, BonusSourceID(), BonusCustomSubtype::immunityBattleWide));
	SetStackEffect packet;
	packet.toAdd.emplace_back(hostile->unitId(), std::vector<Bonus>{resistEffectsSlow(30, 2)});
	EXPECT_EQ(spells::resistAppliedEffects(battle, cast, packet).reduced, 0);
	EXPECT_EQ(packet.toAdd[0].second[0].val, -30);
	useBlind();
	SetStackEffect blind;
	blind.toAdd.emplace_back(hostile->unitId(), std::vector<Bonus>{resistEffectsBlind(3)});
	spells::resistAppliedEffects(battle, cast, blind);
	EXPECT_EQ(blind.toAdd[0].second[0].turnsRemain, 3);
}

TEST_F(ResistAppliedEffectsTest, AnEffectWithoutARowShortensLikeAnOnOffOne)
{
	battle.magicRules["resistance"]["effects"].Struct().erase("core:slow");
	auto second = &add(BattleSide::DEFENDER, 3);
	auto battleLong = resistEffectsSlow(30, 0);
	battleLong.duration = BonusDuration::ONE_BATTLE;
	SetStackEffect packet;
	packet.toAdd.emplace_back(hostile->unitId(), std::vector<Bonus>{resistEffectsSlow(30, 3)});
	packet.toAdd.emplace_back(second->unitId(), std::vector<Bonus>{resistEffectsSlow(30, 3), battleLong});
	const auto report = spells::resistAppliedEffects(battle, cast, packet);
	EXPECT_EQ(report.reduced, 2);
	EXPECT_EQ(report.missingRows, std::vector<std::string>{"core:slow"});
	// Three rounds at Magic Resistance 50 keep two, minimum one; the value is kept.
	EXPECT_EQ(packet.toAdd[0].second[0].turnsRemain, 2);
	EXPECT_EQ(packet.toAdd[0].second[0].val, -30);
	EXPECT_EQ(packet.toAdd[1].second[0].turnsRemain, 2);
	// Nothing to shorten in an effect without rounds.
	EXPECT_EQ(packet.toAdd[1].second[1].val, -30);
}

TEST_F(ResistAppliedEffectsTest, WithoutTheBlockThePacketIsUntouched)
{
	battle.magicRules.Struct().erase("resistance");
	SetStackEffect packet;
	packet.toAdd.emplace_back(hostile->unitId(), std::vector<Bonus>{resistEffectsSlow(30, 2)});
	const auto report = spells::resistAppliedEffects(battle, cast, packet);
	EXPECT_EQ(report.reduced, 0);
	EXPECT_TRUE(report.missingRows.empty());
	EXPECT_EQ(packet.toAdd[0].second[0].val, -30);
	EXPECT_EQ(packet.toAdd[0].second[0].turnsRemain, 2);
}

TEST_F(ResistAppliedEffectsTest, ABeneficialOrNonMagicalCastIsNeverReduced)
{
	SetStackEffect packet;
	packet.toAdd.emplace_back(hostile->unitId(), std::vector<Bonus>{resistEffectsSlow(30, 2)});
	cast.beneficial = true;
	spells::resistAppliedEffects(battle, cast, packet);
	EXPECT_EQ(packet.toAdd[0].second[0].val, -30);
	cast.beneficial = false;
	cast.magical = false;
	spells::resistAppliedEffects(battle, cast, packet);
	EXPECT_EQ(packet.toAdd[0].second[0].val, -30);
}

TEST_F(ResistAppliedEffectsTest, PreciseCastingAndTheInsistentFloorDoNotAdd)
{
	// Precise Casting: 50 - 20 = 30 points, Slow 30 keeps 21.
	cast.penetrationBasisPoints = 2000;
	SetStackEffect precise;
	precise.toAdd.emplace_back(hostile->unitId(), std::vector<Bonus>{resistEffectsSlow(30, 2)});
	spells::resistAppliedEffects(battle, cast, precise);
	EXPECT_EQ(precise.toAdd[0].second[0].val, -21);
	// Expert Insistent Formula keeps 85%: 25.5 rounds to 26, better than 21; they do not add.
	cast.floorPercent = 85;
	SetStackEffect both;
	both.toAdd.emplace_back(hostile->unitId(), std::vector<Bonus>{resistEffectsSlow(30, 2)});
	spells::resistAppliedEffects(battle, cast, both);
	EXPECT_EQ(both.toAdd[0].second[0].val, -26);
}

TEST_F(ResistAppliedEffectsTest, AStatusRowClassesABonusByItsRuntimeIdentity)
{
	battle.magicRules["resistance"]["effects"]["status:frostMantleChill"] = resistEffectsNumericRow({"STACKS_INITIATIVE"}, "nearest");
	auto chill = resistEffectsSlow(20, 1);
	chill.source = BonusSource::SPELL_EFFECT;
	chill.sid = BonusSourceID(SpellID(RESIST_EFFECTS_SLOW));
	chill.stacking = "new-horizons:frostMantle.chill";
	SetStackEffect packet;
	packet.toAdd.emplace_back(hostile->unitId(), std::vector<Bonus>{chill});
	spells::resistAppliedEffects(battle, cast, packet);
	EXPECT_EQ(packet.toAdd[0].second[0].val, -10);
}

TEST_F(ResistAppliedEffectsTest, TheRecordersStampResistsTheCastsPacket)
{
	// Every cast's packet is stamped before it is applied; the stamp is where
	// its hostile effects meet Magic Resistance, so a recorder cannot skip it.
	testing::NiceMock<spells::SpellMock> slow;
	ON_CALL(slow, getJsonKey()).WillByDefault(testing::Return("core:slow"));
	ON_CALL(slow, isMagical()).WillByDefault(testing::Return(true));
	testing::NiceMock<spells::MechanicsMock> mechanics;
	ON_CALL(mechanics, getSpellId()).WillByDefault(testing::Return(SpellID(RESIST_EFFECTS_SLOW)));
	ON_CALL(mechanics, getSpell()).WillByDefault(testing::Return(&slow));
	SetStackEffect packet;
	packet.toAdd.emplace_back(hostile->unitId(), std::vector<Bonus>{resistEffectsSlow(30, 2)});
	packet.toAdd.emplace_back(friendly->unitId(), std::vector<Bonus>{resistEffectsSlow(30, 2)});
	spells::stampSpellEffectOrigins(mechanics, battle, PlayerColor(0), SpellID(RESIST_EFFECTS_SLOW),
		SpellID(RESIST_EFFECTS_SLOW), packet);
	EXPECT_EQ(packet.toAdd[0].second[0].spellCasterOwner, PlayerColor(0));
	EXPECT_EQ(packet.toAdd[0].second[0].val, -15);
	EXPECT_EQ(packet.toAdd[1].second[0].val, -30);
}

TEST_F(ResistAppliedEffectsTest, AMarkMeetsTheTargetsMagicResistanceOnceAndOnlyAnEnemys)
{
	battle.magicRules["resistance"]["effects"]["status:spellshock"] = resistEffectsNumericRow({"NONE"}, "nearest");
	battle.magicRules["resistance"]["effects"]["status:shadowHex"] = resistEffectsNumericRow({"NONE"}, "nearest");
	// Spellshock 10 at Magic Resistance 50 is 5; Shadow Hex 15 is 7.5, rounded to 8.
	EXPECT_EQ(spells::resistedMarkPercent(battle, *hostile, PlayerColor(0), "spellshock", 10), 5);
	EXPECT_EQ(spells::resistedMarkPercent(battle, *hostile, PlayerColor(0), "shadowHex", 15), 8);
	EXPECT_EQ(spells::resistedMarkPercent(battle, *friendly, PlayerColor(0), "spellshock", 10), 10);
	// A mark without a row lands whole.
	EXPECT_EQ(spells::resistedMarkPercent(battle, *hostile, PlayerColor(0), "warcastOpening", 20), 20);
	battle.magicRules.Struct().erase("resistance");
	EXPECT_EQ(spells::resistedMarkPercent(battle, *hostile, PlayerColor(0), "spellshock", 10), 10);
}

TEST_F(ResistAppliedEffectsTest, AStoredEffectAPacketCarriesAgainIsNotShrunkAgain)
{
	// The unit holds the Slow that landed at 15; a packet publishing it again
	// leaves it, a fresh Slow 30 meets Magic Resistance once.
	hostile->addNewBonus(std::make_shared<Bonus>(resistEffectsSlow(15, 2)));
	SetStackEffect packet;
	packet.toUpdate.emplace_back(hostile->unitId(), std::vector<Bonus>{resistEffectsSlow(15, 2)});
	packet.toAdd.emplace_back(hostile->unitId(), std::vector<Bonus>{resistEffectsSlow(30, 2)});
	EXPECT_EQ(spells::resistAppliedEffects(battle, cast, packet).reduced, 1);
	EXPECT_EQ(packet.toUpdate[0].second[0].val, -15);
	EXPECT_EQ(packet.toAdd[0].second[0].val, -15);
}

TEST_F(ResistAppliedEffectsTest, AnEffectOfAnotherSpellInThePacketIsLeftAlone)
{
	// A Blind cast whose packet also carries a Slow the unit holds from another cast.
	useBlind();
	SetStackEffect packet;
	packet.toAdd.emplace_back(hostile->unitId(), std::vector<Bonus>{resistEffectsBlind(3), resistEffectsSlow(30, 2)});
	EXPECT_EQ(spells::resistAppliedEffects(battle, cast, packet).reduced, 1);
	EXPECT_EQ(packet.toAdd[0].second[0].turnsRemain, 2);
	EXPECT_EQ(packet.toAdd[0].second[1].val, -30);
	EXPECT_EQ(packet.toAdd[0].second[1].turnsRemain, 2);
}

TEST_F(ResistAppliedEffectsTest, ACasterThatCannotBeNamedMeetsMagicResistanceWithoutPerks)
{
	cast.casterOwner = PlayerColor::CANNOT_DETERMINE;
	SetStackEffect packet;
	packet.toAdd.emplace_back(hostile->unitId(), std::vector<Bonus>{resistEffectsSlow(30, 2)});
	packet.toAdd.emplace_back(friendly->unitId(), std::vector<Bonus>{resistEffectsSlow(30, 2)});
	spells::resistAppliedEffects(battle, cast, packet);
	EXPECT_EQ(packet.toAdd[0].second[0].val, -15);
	EXPECT_EQ(packet.toAdd[1].second[0].val, -15);
	// Through the stamp: nothing is stamped, the effect still shrinks, no perks.
	testing::NiceMock<spells::SpellMock> slow;
	ON_CALL(slow, getJsonKey()).WillByDefault(testing::Return("core:slow"));
	ON_CALL(slow, isMagical()).WillByDefault(testing::Return(true));
	testing::NiceMock<spells::MechanicsMock> mechanics;
	ON_CALL(mechanics, getSpellId()).WillByDefault(testing::Return(SpellID(RESIST_EFFECTS_SLOW)));
	ON_CALL(mechanics, getSpell()).WillByDefault(testing::Return(&slow));
	const auto terms = spells::effectCastFor(mechanics, battle, PlayerColor::CANNOT_DETERMINE,
		SpellID(RESIST_EFFECTS_SLOW), SpellID(RESIST_EFFECTS_SLOW));
	EXPECT_EQ(terms.penetrationBasisPoints, 0);
	EXPECT_EQ(terms.floorPercent, 0);
	SetStackEffect stamped;
	stamped.toAdd.emplace_back(friendly->unitId(), std::vector<Bonus>{resistEffectsSlow(30, 2)});
	spells::stampSpellEffectOrigins(mechanics, battle, PlayerColor::CANNOT_DETERMINE, SpellID(RESIST_EFFECTS_SLOW),
		SpellID(RESIST_EFFECTS_SLOW), stamped);
	EXPECT_EQ(stamped.toAdd[0].second[0].val, -15);
	EXPECT_EQ(stamped.toAdd[0].second[0].spellCasterOwner, PlayerColor::CANNOT_DETERMINE);
}

TEST_F(ResistAppliedEffectsTest, TheInsistentFloorHoldsAfterRounding)
{
	// Floor 85 at Magic Resistance 50: Slow 25 keeps 21.25, which rounds to 21,
	// below the floor; the kept share rounds toward the caster, to 22.
	EXPECT_EQ(resistance::flooredMagnitude(-25, -21, 85), -22);
	EXPECT_EQ(resistance::flooredMagnitude(-30, -26, 85), -26);
	EXPECT_EQ(resistance::flooredMagnitude(-25, -13, 0), -13);
	cast.floorPercent = 85;
	SetStackEffect packet;
	packet.toAdd.emplace_back(hostile->unitId(), std::vector<Bonus>{resistEffectsSlow(25, 2)});
	spells::resistAppliedEffects(battle, cast, packet);
	EXPECT_EQ(packet.toAdd[0].second[0].val, -22);
}

TEST_F(ResistAppliedEffectsTest, FrailtysBonusIsLeftToItsProducer)
{
	// Frailty's addition meets Magic Resistance where its total is accumulated;
	// the bonus built from the total is not shrunk a second time.
	EXPECT_TRUE(resistance::producerResolvesRow("new-horizons:frailty"));
	battle.magicRules["resistance"]["effects"]["new-horizons:frailty"] = resistEffectsNumericRow({"PRIMARY_SKILL"}, "nearest");
	cast.castKey = cast.effectKey = "new-horizons:frailty";
	Bonus frailty(BonusDuration::ONE_BATTLE, BonusType::PRIMARY_SKILL, BonusSource::SPELL_EFFECT, -6,
		BonusSourceID(SpellID(RESIST_EFFECTS_SLOW)), BonusSubtypeID(PrimarySkill::DEFENSE));
	SetStackEffect packet;
	packet.toAdd.emplace_back(hostile->unitId(), std::vector<Bonus>{frailty});
	EXPECT_EQ(spells::resistAppliedEffects(battle, cast, packet).reduced, 0);
	EXPECT_EQ(packet.toAdd[0].second[0].val, -6);
}

TEST_F(ResistAppliedEffectsTest, AProducerResolvesRoundsAndMagnitudesLikeTheWalker)
{
	testing::NiceMock<spells::SpellMock> blind;
	ON_CALL(blind, getJsonKey()).WillByDefault(testing::Return("core:blind"));
	ON_CALL(blind, isMagical()).WillByDefault(testing::Return(true));
	testing::NiceMock<spells::MechanicsMock> mechanics;
	ON_CALL(mechanics, getSpellId()).WillByDefault(testing::Return(SpellID(RESIST_EFFECTS_BLIND)));
	ON_CALL(mechanics, getSpell()).WillByDefault(testing::Return(&blind));
	ON_CALL(mechanics, getCasterColor()).WillByDefault(testing::Return(PlayerColor(0)));
	EXPECT_EQ(spells::resistedCastRounds(mechanics, battle, *hostile, "core:blind", 3), 2);
	EXPECT_EQ(spells::resistedCastRounds(mechanics, battle, *friendly, "core:blind", 3), 3);
	// A numeric row scales a magnitude and keeps rounds; a row of the other kind does nothing.
	EXPECT_EQ(spells::resistedCastMagnitude(mechanics, battle, *hostile, "core:slow", 30), 15);
	EXPECT_EQ(spells::resistedCastRounds(mechanics, battle, *hostile, "core:slow", 3), 3);
	EXPECT_EQ(spells::resistedCastMagnitude(mechanics, battle, *hostile, "core:blind", 30), 30);
	// No row: the rounds shorten as an on/off effect.
	EXPECT_EQ(spells::resistedCastRounds(mechanics, battle, *hostile, "resistEffects:unclassed", 3), 2);
	ON_CALL(blind, isPositive()).WillByDefault(testing::Return(true));
	EXPECT_EQ(spells::resistedCastRounds(mechanics, battle, *hostile, "core:blind", 3), 3);
	battle.magicRules.Struct().erase("resistance");
	ON_CALL(blind, isPositive()).WillByDefault(testing::Return(false));
	EXPECT_EQ(spells::resistedCastRounds(mechanics, battle, *hostile, "core:blind", 3), 3);
}
