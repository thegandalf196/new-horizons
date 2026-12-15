/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "HeroCommandFixture.h"
#include "../../battle/ResistanceTestRules.h"

#include "../../../AI/BattleAI/HypotheticBattle.h"
#include "../../../lib/GameConstants.h"
#include "../../../lib/battle/ArcaneInspiration.h"
#include "../../../lib/battle/CPlayerBattleCallback.h"
#include "../../../lib/battle/NewHorizonsDebuffStatuses.h"
#include "../../../lib/battle/NewHorizonsFactionSpellDamage.h"
#include "../../../lib/battle/NewHorizonsWarcast.h"
#include "../../../lib/battle/resistance/ResistanceMath.h"
#include "../../../lib/battle/resistance/ResistanceRulesBlock.h"
#include "../../../lib/bonuses/Bonus.h"
#include "../../../lib/bonuses/BonusList.h"
#include "../../../lib/gameState/CGameState.h"
#include "../../../lib/mapping/CMap.h"
#include "../../../lib/modding/CModHandler.h"
#include "../../../lib/networkPacks/SetStackEffect.h"
#include "../../../lib/serializer/CMemorySerializer.h"
#include "../../../lib/spells/CSpell.h"
#include "../../../lib/spells/ISpellMechanics.h"
#include "../../../lib/spells/MagicHitForCast.h"
#include "../../../lib/spells/Problem.h"
#include "../../../lib/spells/NewHorizonsMagic.h"
#include "../../../lib/spells/RecipientTimedSpellEffectPreview.h"
#include "../../../lib/spells/SpellBonusProvenance.h"
#include "../../../lib/spells/effects/native/Timed.h"
#include "../../../server/CGameHandler.h"

#include <vcmi/Environment.h>

// Hostile timed effects of a real cast under the Resistance rules: what lands
// is what Magic Resistance leaves, the preview and the battle AI's copy show
// the same, and the game refuses an effect table with a gap when it starts.

namespace
{
class HostileEffectsEnvironment final : public Environment
{
	std::shared_ptr<CGameState> state;

public:
	explicit HostileEffectsEnvironment(std::shared_ptr<CGameState> state)
		: state(std::move(state))
	{}

	const Services * services() const override { return LIBRARY; }
	const BattleCb * battle(const BattleID & id) const override { return state->getBattle(id); }
	const GameCb * game() const override { return state.get(); }
};

std::shared_ptr<const Bonus> spellEffectOf(const CStack & stack, SpellID spell)
{
	return stack.getBonus(Selector::source(BonusSource::SPELL_EFFECT, BonusSourceID(spell)));
}

std::shared_ptr<const Bonus> hostileEffectOf(const CStack & stack, SpellID spell, BonusType type)
{
	return stack.getBonus(Selector::source(BonusSource::SPELL_EFFECT, BonusSourceID(spell)).And(Selector::type()(type)));
}

/// Slow's penalty: Initiative under the native rules, Speed in the older data.
bool isSlowPenalty(BonusType type)
{
	return type == BonusType::STACKS_INITIATIVE || type == BonusType::STACKS_SPEED;
}

std::shared_ptr<const Bonus> slowPenaltyOf(const CStack & stack)
{
	if(auto initiative = hostileEffectOf(stack, SpellID::SLOW, BonusType::STACKS_INITIATIVE))
		return initiative;
	return hostileEffectOf(stack, SpellID::SLOW, BonusType::STACKS_SPEED);
}
}

class ResistanceHostileEffectsTest : public HeroCommandFixture
{
protected:
	bool resistanceRules = true;
	CStack * plain = nullptr;
	CStack * resistant = nullptr;

	void SetUp() override
	{
		HeroCommandFixture::SetUp();
		if(!vstd::contains(LIBRARY->modh->getActiveMods(), GameConstants::NEW_HORIZONS_MOD_SCOPE))
			GTEST_SKIP() << "Requires the New Horizons content module";
	}

	void mapLoaded(CMap * loaded) override
	{
		HeroCommandFixture::mapLoaded(loaded);
		JsonNode rules(JsonPath::builtin("config/newHorizonsMagic"));
		if(resistanceRules)
			resistanceRulesForTests::optIn(rules);
		loaded->overrideGameSetting(EGameSettings::MAGIC_NEW_HORIZONS, rules);
	}

