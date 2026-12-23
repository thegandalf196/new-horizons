/* New Horizons bug report trail. GPL-2.0-or-later; see license.txt. */
#pragma once

#include <string>

class CCallback;

/// Writes the few log records a later report needs: what game is running and
/// what the player last did. They are ordinary INFO records, so a retained
/// session log carries them and nothing else has to survive a crash.
/// Nothing here names a person; map and save names are the game's own.
namespace bugReport
{
/// One high-level step: "turn start", "quickload Saves/x/Quicksave", "battle start".
void noteAction(const std::string & phrase);
/// One fact about the running game, replacing the earlier value of the same key.
void noteContext(const std::string & key, const std::string & value);
/// Notes that a game opened (or which save was loaded from the menu), then its
/// map, players, rules in force and screen. Call once a game's interface exists.
void noteGame(const CCallback & game);
/// The date at the start of a turn.
void noteDate(const CCallback & game);
}
