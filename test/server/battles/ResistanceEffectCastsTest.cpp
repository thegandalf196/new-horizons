/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "ResistanceHostileEffectsFixture.h"
#include "../../OverkillRandomPrayerRules.h"

#include "../../../lib/bonuses/BonusParameters.h"
#include "../../../lib/spells/NewHorizonsTimedMagnitudes.h"
#include "../../../lib/spells/RecipientSpellEffectPreview.h"
#include "../../../lib/battle/resistance/ResistanceEffects.h"

// Real casts under the Resistance rules: each hostile effect meets Magic
// Resistance exactly once, whoever casts it and however it is published, and
// what a preview shows is what lands.

namespace
{
SpellID resistanceCastSpell(std::string_view key)
{
	return SpellID(SpellID::decode(std::string(key)));
}

constexpr int RESISTANCE_CAST_ORB_OF_VULNERABILITY = 93;
}

class ResistanceEffectCastsTest : public ResistanceHostileEffectsTest
{
protected:
	void mapLoaded(CMap * loaded) override
	{
		ResistanceHostileEffectsTest::mapLoaded(loaded);
		loaded->overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS_PERKS, JsonNode(JsonPath::builtin("config/newHorizonsPerks")));
	}

	static int32_t halved(int32_t whole, resistance::MagnitudeRounding rounding = resistance::MagnitudeRounding::NEAREST)
	{
		return static_cast<int32_t>(resistance::resistedMagnitude(whole, 5000, rounding));
	}

	void removeEffects(SpellID spell)
	{
		SetStackEffect removal;
		removal.battleID = battle()->getBattleID();
		for(const auto * stack : {plain, resistant})
		{
			std::vector<Bonus> held;
			for(const auto bonuses = stack->getBonuses(Selector::source(BonusSource::SPELL_EFFECT, BonusSourceID(spell))); const auto & bonus : *bonuses)
				held.push_back(*bonus);
			removal.toRemove.emplace_back(stack->unitId(), std::move(held));
		}
		gameHandler->sendAndApply(removal);
	}

	/// A scripted status: its combat event trigger.
	static std::shared_ptr<const Bonus> statusOf(const CStack & stack, SpellID spell, std::string_view status)
	{
		return stack.getBonus(Selector::source(BonusSource::SPELL_EFFECT, BonusSourceID(spell))
			.And(Selector::typeSubtype(BonusType::COMBAT_EVENT_TRIGGER, BonusSubtypeID(ScriptID(ScriptID::decode(std::string(status)))))));
	}

	spells::EffectCast termsOf(SpellID spell, spells::Mode mode) const
	{
		spells::BattleCast cast(battle(), attackerSideHero, mode, spell.toSpell());
		return spells::effectCastFor(*spell.toSpell()->battleMechanics(&cast), *battle(), attackerSideHero->getOwner(), spell, spell);
	}
};

TEST_F(ResistanceEffectCastsTest, CastingAgainRefreshingAndRecastingAfterADispelShrinkOnce)
{
	equipCaster = [this](CGHeroInstance &)
	{
		attackerSideHero->addSpellToSpellbook(SpellID::CURSE);
		giveArtifact(defenderSideHero, ArtifactID::SPELLBOOK, ArtifactPosition::SPELLBOOK);
		defenderSideHero->addSpellToSpellbook(SpellID::DISPEL);
		defenderSideHero->setPrimarySkill(PrimarySkill::KNOWLEDGE, 100, ChangeValueMode::ABSOLUTE);
		setTestSpellPointTotal(defenderSideHero, 1000);
	};
	prepare(SpellID::SLOW, 50);
	castAtBoth(SpellID::SLOW);
	const auto whole = slowPenaltyOf(*plain)->val;
	const auto once = halved(whole);
	ASSERT_EQ(slowPenaltyOf(*resistant)->val, once);
	// Cast again: the refreshed effect is the new cast, shrunk once, not the stored one shrunk again.
	ASSERT_TRUE(castAgain(SpellID::SLOW, resistant));
	EXPECT_EQ(slowPenaltyOf(*resistant)->val, once);
	ASSERT_TRUE(castAgain(SpellID::SLOW, resistant));
	EXPECT_EQ(slowPenaltyOf(*resistant)->val, once);
	// An on/off effect refreshed: three rounds keep two at Magic Resistance 50, every time.
	ASSERT_TRUE(castAgain(SpellID::CURSE, resistant));
	ASSERT_TRUE(castAgain(SpellID::CURSE, resistant));
	ASSERT_NE(spellEffectOf(*resistant, SpellID::CURSE), nullptr);
	EXPECT_EQ(spellEffectOf(*resistant, SpellID::CURSE)->turnsRemain, 2);
	// Dispelled, then cast again: once.
	ASSERT_TRUE(castOn(defenderSideHero, SpellID::DISPEL, resistant));
	ASSERT_EQ(slowPenaltyOf(*resistant), nullptr);
	ASSERT_TRUE(castAgain(SpellID::SLOW, resistant));
	EXPECT_EQ(slowPenaltyOf(*resistant)->val, once);
}

