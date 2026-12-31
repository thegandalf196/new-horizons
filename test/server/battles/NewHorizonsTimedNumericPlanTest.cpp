/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "RunicReflectionFixture.h"
#include "../../../lib/spells/effects/native/Timed.h"
#include "../../../lib/modding/IdentifierStorage.h"
#include "../../../lib/modding/ModScope.h"
#include <limits>

class NewHorizonsTimedNumericPlanTest : public NewHorizonsRunicReflectionCombatTest
{
protected:
	bool carries(const CStack * stack, SpellID spell) const
	{
		return std::ranges::any_of(battle()->getLocalSpellEffects(stack->unitId()), [spell](const Bonus & bonus)
			{ return bonus.source == BonusSource::SPELL_EFFECT && bonus.sid == BonusSourceID(spell) && bonus.turnsRemain > 0; });
	}

	/// Mirror Scales turn the timed spell onto the caster's own stack, once.
	void turned(SpellID spell, const char * school)
	{
		ASSERT_NO_FATAL_FAILURE(prepare());
		attackerSideHero->setSecSkillLevel(SecondarySkill(SecondarySkill::decode(school)), 3, ChangeValueMode::ABSOLUTE);
		attackerSideHero->addSpellToSpellbook(spell);
		dwarf->addNewBonus(std::make_shared<Bonus>(BonusDuration::ONE_BATTLE,
			BonusType::MAGIC_MIRROR, BonusSource::OTHER, 100, BonusSourceID()));
		BattleAction action; action.actionType = EActionType::HERO_SPELL;
		action.side = BattleSide::ATTACKER; action.spell = spell; action.aimToUnit(dwarf);
		ASSERT_TRUE(gameHandler->battles->makePlayerBattleAction(BattleID(0), PlayerColor(0), action));
		EXPECT_TRUE(carries(casterArmy, spell));
		EXPECT_FALSE(carries(dwarf, spell));
	}
};

TEST_F(NewHorizonsTimedNumericPlanTest, MirrorScalesTurnCurse)
{
	ASSERT_NO_FATAL_FAILURE(turned(SpellID::CURSE, "new-horizons:shadowMagic"));
}

TEST_F(NewHorizonsTimedNumericPlanTest, MirrorScalesTurnSorrow)
{
	ASSERT_NO_FATAL_FAILURE(turned(SpellID::SORROW, "new-horizons:shadowMagic"));
}

TEST_F(NewHorizonsTimedNumericPlanTest, MirrorScalesTurnSlow)
{
	ASSERT_NO_FATAL_FAILURE(turned(SpellID::SLOW, "new-horizons:sorceryMagic"));
}

TEST_F(NewHorizonsTimedNumericPlanTest, MirrorScalesTurnMisfortune)
{
	ASSERT_NO_FATAL_FAILURE(turned(SpellID::MISFORTUNE, "new-horizons:chaosMagic"));
}

TEST_F(NewHorizonsTimedNumericPlanTest, UnsupportedDynamicScriptAndUnknownIdentifierPlansRemainExplicitAndReadOnly)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	spells::BattleCast prediction(battle(), attackerSideHero, spells::Mode::HERO, SpellID(SpellID::LIGHTNING_BOLT).toSpell());
	auto mechanics = SpellID(SpellID::LIGHTNING_BOLT).toSpell()->battleMechanics(&prediction);
	const auto own = casterArmy->save(), enemy = dwarf->save();
	const auto rng = wire(*gameHandler->randomizer);
	const auto failed = LIBRARY->identifiers()->getModsWithFailedRequests();
	const auto mana = attackerSideHero->getManaAvailable();
	const auto allowance = battle()->getHeroActionAllowances(BattleSide::ATTACKER);
	const auto command = battle()->getCommandResources(BattleSide::ATTACKER);
	const std::string unknown = "new-horizons:unregisteredTimedNumericPlanTest";
	ASSERT_FALSE(LIBRARY->identifiers()->getIdentifier(ModScope::scopeGame(), "bonus", unknown, true));
	for(const auto * capability : {"updater", "limiters", "propagator", "propagationUpdater", "script", "unknownType", "unknownSubtype"})
	{
		JsonNode data; auto & bonus = data["bonus"]["probe"];
		bonus["type"].String() = "MORALE"; bonus["val"].Integer() = -1;
		bonus["duration"].String() = "N_TURNS"; bonus["turns"].Integer() = 3;
		if(std::string_view(capability) == "unknownType") bonus["type"].String() = unknown;
		else if(std::string_view(capability) == "unknownSubtype")
		{ bonus["type"].String() = "PRIMARY_SKILL"; bonus["subtype"].String() = unknown; }
		else if(std::string_view(capability) == "script") bonus["type"].String() = "COMBAT_EVENT_TRIGGER";
		else bonus[capability].String() = "unsupported";
		spells::effects::native::Timed effect; effect.init(data);
		EXPECT_FALSE(effect.preparedRecipientBonuses(mechanics.get(), dwarf)) << capability;
	}
	EXPECT_FALSE(LIBRARY->identifiers()->getIdentifier(ModScope::scopeGame(), "bonus", unknown, true));
	EXPECT_EQ(LIBRARY->identifiers()->getModsWithFailedRequests(), failed);
	EXPECT_EQ(casterArmy->save(), own); EXPECT_EQ(dwarf->save(), enemy);
	EXPECT_EQ(wire(*gameHandler->randomizer), rng);
	EXPECT_EQ(attackerSideHero->getManaAvailable(), mana);
	EXPECT_EQ(battle()->getHeroActionAllowances(BattleSide::ATTACKER), allowance);
	EXPECT_EQ(battle()->getCommandResources(BattleSide::ATTACKER), command);
}