	void prepare(SpellID spell, int32_t resistantPercent)
	{
		startGame();
		giveArtifact(attackerSideHero, ArtifactID::SPELLBOOK, ArtifactPosition::SPELLBOOK);
		attackerSideHero->addSpellToSpellbook(spell);
		attackerSideHero->setPrimarySkill(PrimarySkill::SPELL_POWER, 10, ChangeValueMode::ABSOLUTE);
		attackerSideHero->setPrimarySkill(PrimarySkill::KNOWLEDGE, 100, ChangeValueMode::ABSOLUTE);
		setTestSpellPointTotal(attackerSideHero, 1000);
		startBattle();
		plain = addStack(BattleSide::DEFENDER, creatureByName("core:pikeman"), BattleHex(12, 3), 100);
		resistant = addStack(BattleSide::DEFENDER, creatureByName("core:pikeman"), BattleHex(12, 7), 100);
		ASSERT_NE(plain, nullptr);
		ASSERT_NE(resistant, nullptr);
		resistant->addNewBonus(std::make_shared<Bonus>(BonusDuration::PERMANENT, BonusType::MAGIC_RESISTANCE,
			BonusSource::OTHER, resistantPercent, BonusSourceID()));
		beginCombat();
	}

	/// One hero cast; the side's per-round spell record is put back after it,
	/// so one round can compare the same spell on two stacks.
	bool castAgain(SpellID spell, const CStack * target, std::optional<int32_t> rounds = std::nullopt)
	{
		const auto before = battle()->getSide(BattleSide::ATTACKER);
		const auto * entity = spell.toSpell();
		spells::BattleCast cast(battle(), attackerSideHero, spells::Mode::HERO, entity);
		if(rounds)
			cast.setEffectDuration(*rounds);
		spells::Target destination{spells::Destination(target)};
		spells::detail::ProblemImpl problem;
		const auto mechanics = entity->battleMechanics(&cast);
		if(!mechanics->canBeCast(problem) || !mechanics->canBeCastAt(destination, problem))
		{
			std::vector<std::string> reasons;
			problem.getAll(reasons);
			for(const auto & reason : reasons)
				logGlobal->error("Cast refused: %s", reason);
			return false;
		}
		cast.cast(gameHandler->spellEnv.get(), destination);
		battle()->getSide(BattleSide::ATTACKER) = before;
		return true;
	}

	void castAtBoth(SpellID spell, std::optional<int32_t> rounds = std::nullopt)
	{
		ASSERT_TRUE(castAgain(spell, plain, rounds));
		ASSERT_TRUE(castAgain(spell, resistant, rounds));
	}

	std::vector<std::byte> savedRandomizer() const
	{
		CMemorySerializer wire;
		wire.oser & *gameHandler->randomizer;
		return wire.extractBuffer();
	}
};

class ResistanceHostileEffectsWithoutTheRulesTest : public ResistanceHostileEffectsTest
{
protected:
	ResistanceHostileEffectsWithoutTheRulesTest() { resistanceRules = false; }
};

TEST_F(ResistanceHostileEffectsTest, SlowShrinksWithMagicResistanceAndKeepsItsRounds)
{
	prepare(SpellID::SLOW, 50);
	ASSERT_EQ(resistance::shownMagicResistance(*battle(), *resistant), std::optional<int32_t>(5000));
	castAtBoth(SpellID::SLOW);
	const auto whole = slowPenaltyOf(*plain);
	const auto shrunk = slowPenaltyOf(*resistant);
	ASSERT_NE(whole, nullptr);
	ASSERT_NE(shrunk, nullptr);
	ASSERT_LT(whole->val, 0);
	// Magic Resistance 50: half of the percentage, rounded to nearest; the rounds stay.
	EXPECT_EQ(shrunk->val, resistance::resistedMagnitude(whole->val, 5000, resistance::MagnitudeRounding::NEAREST));
	EXPECT_EQ(shrunk->type, whole->type);
	EXPECT_EQ(shrunk->turnsRemain, whole->turnsRemain);
	logGlobal->info("Slow under Magic Resistance 50: %d -> %d for %d rounds", whole->val, shrunk->val, shrunk->turnsRemain);
}

