/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "HeroCommandFixture.h"

#include "../../../lib/CBonusTypeHandler.h"
#include "../../../lib/GameConstants.h"
#include "../../../lib/battle/resistance/ResistanceRulesBlock.h"
#include "../../../lib/bonuses/Bonus.h"
#include "../../../lib/bonuses/BonusList.h"
#include "../../../lib/modding/CModHandler.h"
#include "../../../lib/spells/CSpell.h"
#include "../../../lib/spells/CSpellHandler.h"

// The installed effect table against the game: every spell it names exists,
// and a numeric row names bonus types its spell really gives: those a hero's
// cast leaves on the target, or those the spell's own data declares when a
// hero cannot cast it here. The validator accepts any bonus name, so only the
// game can tell a row that would shrink nothing.

namespace
{
/// Numeric rows that are not checked by a hero's cast, each with the reason.
const std::map<std::string, std::string> effectTableUncastRows = {
	{"status:frostMantleChill", "built by NewHorizonsFrostMantle.cpp when a cloaked unit is struck; no spell of its own"},
	{"status:spellshock", "a mark whose percent shrinks where it is built; checked in ResistanceHostileEffectsTest"},
	{"status:exposedWeakness", "a mark whose percent shrinks where it is built; checked in ResistanceHostileEffectsTest"},
	{"status:warcastOpening", "a mark whose percent shrinks where it is built; checked in ResistanceHostileEffectsTest"},
	{"status:shadowHex", "a percent shrunk where it is read; checked in ResistanceHostileEffectsTest"},
	{"status:brittle", "a mark in permille shrunk where Alagar's ice spell leaves it; checked in ResistanceHeroSourcesTest"},
};

/// Bonus types of a checked row that neither the cast here nor the spell data shows, each with the reason.
const std::map<std::pair<std::string, std::string>, std::string> effectTableUnseenTypes = {
	{{"new-horizons:doom", "STACKS_INITIATIVE"}, "SingleTargetStatuses.cpp gives it only to a unit that has an Initiative of its own"},
	{{"new-horizons:massSlow", "STACKS_INITIATIVE"}, "TimedConversion.cpp turns the Speed penalty of the data into Initiative at the cast, as for Slow; a mass spell is not aimed at one unit here"},
	{{"new-horizons:turnOfFate", "LUCK"}, "the Genie's cast builds it in NewHorizonsGenieAbilities.cpp; the spell data holds no bonus"},
};

void effectTableDeclaredTypes(const JsonNode & node, std::set<std::string> & types)
{
	if(node.isStruct())
	{
		if(node["type"].isString())
			types.insert(node["type"].String());
		for(const auto & [key, child] : node.Struct())
			effectTableDeclaredTypes(child, types);
	}
	else if(node.isVector())
	{
		for(const auto & child : node.Vector())
			effectTableDeclaredTypes(child, types);
	}
}

JsonNode effectTableRows()
{
	return JsonNode(JsonPath::builtin("config/newHorizonsResistanceEffects"))["effects"];
}

std::vector<std::string> effectTableNumericSpellRows()
{
	std::vector<std::string> result;
	// Read without the library: the list is needed when the tests are registered.
	static const std::array rows = {"core:slow", "new-horizons:massSlow", "core:sorrow", "new-horizons:massSorrow", "new-horizons:shieldOfChaos",
		"core:weakness", "core:disease", "core:disruptingRay", "new-horizons:frailty", "new-horizons:turnOfFate", "core:age", "new-horizons:doom",
		"new-horizons:vengefulVines", "core:iceBolt"};
	for(const char * row : rows)
		result.emplace_back(row);
	return result;
}
}

class ResistanceEffectTableTest : public HeroCommandFixture, public testing::WithParamInterface<std::string>
{
protected:
	void SetUp() override
	{
		HeroCommandFixture::SetUp();
		if(!vstd::contains(LIBRARY->modh->getActiveMods(), GameConstants::NEW_HORIZONS_MOD_SCOPE))
			GTEST_SKIP() << "Requires New Horizons content";
	}
};