TEST_F(NewHorizonsTimedNumericPlanTest, MalformedMetadataAndMismatchedTypedIdentifiersFailBeforeScalarOrRegistryAccess)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	spells::BattleCast prediction(battle(), attackerSideHero, spells::Mode::HERO, SpellID(SpellID::LIGHTNING_BOLT).toSpell());
	auto mechanics = SpellID(SpellID::LIGHTNING_BOLT).toSpell()->battleMechanics(&prediction);
	const auto own = casterArmy->save(), enemy = dwarf->save();
	const auto rng = wire(*gameHandler->randomizer);
	const auto failed = LIBRARY->identifiers()->getModsWithFailedRequests();
	for(const auto * shape : {"stacking", "statusIdentity", "hidden", "val", "turns", "type", "subtype", "nestedType", "nestedSubtype", "affliction"})
	{
		JsonNode data; auto & bonus = data["bonus"]["probe"];
		bonus["type"].String() = "MORALE"; bonus["val"].Integer() = -1;
		bonus["duration"].String() = "N_TURNS"; bonus["turns"].Integer() = 3;
		if(std::string_view(shape) == "hidden") bonus["hidden"].String() = "yes";
		else if(std::string_view(shape) == "val" || std::string_view(shape) == "turns") bonus[shape].String() = "not a number";
		else if(std::string_view(shape) == "type") bonus["type"].String() = "spell.MORALE";
		else if(std::string_view(shape) == "subtype")
		{ bonus["type"].String() = "PRIMARY_SKILL"; bonus["subtype"].String() = "creature.attack"; }
		else if(std::string_view(shape) == "nestedType") bonus["type"].String() = "bonus.spell.MORALE";
		else if(std::string_view(shape) == "nestedSubtype")
		{ bonus["type"].String() = "PRIMARY_SKILL"; bonus["subtype"].String() = "primarySkill.creature.attack"; }
		else if(std::string_view(shape) == "affliction") bonus["type"].String() = "PHYSICAL_AFFLICTION";
		else bonus[shape].Integer() = 7;
		spells::effects::native::Timed effect; effect.init(data);
		EXPECT_FALSE(effect.preparedRecipientBonuses(mechanics.get(), dwarf)) << shape;
	}
	for(const auto * field : {"val", "turns"})
		for(const double number : {1e100, -1e100, std::numeric_limits<double>::infinity(), std::numeric_limits<double>::quiet_NaN()})
		{
			JsonNode data; auto & bonus = data["bonus"]["probe"];
			bonus["type"].String() = "MORALE"; bonus["val"].Integer() = -1;
			bonus["duration"].String() = "N_TURNS"; bonus["turns"].Integer() = 3;
			bonus[field].Float() = number;
			spells::effects::native::Timed effect; effect.init(data);
			EXPECT_FALSE(effect.preparedRecipientBonuses(mechanics.get(), dwarf)) << field;
		}
	JsonNode valid; valid["bonus"]["morale"]["type"].String() = "bonus.MORALE";
	valid["bonus"]["morale"]["val"].Integer() = -1;
	valid["bonus"]["morale"]["duration"].String() = "N_TURNS";
	valid["bonus"]["morale"]["turns"].Integer() = 3;
	spells::effects::native::Timed ordinary; ordinary.init(valid);
	const auto supported = ordinary.preparedRecipientBonuses(mechanics.get(), dwarf);
	ASSERT_TRUE(supported); ASSERT_EQ(supported->size(), 1u);
	EXPECT_EQ(supported->front().type, BonusType::MORALE);
	EXPECT_EQ(supported->front().val, -1);
	EXPECT_EQ(LIBRARY->identifiers()->getModsWithFailedRequests(), failed);
	EXPECT_EQ(casterArmy->save(), own); EXPECT_EQ(dwarf->save(), enemy);
	EXPECT_EQ(wire(*gameHandler->randomizer), rng);
}
