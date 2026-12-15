/*
 * NewHorizonsSpellRosterContextTest.cpp, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#include "StdInc.h"
#include "HeroCommandFixture.h"
#include "../../spells/NewHorizonsMagicProfileFixture.h"
#include "../../../lib/spells/NewHorizonsSpellAvailability.h"
#include "../../../lib/spells/NewHorizonsMagic.h"
#include "../../../lib/spells/CSpell.h"
#include "../../../lib/spells/CSpellHandler.h"
#include "../../../lib/GameLibrary.h"
#include "../../../lib/gameState/CGameState.h"
#include "../../../lib/callback/CGameInfoCallback.h"
#include "../../../lib/battle/CPlayerBattleCallback.h"
#include "../../../lib/bonuses/Bonus.h"
#include <limits>

namespace
{
SpellID arrow()
{
	return SpellID(SpellID::decode("core:magicArrow"));
}

class RosterWorld final : public CGameInfoCallback
{
	CGameState & state;
public:
	JsonNode snapshot;
	RosterWorld(CGameState & state, JsonNode snapshot) : state(state), snapshot(std::move(snapshot)) {}
	CGameState & gameState() override { return state; }
	const CGameState & gameState() const override { return state; }
	const JsonNode & getMagicRules() const override { return snapshot; }
};

}

class NewHorizonsSpellRosterContextTest : public HeroCommandFixture
{
protected:
	bool legacyMagic = false;
	std::unique_ptr<newHorizonsTest::MagicV1Baseline> baseline;
	void SetUp() override
	{
		HeroCommandFixture::SetUp();
		baseline = std::make_unique<newHorizonsTest::MagicV1Baseline>();
	}
	void TearDown() override
	{
		HeroCommandFixture::TearDown();
		baseline.reset();
	}
	void mapLoaded(CMap * map) override
	{
		HeroCommandFixture::mapLoaded(map);
		map->overrideGameSetting(EGameSettings::MAGIC_NEW_HORIZONS,
			legacyMagic ? JsonNode() : JsonNode(JsonPath::builtin("config/newHorizonsMagic")));
		if(legacyMagic)
		{
			auto heroes = map->getSettings().getValue(EGameSettings::HEROES_NEW_HORIZONS);
			heroes["startingSkills"].Struct().erase("startingBookReplacements");
			heroes.setOverrideFlag(true);
			map->overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS, heroes);
		}
	}
};

TEST_F(NewHorizonsSpellRosterContextTest, ActualWorldAndBattleQueriesDoNotReplaceMapBans)
{
	startGame();
	ASSERT_NE(arrow(), SpellID::NONE);
	EXPECT_TRUE(newHorizonsMagic::spellAllowedByWorldRoster(*gameState(), arrow()));
	gameState()->getMap().allowedSpells.erase(arrow());
	EXPECT_FALSE(gameState()->isAllowed(arrow()));
	EXPECT_TRUE(newHorizonsMagic::spellAllowedByWorldRoster(*gameState(), arrow()));
	startBattle();
	EXPECT_TRUE(newHorizonsMagic::spellAllowedByBattleRoster(*battle(), arrow()));
}

TEST_F(NewHorizonsSpellRosterContextTest, PhantomArmyReplacesCloneOnlyInNewHorizonsSnapshots)
{
	startGame();
	const SpellID clone(SpellID::decode("core:clone"));
	const SpellID phantom(SpellID::decode("new-horizons:phantomArmy"));
	ASSERT_NE(clone, SpellID::NONE);
	ASSERT_NE(phantom, SpellID::NONE);
	ASSERT_TRUE(phantom.toSpell()->isCommonHeroSpell());
	EXPECT_FALSE(newHorizonsMagic::spellAllowedByWorldRoster(*gameState(), clone));
	EXPECT_TRUE(newHorizonsMagic::spellAllowedByWorldRoster(*gameState(), phantom));

	JsonNode oldSnapshot = gameState()->getMagicRules();
	oldSnapshot["spells"].Struct().erase("new-horizons:phantomArmy");
	oldSnapshot["spells"]["core:clone"].Struct().erase("active");
	EXPECT_NO_THROW(newHorizonsMagic::validateRules(oldSnapshot));
	RosterWorld oldWorld(*gameState(), std::move(oldSnapshot));
	EXPECT_TRUE(newHorizonsMagic::spellAllowedByWorldRoster(oldWorld, clone));
	EXPECT_FALSE(newHorizonsMagic::spellAllowedByWorldRoster(oldWorld, phantom));

	RosterWorld baseWorld(*gameState(), JsonNode());
	EXPECT_TRUE(newHorizonsMagic::spellAllowedByWorldRoster(baseWorld, clone));
	EXPECT_FALSE(newHorizonsMagic::spellAllowedByWorldRoster(baseWorld, phantom));
}

TEST_F(NewHorizonsSpellRosterContextTest, FocusMagicIsAvailableInNewWorldsWithoutRewritingOlderRosters)
{
	startGame();
	const SpellID focus(SpellID::decode("new-horizons:focusMagic"));
	ASSERT_NE(focus, SpellID::NONE);
	ASSERT_TRUE(focus.toSpell()->isCommonHeroSpell());
	EXPECT_TRUE(newHorizonsMagic::spellAllowedByWorldRoster(*gameState(), focus));
	JsonNode oldSnapshot = gameState()->getMagicRules();
	oldSnapshot["spells"].Struct().erase("new-horizons:focusMagic");
	RosterWorld oldWorld(*gameState(), std::move(oldSnapshot));
	EXPECT_FALSE(newHorizonsMagic::spellAllowedByWorldRoster(oldWorld, focus));
	RosterWorld baseWorld(*gameState(), JsonNode());
	EXPECT_FALSE(newHorizonsMagic::spellAllowedByWorldRoster(baseWorld, focus));
}

TEST_F(NewHorizonsSpellRosterContextTest, RetiredArcaneBreachIsAbsentAndTurnOfFateIsANonlearnableNegativeStatus)
{
	startGame();
	EXPECT_FALSE(std::ranges::any_of(LIBRARY->spellh->objects, [](const auto & spell)
	{
		return spell && spell->getJsonKey() == "new-horizons:arcaneBreach";
	}));
	const SpellID status(SpellID::decode("new-horizons:turnOfFate"));
	ASSERT_NE(status, SpellID::NONE);
	const auto * effect = status.toSpell();
	ASSERT_NE(effect, nullptr);
	EXPECT_TRUE(effect->isNegative());
	EXPECT_FALSE(effect->isPositive());
	EXPECT_TRUE(effect->isSpecial());
	EXPECT_FALSE(effect->isCommonHeroSpell());
	EXPECT_FALSE(effect->isAdventure());
	EXPECT_FALSE(effect->isPersistent());
	EXPECT_EQ(gameState()->getMagicRules()["spells"].Struct().count("new-horizons:arcaneBreach"), 0);
	EXPECT_EQ(gameState()->getMagicRules()["spells"].Struct().count("new-horizons:turnOfFate"), 0);
	EXPECT_FALSE(attackerSideHero->canLearnSpell(effect));
}

TEST_F(NewHorizonsSpellRosterContextTest, LegacySnapshotKeepsOrdinarySpellsButMissingBattleIsNotWorldFallback)
{
	legacyMagic = true;
	startGame();
	EXPECT_TRUE(newHorizonsMagic::spellAllowedByWorldRoster(*gameState(), arrow()));
	CPlayerBattleCallback missing(nullptr, PlayerColor(0));
	EXPECT_FALSE(newHorizonsMagic::spellAllowedByBattleRoster(missing, arrow()));
	startBattle();
	EXPECT_TRUE(newHorizonsMagic::spellAllowedByBattleRoster(*battle(), arrow()));
	EXPECT_FALSE(newHorizonsMagic::spellBelongsToRules(gameState()->getMagicRules(), "new-horizons:magicMissile", true));
	// Managed identity admission here is string-level only. No new spell imported.
}

TEST_F(NewHorizonsSpellRosterContextTest, InvalidAndNullRegistryEntriesFailBeforeDefinitionDereference)
{
	startGame();
	startBattle();
	for(const auto id : {SpellID(SpellID::NONE), SpellID(-2), SpellID(std::numeric_limits<int32_t>::max())})
	{
		EXPECT_FALSE(newHorizonsMagic::spellAllowedByWorldRoster(*gameState(), id));
		EXPECT_FALSE(newHorizonsMagic::spellAllowedByBattleRoster(*battle(), id));
	}
	struct NullRegistrySlot
	{
		SpellID id;
		NullRegistrySlot() : id(static_cast<int32_t>(LIBRARY->spellh->objects.size()))
		{ LIBRARY->spellh->objects.emplace_back(nullptr); }
		~NullRegistrySlot() { LIBRARY->spellh->objects.pop_back(); }
	} empty;
	EXPECT_FALSE(newHorizonsMagic::spellAllowedByWorldRoster(*gameState(), empty.id));
	EXPECT_FALSE(newHorizonsMagic::spellAllowedByBattleRoster(*battle(), empty.id));
}

TEST_F(NewHorizonsSpellRosterContextTest, CopiedAdmissionAndCapturedBattleDoNotFollowLaterWorldRowChanges)
{
	startGame();
	RosterWorld other(*gameState(), gameState()->getMagicRules());
	BattleInfo captured(&other);
	const bool admitted = newHorizonsMagic::spellAllowedByWorldRoster(other, arrow());
	ASSERT_TRUE(admitted);
	other.snapshot["spells"].Struct().erase("core:magicArrow");
	// Adversarial query fixture only: this table is intentionally not admissible
	// to the full loader, which still requires non-NH common-spell coverage.
	EXPECT_THROW(newHorizonsMagic::validateRules(other.snapshot), std::runtime_error);
	EXPECT_FALSE(newHorizonsMagic::spellAllowedByWorldRoster(other, arrow()));
	EXPECT_TRUE(newHorizonsMagic::spellAllowedByBattleRoster(captured, arrow()));
	EXPECT_TRUE(admitted);
}
