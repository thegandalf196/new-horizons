# Fog of War

## Status

A match option in the Options window of a new game (NH Options). The accepted gameplay rules are in the private
design library; this page describes the engine side and the contracts that later steps
build on.

- `ExtraOptionsInfo::FOG_OF_WAR_DEFAULT` alone decides whether new games start with it.
- The host captures the request into `CGameState::fogOfWarEnabled` when a match begins. It
  is saved, and never changes afterwards. A save from before the option loads with it off.
- Campaign scenarios start with it off, unless the player switches it on in the Extra Options
  of the campaign screen. The client keeps that choice for the next scenarios.
- A match with the option on runs at stage 2, one without it at the stage of the
  developer setting.
- `--fog-of-war on|off` asks for it in a `--testmap` game.

| Developer setting (`newHorizons.`) | Default | Effect |
| --- | --- | --- |
| `sightWatchStage` | 0 | for matches without the option: 1 counts what is seen now, 2 plays them with the whole rule |
| `sightWatchCheck` | false | counts everything again at each turn start and reports differences; also checks what is remembered of objects |

The stage is read when a match starts or loads.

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

## Drawing remembered objects

At stage 2 the map, the world view and the minimap show the objects as the player knows them.

- `MapRendererContextState` holds the objects that are drawn. It starts from
  `CGameInfoCallback::getKnownObjects`, and `shownObject` finds the picture for an id: the
  stand-in, or the live object.
- The puzzle map needs no memory: it draws the terrain and the scenery, never an object that
  can be visited. The View spells list objects as they are now, but only on unexplored land
  (`ViewWorldEffect`); on explored land they show what the player remembers.
- `MapViewController::followMemory` runs before the map is drawn. When `getMemoryRevision`
  has changed it exchanges the objects that the player now knows otherwise. An object in an
  animation is left alone until the animation ends.
- What happens out of sight has no animation and no sound, and the camera does not follow it
  in the turn of a rival. `CGameInfoCallback::isSeenNow(object)` answers whether the player
  watches any part of an object.
- A remembered object stands still.
- Notices about removed and new objects, changed properties and town visits go only to those
  who see the object (`watches` before a change, `isToldLive` after it, in
  `NetPacksClient.cpp`).
- The View spells show what is there now.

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

## Remembering objects

`RememberedObjects` (`lib/gameState/RememberedObjects.h`) sits beside `SightWatch`
and is kept while the stage is not 0. What a team remembers of an object is the live
object, unless the team has a record for it. A record holds the old picture (type,
subtype, place, appearance, owner), or nothing when an object appeared unseen. At stage 1
nothing reads the records.

- `CGameState::apply` calls `prepare` before each pack, which keeps the old picture
  and the teams that see it, and `follow` after it. A new pack that adds, removes or
  moves an object, or changes its owner, type or appearance, has to be added to
  `RememberedObjectsPackVisitor`.
- A record is made only for a team that explored the place and did not see the change.
  Who saw the place just before the change knows it: a player learns who took a mine
  that was watched only by its own flag.
- A record ends when the team sees any tile of the live object. If it sees the
  remembered place while the object is somewhere else, only "not known" remains. Land
  that a pack uncovers counts as seen for that moment.
- Land that turns black again, as the darkness effects still make it, is forgotten
  together with the objects on it.
- Records are looked at only when they can end. `SightWatch::cameIntoView` lists the
  tiles a pack brought into view, and each team marks the tiles of its records.