TEST_F(ResistanceEffectCastsTest, FrailtysPreviewShowsWhatLandsAndItsTotalAgrees)
{
	const auto frailty = resistanceCastSpell(newHorizonsMagic::SHADOW_FRAILTY_SPELL);
	equipCaster = [](CGHeroInstance & hero) { hero.setPrimarySkill(PrimarySkill::SPELL_POWER, 100, ChangeValueMode::ABSOLUTE); };
	prepare(frailty, 50, "new-horizons:shadowMagic");
	spells::BattleCast preview(battle(), attackerSideHero, spells::Mode::HERO, frailty.toSpell());
	const auto mechanics = frailty.toSpell()->battleMechanics(&preview);
	const auto shownPlain = newHorizonsMagic::recipientSpellEffectPreview(*mechanics, plain);
	const auto shown = newHorizonsMagic::recipientSpellEffectPreview(*mechanics, resistant);
	castAtBoth(frailty);
	const auto wholeBonus = hostileEffectOf(*plain, frailty, BonusType::PRIMARY_SKILL);
	const auto landed = hostileEffectOf(*resistant, frailty, BonusType::PRIMARY_SKILL);
	ASSERT_NE(wholeBonus, nullptr);
	ASSERT_NE(landed, nullptr);
	ASSERT_NE(landed->parameters, nullptr);
	ASSERT_TRUE(shown.has_value() && shown->effect.primary.has_value());
	ASSERT_TRUE(shownPlain.has_value() && shownPlain->effect.primary.has_value());
	const auto wholeTotal = static_cast<int32_t>(wholeBonus->parameters->toNumber());
	const auto total = static_cast<int32_t>(landed->parameters->toNumber());
	// The cast's addition meets Magic Resistance once; the stored total is that value,
	// the Defence lost follows from it, and the preview shows it.
	EXPECT_EQ(total, halved(wholeTotal));
	EXPECT_EQ(-landed->val, newHorizonsMagic::frailtyAccumulation(resistant->valOfBonuses(
		Selector::typeSubtype(BonusType::PRIMARY_SKILL, BonusSubtypeID(PrimarySkill::DEFENSE))
		.And(Selector::sourceTypeSel(BonusSource::CREATURE_ABILITY))), 0, total).defenseLoss);
	EXPECT_EQ(shown->effect.primary->value, total);
	EXPECT_EQ(shownPlain->effect.primary->value, wholeTotal);
	EXPECT_LT(total, wholeTotal);
	logGlobal->info("Frailty under Magic Resistance 50: total %d -> %d, Defence %d -> %d", wholeTotal, total, wholeBonus->val, landed->val);
}

