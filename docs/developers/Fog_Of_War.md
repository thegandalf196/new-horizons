# Fog of War

## Status

Under construction, planned for 0.98. Without developer settings nothing of it
exists for a player: no option, no change on the map or the minimap, no field in
saves or start options. The accepted gameplay rules are in the private design
library; this page describes the engine side and the contracts that later steps
build on.

| Developer setting (`newHorizons.`) | Default | Effect |
| --- | --- | --- |
| `sightWatchStage` | 0 | 1 counts what is seen now, 2 also hides heroes and boats out of sight |
| `fogOfWarPreview` | false | adds the **Fog of War** row to the NH Options tab and draws remembered land dark while the stage is not 0 |
| `sightWatchCheck` | false | counts everything again at each turn start and reports differences |

The row of the preview sets `sightWatchStage` to 0 or 1 on this computer. The
stage is read when a match starts or loads. It is not a match rule yet: it is not
sent to the host, not saved, and not part of "Use as default" or "Restore
defaults". The rule and its save field come with the step that hides something.

A tile has three states for a team:

| State | Meaning | Source |
| --- | --- | --- |
| Never explored | Black, as always | `TeamState::fogOfWarMap` is 0 |
| Remembered | Explored, and nothing of the team watches it | `isSeenNow` is false |
| Seen now | Explored and watched | `isSeenNow` is true |

With the rule off, explored land counts as seen now.

## Drawing remembered land

The map and the minimap ask `CGameInfoCallback::isSeenNow`, and
`distinguishesRememberedLand` whether there is anything to tell apart.

- `rememberedLandTone` (`client/render/RememberedLandTone.h`) is the one place for
  the colours.
- `MapRendererRememberedLand` draws the land of a remembered tile into a software
  canvas, darkens it through a mask with the ragged shape of the shroud, and copies
  it to the map. The render driver cannot take colour out of a picture, so this
  also happens with GPU drawing. Only tiles that changed are drawn again. The
  canvas holds many tiles and `MapViewCache` uploads them together: one upload per
  tile made the map work several times slower.
- The route and the overlays are drawn afterwards and stay bright.
- A tile beside unexplored land that is watched up to the border keeps the plain
  black shroud.
- The View spells that show the whole terrain, the puzzle map and spectators see
  no remembered land.
- The minimap follows `getSightRevision`, because land goes out of sight without
  any news about its tiles.

## Counting what is seen

`SightWatch` (`lib/gameState/SightWatch.h`) is a member of `CGameState`, so the
simulation and the client each keep one and derive the same answer from the same
packs. For every team and tile it holds three numbers:

- `all`: everything of the team that watches the tile;
- `nearby`: the part of it no more than two tiles away;
- `dark`: the areas that darken the tile for the team.

A tile is seen now when it is explored and `(dark ? nearby : all) > 0`. An area
that appears or ends therefore changes only its own tiles; no watcher is
recounted.

`SightWatch::watchRadius` is the one place for the radii: heroes keep their sight
radius up to `HERO_WATCH_LIMIT`, towns follow the `TOWN_WATCH` table by their
walls, other owned objects keep their sight radius. Exploring still uses
`getSightRadius()`.

`CGameState::apply` calls `follow` after each pack. A new pack that moves an
object, changes its owner, adds or removes it, or changes a radius without
changing a bonus node has to be added to `SightWatchPackVisitor`. Bonus changes
are found through the tree version of each hero and town, looked at after packs
that report a changed bonus graph. Every new day looks at all of them, because a
sight item put on the day before begins to count at dawn without such a change.

The developer setting `newHorizons.sightWatchCheck` counts everything again at
each turn start and logs an error that names the missed source. Switch it on in
headless games after changing packs or sight. `SightWatchTest` makes the same
comparison after every step.

## State to save

The counts are derived. They are never saved and are built again at start and load.
Two lists in `SightWatch` are not derived, because the visit that caused them is
over. They are not saved yet, and nothing in the game adds to them yet. The first
rule that does must save them in the same change:

| List | Key | Value | For |
| --- | --- | --- | --- |
| `timedWatches` | team, centre, radius | last day | Observatories, Eyes of the Magi |
| `darkAreas` | spared team, centre, radius | last day | the Cover of Darkness map object |

- Repeating an entry keeps the later last day, so a renewed visit adds no second
  watcher. An entry holds through its last day and ends with the next `NewTurn`.
- Save them as two maps in `CGameState`, after the teams, and load them before
  `SightWatch::start`. Take the next free save version when the change lands. An
  older save loads with both lists empty.
- Add entries through a pack applied by the simulation and the client. A replay
  then gives the same state.
- The darkness of a Necropolis building is not saved. It follows from the town,
  its owner and its `DARKNESS` bonus, and is to be kept beside the watching
  objects, without a last day.
- `FULL_MAP_DARKNESS` should become one flag per team, not a painted area.
- What a team remembers of objects and heroes is a separate list, still to be
  designed with the rule that hides them.

## Where unseen things still show

Stage 2 of the switch hides heroes and boats on remembered land from the
information callbacks. That is a measuring aid, not yet the rule. These paths go
around it and have to be closed before the rule can hide anything:

- `CPathfinderHelper` and `evaluateAccessibility` read the live objects of a tile;
- a town pointer gives its live visiting and garrisoned hero;
- `TerrainTile` lists the ids of the objects standing on it;
- a removed hero is announced to every computer player;
- the adventure map, the world view and the minimap draw live objects;
- the object search and the Keymaster and Obelisk popups read live objects;
- `CGObjectInstance::isVisibleFor` asks only whether the land is explored.