TEST_F(ResistanceHostileEffectsTest, AnOnOffEffectShortensWithMagicResistanceAndSurvivesASave)
{
	// Curse: an on/off row like Blind (which heroes do not cast here), lasting
	// three rounds at the basic school rank.
	prepare(SpellID::CURSE, 34);
	castAtBoth(SpellID::CURSE);
	const auto whole = spellEffectOf(*plain, SpellID::CURSE);
	const auto shrunk = spellEffectOf(*resistant, SpellID::CURSE);
	ASSERT_NE(whole, nullptr);
	ASSERT_NE(shrunk, nullptr);
	EXPECT_EQ(shrunk->turnsRemain, resistance::resistedDuration(whole->turnsRemain, 3400));
	EXPECT_EQ(shrunk->val, whole->val);
	ASSERT_EQ(whole->turnsRemain, 3);
	// Three rounds at Magic Resistance 34 keep ceil(3 x 0.66) = 2.
	EXPECT_EQ(shrunk->turnsRemain, 2);
	logGlobal->info("Curse under Magic Resistance 34: %d -> %d rounds", whole->turnsRemain, shrunk->turnsRemain);
	// Nothing recomputes the rounds when the effect is read back.
	CMemorySerializer wire;
	auto saved = *shrunk;
	wire.oser & saved;
	Bonus restored;
	wire.iser & restored;
	EXPECT_EQ(restored.turnsRemain, shrunk->turnsRemain);
	EXPECT_EQ(restored.val, shrunk->val);
}

TEST_F(ResistanceHostileEffectsTest, ABeneficialSpellIsUnchanged)
{
	startGame();
	giveArtifact(attackerSideHero, ArtifactID::SPELLBOOK, ArtifactPosition::SPELLBOOK);
	attackerSideHero->addSpellToSpellbook(SpellID::BLESS);
	attackerSideHero->setPrimarySkill(PrimarySkill::KNOWLEDGE, 100, ChangeValueMode::ABSOLUTE);
	setTestSpellPointTotal(attackerSideHero, 1000);
	startBattle();
	// Bless on the hero's own stacks: one plain, one with Magic Resistance 50.
	auto * own = addStack(BattleSide::ATTACKER, creatureByName("core:pikeman"), BattleHex(2, 3), 10);
	auto * ownResistant = addStack(BattleSide::ATTACKER, creatureByName("core:pikeman"), BattleHex(2, 7), 10);
	ASSERT_NE(addStack(BattleSide::DEFENDER, creatureByName("core:pikeman"), BattleHex(12, 5), 10), nullptr);
	ownResistant->addNewBonus(std::make_shared<Bonus>(BonusDuration::PERMANENT, BonusType::MAGIC_RESISTANCE,
		BonusSource::OTHER, 50, BonusSourceID()));
	beginCombat();
	ASSERT_TRUE(castAgain(SpellID::BLESS, own));
	ASSERT_TRUE(castAgain(SpellID::BLESS, ownResistant));
	const auto whole = spellEffectOf(*own, SpellID::BLESS);
	const auto other = spellEffectOf(*ownResistant, SpellID::BLESS);
	ASSERT_NE(whole, nullptr);
	ASSERT_NE(other, nullptr);
	EXPECT_EQ(other->type, whole->type);
	EXPECT_EQ(other->val, whole->val);
	EXPECT_EQ(other->turnsRemain, whole->turnsRemain);
}