TEST_F(ResistanceEffectCastsTest, SoulChainsPreviewRoundsAreTheRoundsThatLand)
{
	const auto chain = resistanceCastSpell("new-horizons:soulChain");
	equipCaster = [](CGHeroInstance & hero) { hero.setPrimarySkill(PrimarySkill::SPELL_POWER, 100, ChangeValueMode::ABSOLUTE); };
	prepare(chain, 50, "new-horizons:shadowMagic");
	auto * anchor = addStack(BattleSide::DEFENDER, creatureByName("core:peasant"), BattleHex(13, 5), 100);
	ASSERT_NE(anchor, nullptr);
	spells::BattleCast preview(battle(), attackerSideHero, spells::Mode::HERO, chain.toSpell());
	const auto mechanics = chain.toSpell()->battleMechanics(&preview);
	const auto shown = newHorizonsMagic::recipientSpellEffectPreview(*mechanics, resistant);
	const auto shownPlain = newHorizonsMagic::recipientSpellEffectPreview(*mechanics, plain);
	ASSERT_TRUE(castAgainAt(chain, {spells::Destination(anchor), spells::Destination(plain), spells::Destination(resistant)}));
	const auto whole = statusOf(*plain, chain, "core:soulChainStatus");
	const auto landed = statusOf(*resistant, chain, "core:soulChainStatus");
	ASSERT_NE(whole, nullptr);
	ASSERT_NE(landed, nullptr);
	ASSERT_TRUE(shown.has_value() && shown->durationRounds.has_value());
	ASSERT_TRUE(shownPlain.has_value() && shownPlain->durationRounds.has_value());
	EXPECT_EQ(landed->turnsRemain, resistance::resistedDuration(whole->turnsRemain, 5000));
	EXPECT_EQ(*shown->durationRounds, landed->turnsRemain);
	EXPECT_EQ(*shownPlain->durationRounds, whole->turnsRemain);
	EXPECT_EQ(landed->val, whole->val);
}

TEST_F(ResistanceEffectCastsTest, PolymorphsFormRoundsShortenWithMagicResistance)
{
	const auto polymorph = resistanceCastSpell("new-horizons:polymorph");
	equipCaster = [](CGHeroInstance & hero) { hero.setPrimarySkill(PrimarySkill::SPELL_POWER, 100, ChangeValueMode::ABSOLUTE); };
	prepare(polymorph, 50, "new-horizons:chaosMagic");
	castAtBoth(polymorph);
	const auto whole = plain->getBattleFormRoundsRemaining();
	ASSERT_GE(whole, 2);
	// The form's rounds live in the unit; they meet Magic Resistance once, when it begins.
	EXPECT_EQ(resistant->getBattleFormRoundsRemaining(), resistance::resistedDuration(whole, 5000));
	EXPECT_LT(resistant->getBattleFormRoundsRemaining(), whole);
	logGlobal->info("Polymorph under Magic Resistance 50: %d -> %d rounds", whole, resistant->getBattleFormRoundsRemaining());
}

TEST_F(ResistanceEffectCastsTest, PreciseCastingComesFromARealHerosOwnCastOnly)
{
	equipCaster = [](CGHeroInstance & hero)
	{
		hero.setSecSkillLevel(SecondarySkill(SecondarySkill::decode(std::string(newHorizonsMagic::SPELLCRAFT_SKILL))),
			MasteryLevel::ADVANCED, ChangeValueMode::ABSOLUTE);
		hero.applyPerkSelection({std::string(newHorizonsMagic::SPELLCRAFT_SKILL), "new-horizons:spellcraft.spellPenetration"});
		hero.applyPerkSelection({std::string(newHorizonsMagic::SPELLCRAFT_SKILL), std::string(newHorizonsMagic::SPELLCRAFT_PRECISE_CASTING)});
	};
	prepare(SpellID::SLOW, 50);
	ASSERT_TRUE(attackerSideHero->hasActivePerk(std::string(newHorizonsMagic::SPELLCRAFT_SKILL),
		std::string(newHorizonsMagic::SPELLCRAFT_PRECISE_CASTING)));
	EXPECT_EQ(termsOf(SpellID::SLOW, spells::Mode::HERO).penetrationBasisPoints, 2000);
	// A mirrored copy of the same hero's spell carries none of the caster's perks.
	EXPECT_EQ(termsOf(SpellID::SLOW, spells::Mode::MAGIC_MIRROR).penetrationBasisPoints, 0);
	castAtBoth(SpellID::SLOW);
	const auto whole = slowPenaltyOf(*plain)->val;
	// 50 points less Precise Casting's 20: the Slow meets 30.
	EXPECT_EQ(slowPenaltyOf(*resistant)->val, resistance::resistedMagnitude(whole, 3000, resistance::MagnitudeRounding::NEAREST));
}