- Heroes and boats leave no picture. Out of sight they are gone; see [sightings](#last-sightings-of-heroes).
- The day of an unseen change is not kept, because showing it would tell that
  something happened.

`sightWatchCheck` also keeps a complete second memory, `RememberedObjectsCheck`. It
looks at the whole map after every pack and does not depend on the list of packs. Each
turn start compares the two and logs every object that differs.

## Answering from memory

At stage 2 each team has a `RememberedMap` (`lib/gameState/RememberedMap.h`): the live
map, except for the tiles and objects that the team knows otherwise.

- The callback of a player asks `knownMap()` first. The simulation, spectators and every
  player at stages 0 and 1 have none and are answered from the live map.
- `calculatePaths` and `beginPaths` give this map to the route search, so a route leads
  through a guard that was beaten unseen only as a fight, and past a hidden hero as if
  nobody stood there. The simulation still moves heroes on the live map and stops them
  at what they did not know of.
- An object that changed unseen is answered by a stand-in, a copy made just before the
  change. A stand-in never changes. Every record with a picture has one. So has an object
  that looks as before but was used, emptied or manned out of sight; a pack that does such
  a thing has to call `expectAct` in `RememberedObjectsPackVisitor`.
- Towns of other teams are copied as soon as they go out of sight, because they change in
  too many ways. The copy forgets the heroes in the town. The troops of a hero in the
  garrison stay with it, so the town is not taken for empty.
- What the calendar does to objects without an owner is no secret: weekly growth shows, and
  an object that begins anew loses its stand-in (`expectRenewal`). Wandering monsters have
  no stand-in for their numbers either.
- A stand-in that is no longer needed stays in memory for another day, since somebody may
  hold a pointer to it. Pointers to objects must not be kept from turn to turn.
- `getObj`, `getObjInstance` and `getTownInfo` all answer this way. `getTownInfo` looks the
  town up again, so an old pointer to the live town tells nothing new.
- A caravan is planned on the same map (`caravans::plannedRoute`): the estimate, the server's
  answer to a dispatch and to a redirection. The caravan itself travels on the live one, and
  waits as `Blocked` when it finds no way there. A refusal must never tell what the team has
  not seen.
- A neutral army can be counted only while it is in sight.
- New questions about tiles, objects or guards have to be answered through `gameInfo`, and
  a new virtual question of that kind needs an answer in `RememberedMap`. A search that
  reads `CMap` directly tells the truth to everybody.
- `CMap::showObject` and `hideObject` take down the tiles they change. A new way to put an
  object on a tile has to do the same.
- `getMemoryRevision` changes whenever one of these answers changes because of the memory
  or because somebody appeared or went out of sight. Pointers to tiles and objects, and
  routes, may be kept only while it stays the same.

`sightWatchCheck` compares each of these maps with one built anew at every turn start. It
also compares the contents of every object out of sight at the start and the end of each
turn, and logs an error when a team would be told of the difference.

## Last sightings of heroes

At stage 2 `HeroSightings` (`lib/gameState/HeroSightings.h`) keeps for each team where it lost
sight of a rival hero: the place, the day, the hero and owner, and the army in the words for
quantities that a player sees. A hero in disguise leaves no army.

- `follow` does nothing while the heroes on the map, the sight counts, the explored land and
  the day stay the same. Otherwise it compares the heroes in view with those before, so it needs no
  list of packs.
- A sighting ends when the team sees the hero again or hires them, when the place comes into
  view again or turns black, or after `LAST_DAYS`. Going into a town or falling in sight makes none.
- The interface and the AI read the same record through
  `CGameInfoCallback::getHeroSightings`. `getSightingsRevision` tells when to look again.
- The map draws a faded hero or boat there (`client/adventureMap/HeroGhosts.h`). It has the
  number of the real hero, exists only in `MapRendererContextState`, and gives way as soon as
  the player sees the hero.

## State to save

The counts are derived. They are never saved and are built again at start and load.

What a team remembers is not derived, so a save keeps the records and the stand-ins of
`RememberedObjects` (`NEW_HORIZONS_REMEMBERED_OBJECTS`). `start` takes over what was
loaded, as far as the stage in use needs it: stage 1 drops the stand-ins, stage 0
everything. A game saved at stage 1 has no stand-ins, so stage 2 begins without its
remembered pictures. The stand-ins are read apart from the world, so that they do not join
its tree of bonuses. The last sightings of heroes are saved beside them.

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

## Where unseen things still show

- A removed hero is still announced to every computer player, so that none keeps a pointer
  to it.
- `getObjInstance` with the id of an object on land that was never explored finds it.
- `CGObjectInstance::isVisibleFor` asks only whether the land is explored. Ask the callback
  instead.
