# Tournament mode

Two sides, one hero each, and a best-of series of fights on days set before the match.

| Part | Place |
| --- | --- |
| Request, schedule, score, attacker | `lib/tournament/Tournament.h` |
| Seats, heroes and teams of a new world, end of the match | `lib/tournament/TournamentSetup.cpp` |
| State put back after a fight | `lib/tournament/FightSnapshot.h` |
| Announcement, fight, result, turn order | `server/processors/TournamentProcessor.h` |
| Editing the days by first day and interval, for any lobby screen | `lib/tournament/FightSchedule.h` |
| The two seats that play, for the world and the lobby | `lib/tournament/TournamentSides.h` |
| Mode chosen in the main menu, and the match its lobby opens with | `client/lobby/NewGameMode.h` |
| Schedule window, and the read-only line of saved and running games | `client/lobby/TournamentOptions.h` |
| Score upon the info box of the adventure map; in a corner where the layout has no `adventureTournamentCounter` | `client/adventureMap/TournamentCounter.h` |

## Reading it

`IGameInfoCallback::getTournament()` returns the match, or `nullptr` in an ordinary one.
`daysUntilNextFight(today)`, `nextFightDay()`, `getDays()`, `wins(player)`, `winsNeeded()`,
`rivalOf(player)` and `attacker()` answer what the interface and the AI need.

## One hero per side

The world sets both hero limits (`HEROES_PER_PLAYER_*_CAP`) to 1 and Governors to off, so
taverns, prisons, the interface and the AI follow the rules they already ask. Extra heroes
of a side, and all heroes of seats that do not take part, leave the map with what they carry.

## A fight

A fight is due on the morning of its day, before anybody's turn.
`TurnOrderProcessor::tryStartTurnsForPlayers()` holds the turns while
`TournamentProcessor::holdsTurns()`. The battle carries `BattleInfo::tournamentFight`.

`TournamentFightEnded` replaces every packet that applies the results of an ordinary
battle. It removes the battle, records the result and restores `FightSnapshot`. Code that
writes to a hero, an artifact or a player **during** a battle, outside `BattleInfo`, must be
covered by that snapshot.

No game can be saved in battle, so the snapshot is never saved. A fight that is due when a
game is loaded starts then.

## Running one without a player

`--headless --testmap=MAP --tournament=3 --tournament-days=7,14,21`
