# Tournament mode

Two sides, one hero each, and a best-of series of fights on days set before the match.

| Part | Place |
| --- | --- |
| Request, schedule, score, attacker | `lib/tournament/Tournament.h` |
| Seats, heroes and teams of a new world, end of the match | `lib/tournament/TournamentSetup.cpp` |
| State put back after a fight | `lib/tournament/FightSnapshot.h` |
| Announcement, fight, result, turn order | `server/processors/TournamentProcessor.h` |
| Return of a hero beaten by neutral troops | `server/processors/TournamentReturn.h` |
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

## Random maps without contact

A template with `"sealedLands" : true` has two groups of zones without a passage between them,
one player in each. `CMapGenOptions::setSealedLands()` is the player's choice: when it is on, only
such templates are offered, and ordinary random maps never get one.

`rmg::SealedLands` (`lib/rmg/SealedLands.h`) does the work when all zones are filled:

- Every tile that touches the other land becomes a protected adventure barrier. The rules for
  those (`NewHorizonsProtectedMobility.h`) stop flight and Dimension Door in the server, the
  pathfinder and the AI, and they are saved with the map.
- The finished map is checked: no water, no teleporter between the lands, no gap in the barrier,
  no way on foot, and the towns and mines of the template present and within reach on both sides.
- A map that fails is made again from the next seed, up to `CMapGenerator::SEALED_LANDS_ATTEMPTS`
  times. The log names each fault. After the last attempt the player gets an error.

The templates are in `Mods/new-horizons/Content/config/templates/`. Twin zones follow the same
rules (`minesLikeZone`, `treasureLikeZone`, `customObjectsLikeZone`), but their contents are rolled
separately. They ban Prisons, Cartographers and Obelisks. A Grail lies somewhere on the map as on
any other, but without Obelisks nothing leads to it.

`CGameInfoCallback::areSealedApart()` tells whether two places can never reach each other.
The AI does so before it explores toward a town it sees over a border.

The survey `SealedLandsGeneratorTest.DISABLED_Survey` counts refused maps and measures the time.

## Richness of random maps

`rmg::MapRichness` (`lib/rmg/MapRichness.h`) holds what the player wants more or less of. It serves every
random map; a Tournament setup only starts from other levels (`MapRichness::forTournament()`: many mines,
near the towns). The table `MapRichness::rows()` lists the options with their levels. The window
(`client/lobby/MapRichnessWindow.h`), the settings and the saves all read that table, so a new option needs a
row, its texts under `vcmi.mapRichness` and one place in the generator that asks for it.

- **Mines** multiplies the mines of each zone. Gold grows only at the highest level. Few takes away
  half of the mines of a zone, but a start zone keeps its first Wood and Ore mine. The seed of the map decides which
  ones go, and zones that hold the same lose the same, so both sides of a Tournament map stay even.
- **Mines near the town** moves one mine of each rare resource from the neighbouring zones into the start zone
  and the nearest Gold mine into a neighbour. A mine that several start zones could claim stays, and each of
  them gets one. Inside the start zone the mines are spread as usual: packed around the town, they and their
  guards would close it in.
- **Mine guards** at None places mines without troops beside them. Weak halves the number of troops and Strong
  doubles it; the troops are the same kind, and a mine without a guard gets none. Guards between zones remain.
- **Treasure** changes how many piles each zone gets, not what one is worth. Many is part of
  `zonesOf()`, because it needs open land. None and Few are applied when the piles are placed: the generator closes
  up a zone that asks for little treasure, and its mines would find no room.
- The other options change how often a treasure is of their kind (`optionOf()`, `ObjectPool::applyRichness()`).
  Many raises the chance that it is chosen, and lets a zone hold two of a bonus place instead of one. None and
  Few leave the place of a chosen one empty: if another kind took it, a map without artifacts would fill up with
  Black Markets. An object the template bans stays banned. Taverns, Sanctuaries, markets and shrines belong to
  no option.

A template may start from other levels and allow only some of them
([Random_Map_Template.md](../modders/Random_Map_Template.md)). `RichnessRules` holds that. The window blocks the
other levels, and `CMapGenOptions::finalize()` replaces a choice the template does not allow, which matters when
the template is drawn at random.

`zonesOf()` works out the zones once, before anything is placed. `SealedLands` checks the finished map against
the same zones, so a map that lacks a promised mine is made again at every level.

Maps are made on one thread (`singleThread` in `config/randomMap.json`). With several threads the order in
which zones draw from the random generator varied, and the same seed made another map each time.

The surveys `SealedLandsGeneratorTest.DISABLED_Survey` and `DISABLED_OrdinarySurvey` read the levels from
`NH_SEALED_LANDS_RICHNESS`, a JSON object such as `{"mines":"many"}`.

## A hero beaten by neutral troops

With `Match::heroesReturn()`, the default, such a hero reappears in the nearest own town that
has no visiting hero. It keeps its level, skills, spells and artifacts. The army is lost, and so
is the movement of that day. The same holds after a retreat, a draw, and a victory that leaves
no troops. Without such a town, or with the option off, the hero and the match are lost. A hero
beaten by the rival's outside a scheduled fight never returns.

`BattleResultProcessor::battleFinalize()` calls `tournamentReturn::bringHome()` for both sides
after the battle has ended and before it looks for a winner. The hero is the same object with
the same id, now elsewhere on the map: a query that goes on after a battle has to check where
its hero stands. A side whose hero has no troops on the morning of a fight loses that fight.

## Running one without a player

`--headless --testmap=MAP --tournament=3 --tournament-days=7,14,21`

`--tournament-return=off` lets beaten heroes be lost.