TEST_F(ResistanceEffectCastsTest, TheOrbOfVulnerabilityHalvesWhatARealCastMeets)
{
	equipCaster = [this](CGHeroInstance &)
	{
		giveArtifact(attackerSideHero, ArtifactID(RESISTANCE_CAST_ORB_OF_VULNERABILITY), ArtifactPosition::MISC1);
	};
	prepare(SpellID::SLOW, 50);
	EXPECT_EQ(resistance::shownMagicResistance(*battle(), *resistant).value_or(0), 2500);
	castAtBoth(SpellID::SLOW);
	EXPECT_EQ(slowPenaltyOf(*resistant)->val, resistance::resistedMagnitude(slowPenaltyOf(*plain)->val, 2500, resistance::MagnitudeRounding::NEAREST));
}

TEST_F(ResistanceEffectCastsTest, CreatureAfflictionsShortenOnceWithoutCasterPerks)
{
	// Hypnotize (heroes do not cast it), Paralyze and Stone Gaze cast by a
	// creature's ability: three rounds keep two at Magic Resistance 50.
	prepare(SpellID::SLOW, 50);
	// Single creatures, so no ability's hit-point limit refuses them.
	plain = addStack(BattleSide::DEFENDER, creatureByName("core:pikeman"), BattleHex(10, 1), 1);
	resistant = addStack(BattleSide::DEFENDER, creatureByName("core:pikeman"), BattleHex(10, 9), 1);
	ASSERT_NE(plain, nullptr);
	ASSERT_NE(resistant, nullptr);
	resistant->addNewBonus(std::make_shared<Bonus>(BonusDuration::PERMANENT, BonusType::MAGIC_RESISTANCE,
		BonusSource::OTHER, 50, BonusSourceID()));
	for(const auto & [spell, identity] : {std::pair{SpellID(SpellID::HYPNOTIZE), "core:hypnotize"},
		std::pair{SpellID(SpellID::PARALYZE), "core:paralyze"}, std::pair{SpellID(SpellID::STONE_GAZE), "core:stoneGaze"}})
	{
		SCOPED_TRACE(identity);
		creatureCast(spell, plain, 3);
		creatureCast(spell, resistant, 3);
		const auto whole = spellEffectOf(*plain, spell);
		const auto landed = spellEffectOf(*resistant, spell);
		ASSERT_NE(whole, nullptr);
		ASSERT_NE(landed, nullptr);
		EXPECT_EQ(whole->turnsRemain, 3);
		EXPECT_EQ(landed->turnsRemain, 2);
		EXPECT_EQ(landed->val, whole->val);
		removeEffects(spell);
	}
}

/// The Insistent floor belongs to a captured Metamagic policy with the debuff
/// retry (policy 6); the installed policy has none.
class ResistanceInsistentFloorCastTest : public ResistanceEffectCastsTest
{
protected:
	void mapLoaded(CMap * loaded) override
	{
		ResistanceHostileEffectsTest::mapLoaded(loaded);
		loaded->overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS_PERKS, overkillRandomPrayerRules());
		loaded->overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS, overkillRandomPrayerHeroes());
	}
};

TEST_F(ResistanceInsistentFloorCastTest, TheFloorComesFromARealHerosOwnCastAndHolds)
{
	equipCaster = [](CGHeroInstance & hero)
	{
		hero.setSecSkillLevel(SecondarySkill(SecondarySkill::decode("new-horizons:metamagic")), MasteryLevel::EXPERT, ChangeValueMode::ABSOLUTE);
	};
	prepare(SpellID::SLOW, 50);
	EXPECT_EQ(termsOf(SpellID::SLOW, spells::Mode::HERO).floorPercent, 85);
	EXPECT_EQ(termsOf(SpellID::SLOW, spells::Mode::MAGIC_MIRROR).floorPercent, 0);
	castAtBoth(SpellID::SLOW);
	const auto whole = slowPenaltyOf(*plain)->val;
	// The Expert floor keeps 85%: Magic Resistance 50 counts as 15 points, and the
	// kept share is never below the floor after rounding.
	EXPECT_EQ(slowPenaltyOf(*resistant)->val, resistance::flooredMagnitude(whole,
		resistance::resistedMagnitude(whole, 1500, resistance::MagnitudeRounding::NEAREST), 85));
	EXPECT_GE(-slowPenaltyOf(*resistant)->val, (-whole * 85 + 99) / 100);
}