TEST_P(ResistanceEffectTableTest, ACastLeavesEveryBonusTypeItsNumericRowNames)
{
	const auto rows = effectTableRows();
	ASSERT_TRUE(rows.Struct().contains(GetParam()));
	JsonNode rules;
	rules["resistance"]["effects"] = rows;
	const auto row = resistance::effectRow(rules, GetParam());
	ASSERT_TRUE(row.has_value());
	ASSERT_EQ(row->kind, resistance::EffectKind::NUMERIC);
	const SpellID spell(SpellID::decode(GetParam()));
	ASSERT_NE(spell, SpellID::NONE);

	startGame();
	giveArtifact(attackerSideHero, ArtifactID::SPELLBOOK, ArtifactPosition::SPELLBOOK);
	attackerSideHero->addSpellToSpellbook(spell);
	attackerSideHero->setPrimarySkill(PrimarySkill::SPELL_POWER, 60, ChangeValueMode::ABSOLUTE);
	attackerSideHero->setPrimarySkill(PrimarySkill::KNOWLEDGE, 100, ChangeValueMode::ABSOLUTE);
	setTestSpellPointTotal(attackerSideHero, 1000);
	startBattle();
	const auto * enemy = addStack(BattleSide::DEFENDER, creatureByName("core:pikeman"), BattleHex(12, 5), 1000);
	ASSERT_NE(enemy, nullptr);
	beginCombat();

	BattleAction action;
	action.actionType = EActionType::HERO_SPELL;
	action.side = BattleSide::ATTACKER;
	action.spell = spell;
	action.aimToUnit(enemy);
	// A spell no hero can cast at this target is read from its data alone.
	const bool cast = gameHandler->battles->makePlayerBattleAction(BattleID(0), PlayerColor(0), action);

	std::set<std::string> emitted;
	const auto bonuses = enemy->getBonuses(Selector::sourceType()(BonusSource::SPELL_EFFECT));
	for(const auto & bonus : *bonuses)
		if(bonus->sid.as<SpellID>() == spell || bonus->statusIdentity == GetParam())
			emitted.insert(LIBRARY->bth->bonusToString(bonus->type));
	for(int level = 0; level < GameConstants::SPELL_SCHOOL_LEVELS; ++level)
	{
		const auto & info = spell.toSpell()->getLevelInfo(level);
		effectTableDeclaredTypes(info.battleEffects, emitted);
		effectTableDeclaredTypes(info.effects, emitted);
		effectTableDeclaredTypes(info.cumulativeEffects, emitted);
	}
	size_t unseen = 0;
	for(const auto & type : row->magnitude)
	{
		if(effectTableUnseenTypes.contains({GetParam(), type}))
			++unseen;
		else
			EXPECT_TRUE(emitted.contains(type)) << GetParam() << " names " << type << (cast ? "; the cast and the data give " : "; not cast, the data gives ")
				<< boost::algorithm::join(emitted, " ");
	}
	// An exception that the game now shows is stale.
	for(const auto & [named, reason] : effectTableUnseenTypes)
		if(named.first == GetParam())
			EXPECT_FALSE(emitted.contains(named.second)) << GetParam() << " shows " << named.second << "; remove the exception";
	EXPECT_LE(unseen, row->magnitude.size());
}

INSTANTIATE_TEST_SUITE_P(EveryNumericSpellRow, ResistanceEffectTableTest, testing::ValuesIn(effectTableNumericSpellRows()));

class ResistanceEffectTableRowsTest : public HeroCommandFixture
{
};

TEST_F(ResistanceEffectTableRowsTest, EveryRowIsASpellOfTheGameOrANamedStatusAndEveryNumericRowIsChecked)
{
	if(!vstd::contains(LIBRARY->modh->getActiveMods(), GameConstants::NEW_HORIZONS_MOD_SCOPE))
		GTEST_SKIP() << "Requires New Horizons content";
	const auto rows = effectTableRows();
	ASSERT_NO_THROW(resistance::validateEffectRows(rows));
	const auto cast = effectTableNumericSpellRows();
	std::set<std::string> numeric;
	for(const auto & [key, node] : rows.Struct())
	{
		if(!key.starts_with("status:"))
			EXPECT_NE(SpellID(SpellID::decode(key)), SpellID::NONE) << key;
		else
			EXPECT_GT(key.size(), std::string_view("status:").size());
		if(node["kind"].String() == "numeric")
			numeric.insert(key);
	}
	// A numeric row is checked by a cast or listed with the reason it is not.
	for(const auto & key : numeric)
		EXPECT_TRUE(vstd::contains(cast, key) || effectTableUncastRows.contains(key)) << key;
	for(const auto & key : cast)
		EXPECT_TRUE(numeric.contains(key)) << key;
	for(const auto & [key, reason] : effectTableUncastRows)
		EXPECT_TRUE(numeric.contains(key) && !reason.empty()) << key;
}