TEST_F(ResistanceHostileEffectsTest, ThePreviewAndTheBattleAICopyShowWhatLands)
{
	prepare(SpellID::SLOW, 50);
	const auto * slow = SpellID(SpellID::SLOW).toSpell();
	auto callback = std::make_shared<CPlayerBattleCallback>(battle(), attackerSideHero->getOwner());
	HostileEffectsEnvironment environment(gameState());
	HypotheticBattle projected(&environment, callback);
	spells::BattleCast forecast(&projected, attackerSideHero, spells::Mode::HERO, slow);
	const auto mechanics = slow->battleMechanics(&forecast);
	const auto target = projected.getForUpdate(resistant->unitId());
	ASSERT_NE(target, nullptr);
	std::optional<int32_t> predicted;
	mechanics->forEachEffect([&](const spells::effects::Effect & effect)
	{
		if(const auto * timed = dynamic_cast<const spells::effects::native::Timed *>(&effect))
			if(const auto bonuses = timed->preparedRecipientBonuses(mechanics.get(), target.get()))
				for(const auto & bonus : *bonuses)
					if(isSlowPenalty(bonus.type) && bonus.val < 0)
						predicted = bonus.val;
		return false;
	});
	ASSERT_TRUE(castOn(attackerSideHero, SpellID::SLOW, resistant));
	const auto landed = slowPenaltyOf(*resistant);
	ASSERT_NE(landed, nullptr);
	ASSERT_TRUE(predicted.has_value());
	EXPECT_EQ(*predicted, landed->val);
}

TEST_F(ResistanceHostileEffectsTest, TheForgetfulnessPreviewShowsTheShortenedRounds)
{
	prepare(SpellID::FORGETFULNESS, 50);
	const auto * spell = SpellID(SpellID::FORGETFULNESS).toSpell();
	spells::BattleCast preview(battle(), attackerSideHero, spells::Mode::HERO, spell);
	const auto mechanics = spell->battleMechanics(&preview);
	const auto shown = newHorizonsMagic::recipientTimedSpellEffectPreview(*mechanics, *resistant);
	ASSERT_TRUE(castOn(attackerSideHero, SpellID::FORGETFULNESS, resistant));
	const auto landed = spellEffectOf(*resistant, SpellID::FORGETFULNESS);
	ASSERT_NE(landed, nullptr);
	ASSERT_TRUE(shown.has_value());
	ASSERT_TRUE(shown->durationRounds.has_value());
	EXPECT_EQ(*shown->durationRounds, landed->turnsRemain);
}

TEST_F(ResistanceHostileEffectsTest, TheShippedTableCoversEveryHostileTimedSpellAndAGapIsRefused)
{
	startGame();
	const auto required = newHorizonsDebuffStatuses::hostileTimedSpellKeys();
	EXPECT_TRUE(vstd::contains(required, std::string("core:slow")));
	EXPECT_TRUE(vstd::contains(required, std::string("core:blind")));
	// The game started: its captured rules hold the merged table.
	EXPECT_TRUE(gameState()->getMagicRules()["resistance"]["effects"]["core:blind"].isStruct());
	const auto installed = JsonNode(JsonPath::builtin("config/newHorizonsResistanceEffects"))["effects"];
	JsonNode complete;
	resistanceRulesForTests::optIn(complete);
	EXPECT_NO_THROW(resistance::completeCapturedEffects(complete, installed, required));
	auto gap = installed;
	gap.Struct().erase("core:blind");
	JsonNode refused;
	resistanceRulesForTests::optIn(refused);
	try
	{
		resistance::completeCapturedEffects(refused, gap, required);
		FAIL() << "a negative timed spell without a row must refuse the rules";
	}
	catch(const std::runtime_error & error)
	{
		EXPECT_NE(std::string(error.what()).find("core:blind has no row"), std::string::npos) << error.what();
	}
}

