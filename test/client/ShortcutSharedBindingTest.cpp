/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "../../client/gui/Shortcut.h"
#include "../../client/gui/ShortcutHandler.h"

// The battle opening captures the first shortcut of a pressed key; Q must still reach
// "end with autocombat" although its alphabetically earlier bindings are delivered first.
TEST(ShortcutSharedBinding, AutocombatEndKeySharesItsBindingsOnly)
{
	const ShortcutHandler shortcuts;
	const auto onQ = shortcuts.translateKeycode("Q");
	ASSERT_NE(std::find(onQ.begin(), onQ.end(), EShortcut::BATTLE_END_WITH_AUTOCOMBAT), onQ.end());
	EXPECT_NE(onQ.front(), EShortcut::BATTLE_END_WITH_AUTOCOMBAT);

	EXPECT_TRUE(shortcuts.sharesBinding(EShortcut::ADVENTURE_QUEST_LOG, EShortcut::BATTLE_END_WITH_AUTOCOMBAT));
	EXPECT_TRUE(shortcuts.sharesBinding(EShortcut::MAIN_MENU_QUIT, EShortcut::BATTLE_END_WITH_AUTOCOMBAT));
	EXPECT_TRUE(shortcuts.sharesBinding(EShortcut::BATTLE_END_WITH_AUTOCOMBAT, EShortcut::BATTLE_END_WITH_AUTOCOMBAT));
	EXPECT_FALSE(shortcuts.sharesBinding(EShortcut::BATTLE_WAIT, EShortcut::BATTLE_END_WITH_AUTOCOMBAT));
	EXPECT_FALSE(shortcuts.sharesBinding(EShortcut::GLOBAL_CANCEL, EShortcut::BATTLE_END_WITH_AUTOCOMBAT));
}

TEST(ShortcutSharedBinding, NewGameEntriesHaveKeysOfTheirOwn)
{
	const ShortcutHandler shortcuts;
	const std::vector entries{EShortcut::MAIN_MENU_SINGLEPLAYER, EShortcut::MAIN_MENU_TOURNAMENT, EShortcut::MAIN_MENU_BATTLE,
		EShortcut::MAIN_MENU_CAMPAIGN, EShortcut::MAIN_MENU_BACK};
	for(size_t first = 0; first < entries.size(); ++first)
	{
		EXPECT_TRUE(shortcuts.sharesBinding(entries[first], entries[first])) << first;
		for(size_t second = first + 1; second < entries.size(); ++second)
			EXPECT_FALSE(shortcuts.sharesBinding(entries[first], entries[second])) << first << " " << second;
	}
}

// Escape and Enter accept a battle result; a replay discards it and has a key of its own.
TEST(ShortcutSharedBinding, BattleReplayIsNeverOnTheKeysThatCloseAWindow)
{
	const ShortcutHandler shortcuts;
	const auto onR = shortcuts.translateKeycode("R");
	EXPECT_NE(std::find(onR.begin(), onR.end(), EShortcut::BATTLE_REPLAY), onR.end());
	for(const auto closing : {EShortcut::GLOBAL_ACCEPT, EShortcut::GLOBAL_CANCEL, EShortcut::GLOBAL_RETURN})
		EXPECT_FALSE(shortcuts.sharesBinding(closing, EShortcut::BATTLE_REPLAY));
}