TEST_F(ResistanceHostileEffectsTest, TheFourMarksMeetMagicResistanceAndKeepTheirPercent)
{
	prepare(SpellID::SLOW, 50);
	const auto owner = attackerSideHero->getOwner();
	// The installed rows: Spellshock 10 -> 5, Exposed Weakness and Warcast's
	// opening 20 -> 10, Shadow Hex 15 -> 8; never on the mark owner's own side.
	EXPECT_EQ(spells::resistedMarkPercent(*battle(), *resistant, owner, "spellshock", arcaneInspiration::SPELLSHOCK_PERCENT), 5);
	EXPECT_EQ(spells::resistedMarkPercent(*battle(), *resistant, owner, "exposedWeakness",
		newHorizonsFactionSpellDamage::EXPOSED_WEAKNESS_PERCENT), 10);
	EXPECT_EQ(spells::resistedMarkPercent(*battle(), *resistant, owner, "warcastOpening",
		newHorizonsWarcast::OPENING_SPELL_DAMAGE_PERCENT), 10);
	EXPECT_EQ(spells::resistedMarkPercent(*battle(), *resistant, owner, "shadowHex",
		newHorizonsFactionSpellDamage::SHADOW_HEX_PERCENT), 8);
	EXPECT_EQ(spells::resistedMarkPercent(*battle(), *plain, owner, "spellshock", arcaneInspiration::SPELLSHOCK_PERCENT),
		arcaneInspiration::SPELLSHOCK_PERCENT);
	EXPECT_EQ(spells::resistedMarkPercent(*battle(), *resistant, defenderSideHero->getOwner(), "spellshock",
		arcaneInspiration::SPELLSHOCK_PERCENT), arcaneInspiration::SPELLSHOCK_PERCENT);
	// The marks carry the reduced percent, survive a save and are still recognised.
	const auto shock = arcaneInspiration::spellshockMarker(owner, 1, 5);
	const auto weakness = newHorizonsFactionSpellDamage::exposedWeaknessMarker(BattleSide::ATTACKER, 10);
	const auto opening = newHorizonsWarcast::exposedMarker(BattleSide::ATTACKER, 10);
	for(const auto & mark : {shock, weakness, opening})
	{
		CMemorySerializer wire;
		wire.oser & mark;
		Bonus restored;
		wire.iser & restored;
		EXPECT_EQ(restored.val, mark.val);
	}
	EXPECT_EQ(shock.val, 5);
	EXPECT_TRUE(arcaneInspiration::isSpellshock(&shock));
	EXPECT_TRUE(newHorizonsFactionSpellDamage::isExposedWeakness(&weakness, BattleSide::ATTACKER));
	EXPECT_TRUE(newHorizonsWarcast::isExposedMarker(&opening, BattleSide::ATTACKER));
	EXPECT_THROW(newHorizonsWarcast::exposedMarker(BattleSide::ATTACKER, 21), std::invalid_argument);
	EXPECT_THROW(arcaneInspiration::spellshockMarker(owner, 1, 0), std::invalid_argument);
}

TEST_F(ResistanceHostileEffectsWithoutTheRulesTest, ThePacketIsUntouchedAndNothingMoreIsDrawn)
{
	prepare(SpellID::SLOW, 0);
	const auto * slow = SpellID(SpellID::SLOW).toSpell();
	spells::BattleCast cast(battle(), attackerSideHero, spells::Mode::HERO, slow);
	const auto mechanics = slow->battleMechanics(&cast);
	SetStackEffect packet;
	packet.battleID = battle()->getBattleID();
	Bonus penalty(BonusDuration::N_TURNS, BonusType::STACKS_INITIATIVE, BonusSource::SPELL_EFFECT, -30, BonusSourceID(SpellID(SpellID::SLOW)));
	penalty.turnsRemain = 3;
	packet.toAdd.emplace_back(resistant->unitId(), std::vector<Bonus>{penalty});
	const auto before = savedRandomizer();
	const auto report = spells::resistAppliedEffects(*mechanics, *battle(), attackerSideHero->getOwner(),
		SpellID(SpellID::SLOW), SpellID(SpellID::SLOW), packet);
	EXPECT_EQ(report.reduced, 0);
	EXPECT_EQ(packet.toAdd.front().second.front().val, -30);
	EXPECT_EQ(packet.toAdd.front().second.front().turnsRemain, 3);
	EXPECT_EQ(savedRandomizer(), before);
	EXPECT_FALSE(gameState()->getMagicRules()["resistance"].isStruct());
}

TEST_F(ResistanceHostileEffectsWithoutTheRulesTest, AMarkLandsWhole)
{
	prepare(SpellID::SLOW, 50);
	EXPECT_EQ(spells::resistedMarkPercent(*battle(), *resistant, attackerSideHero->getOwner(), "spellshock",
		arcaneInspiration::SPELLSHOCK_PERCENT), arcaneInspiration::SPELLSHOCK_PERCENT);
}
