# Serialization

## Current save boundary

The current writer uses format **1229**, `NEW_HORIZONS_MAP_RICHNESS`. The minimum accepted format is
**1228**, `NEW_HORIZONS_CHAMPION_CLASSES`. The loader refuses every earlier save and asks for a new game.

### Richness of random maps

Format 1229 appends the player's richness choices to `CMapGenOptions`
([Tournament.md](Tournament.md#richness-of-random-maps)). They are written as names, option to level,
so a new option or level needs no new format; a name the reader does not know counts as Normal. A save of
format 1228 reads every option as Normal, and a writer of that format refuses any other level.

### Champion classes

Format 1228 appends the id of the chosen champion class to the hero, and the captured hero rules
hold the two classes of its base class with their level and bonus rows. The rows of the chosen class
are ordinary hero bonuses of the source `CHAMPION_CLASS`: they are saved with the hero and never added
again when it is loaded. The open question is the choice kind `CHAMPION_CLASS` of the hero's waiting
choices. A match of an older format captured no classes, so its saves are refused.

### Stances

Format 1227 appends the stance in force to each side of a battle (`SideInBattle::stance`, written
by `BattleInfo`) and the opening stance to each hero (`CGHeroInstance::openingStance`). It comes
with ruleset 5 of the hero commands, which older saves do not carry.

### Hero attributes on the small scale

Format 1226 removed one number from the hero, the Spell Power counted by the former
Battle-Tested specialty. Specialties that raise an attribute are computed from the hero's
level (`PrimaryByLevel.h`) and nothing of them is saved. The captured hero rules hold version 4
class profiles, whose attributes are about one twentieth of the earlier ones.

### The hero seed of a match

Format 1226 also appends one number to `GameRandomizer`: the hero seed, fixed when the match begins.
What a hero's level decides at random follows from that seed, the kind of draw, the hero and the
level, and from nothing else (`heroLevelDraws::seed`,
[HeroLevelDraws.h](../../lib/callback/HeroLevelDraws.h)). Before it, a hero's random stream was
created from the global generator at the first level, so loading a save and doing something else
first changed the offer. A new draw gets its own `Kind`; the values are part of saved matches
and are never renumbered.

### Return of beaten tournament heroes

Format 1225 appends to the tournament request and to the match whether a hero beaten by neutral
troops returns to a town ([Tournament.md](Tournament.md#a-hero-beaten-by-neutral-troops)). An older
save reads the option as off, the rule its match began with, and a writer of an older format refuses
it when it is on.

### Random maps without contact

Format 1224 appends to `CMapGenOptions` whether the sides are kept apart
([Tournament.md](Tournament.md#random-maps-without-contact)). An older save reads the option as
off, and a writer of an older format refuses it when it is on. The border itself is the list of
protected barriers of the map, which saves and `.vmap` files already hold.

### Three difficulty choices

Format 1223 appends the starting resources of the human and of the computer players (`EStartingResources`,
[DifficultyChoices.h](../../lib/DifficultyChoices.h)) to `StartInfo` and to `HighScoreParameter`.
`StartInfo::difficulty` keeps its place and is the chess piece alone. An older save has one level for
all of them (`difficultyChoices::ofLevel`), so its map objects and rating stay the same. `StartInfo` also
appends `savedBeforeChoices`, true for a match that an older format began: `getComputerPlay()` is then King,
the play it had, until a piece is chosen anew. A writer of an older format refuses other `StartInfo`s:
any piece but King in a newer match, and choices that are not those of one level. The lobby sends the
resources with `LobbySetStartingResources` (type 340).

### Reserved slots of town merchants

Format 1222 appends to every town the slot that its Artifact Merchant keeps this week for a
combination artifact (`MerchantReservation`). In an older save every slot is an ordinary one
until the next week begins.

### Tournament

Format 1221 appends the optional tournament request to `ExtraOptionsInfo`, the optional
`tournament::Match` (sides, days and fights so far) to the world options after the Fog of
War switch, and the tournament mark to `BattleInfo`
([Tournament.md](Tournament.md)). An older save loads as an ordinary match.

### Last sightings of heroes

Format 1220 keeps where each team last saw the rival heroes that are out of its sight
([Fog_Of_War.md](Fog_Of_War.md#last-sightings-of-heroes)). The list is empty while Fog of
War is off, and it starts empty in an older save.

### Structures that take a flag

Format 1219 appends to every rewardable object whether it takes a flag, and its
`WeeklyPayment` ([WeeklyPayment.h](../../lib/mapObjects/WeeklyPayment.h)): which of the
rewards rolled for this week was paid, and which bonuses visiting heroes took from it.
The owner is the ordinary owner of a map object. An older save has no flags: content
says which objects take one, and they load unowned with nothing recorded for the week.

### What teams remember

Format 1218 keeps what each team remembers of objects out of its sight
([Fog_Of_War.md](Fog_Of_War.md#state-to-save)). The list is empty while Fog of War is
off. An older save has no such list: what is explored is remembered as it stands when
the save is loaded.

The same format appends the match-wide Fog of War switch (a boolean) to the world
options after Day's March, and an optional new-game request to `ExtraOptionsInfo`
after the Caravans request. The host captures the request into the world during
initialization; loading never reads it again. Older saves load with the rule off,
whatever new games start with. A writer of an older format refuses the rule or a
request for it when it is on.

### Bonus types of artifacts

Format 1217 adds the bonus types that begin with `SCHOOL_SPELL_POWER`. They stand at the
end of `BONUS_LIST`, so every older save keeps its numbers, and a writer of an older format
refuses them. The effects of an artifact type are read from the content and not from the
save. Only `instanceBonuses` are stored with the item: a save from format 1216 or earlier
takes the current values when it loads.

### Worn items and the day

Each hero stores how much of the Movement they have now comes from worn items
(`ItemDay`, [ItemDay.h](../../lib/mapObjects/ItemDay.h)): land or sea,
and an amount per artifact type. `recordRefill` writes it anew whenever Movement is set
or rescaled from a daily limit: each morning, on boarding and landing, in the tavern, and
for a refill during the day (`SetMovePoints::dailyLimitRefill`, Pursuit March). Each item
then accounts for its part of the limit, in the proportion of the limit that the hero has.
A new place that refills Movement from the limit must do the same. A fixed gift of
Movement goes through `recordGift` and gives the items no part. A packet that
changes equipment takes away the recorded amount of an item that comes off, once
after the complete packet, and removes it from the record. An item that takes the place of
the old one in the same packet covers the loss, as far as its own amount goes; an item in
another place covers nothing. Without the record a save
could not tell boots worn at the refill from boots put on later, which cost nothing.

`ItemDay::worn` notes the items worn when the day began, with the parts inside assembled
ones. `beginDay` writes it at dawn; a refill, boarding or a stay in the tavern does not. An
effect on the map that is no amount (today sight from items) counts only if the item is in
this note and is worn now. New effects of that kind ask `beginsTomorrow`. Format 1215 has
no note, and every item worn at the load then counts.

A way to travel (flight, water walking, free boarding, protection from whirlpools; the list
is in [TravelItems.cpp](../../lib/mapObjects/TravelItems.cpp)) works at once, but an item
serves one hero a day. `CArtifactInstance::servesToday` names that hero from the first
time the item or a part of it is worn until the next dawn, and `CGHeroInstance::acceptsBonus`
refuses the bonus to any other hero. Format 1215 has no such name; the item then serves the
hero who wears it at the next change of equipment.

Each hero has two outfits (`HeroOutfits`,
[HeroOutfits.h](../../lib/entities/artifact/HeroOutfits.h)): which one is worn, and the
other one as artifact instances in their places. The items themselves are always in worn
places or in the backpack, so an instance that is no longer with the hero as a whole item is
simply missing from the outfit. `newHorizonsOutfits::plan` decides all moves of a switch
before the first one, and the costumes of a player use the same plan with artifact types.
Format 1215 has no outfits; outfit I is then worn and outfit II begins as its copy.

A hero from format 1214 or earlier has no record. Every item worn at that moment then
counts as worn since morning. A writer of an older format omits the record.

### Pending hero choices

Since format 1214 each hero stores the choices of its gained levels (`HeroChoiceQueue`,
[HeroChoices.h](../../lib/entities/hero/HeroChoices.h)). A level applies its
attributes when it is gained and queues its choice. No query opens.

- `current` is the oldest choice with its materialized offer: kind, number, Skills,
  perks or four offers, whether a reroll is left, whether the player put it off,
  and an answer that arrived during a battle.
- `levels` holds the later levels: level number, attribute gains and an offer seed.
- `owedPerks` holds perk tiers that an outside Skill grant still owes.

**Offers do not depend on when they are opened.** The offer seed follows from the
[hero seed of the match](#the-hero-seed-of-a-match), the hero and the level, and it alone drives the draws of
that level's offer (`GameRandomizer::withHeroOfferSeed`). A reroll uses the same
seed with a fixed mask. A later level's offer is drawn when the earlier choice is
made, because it depends on the Skills the hero has then. An offer is drawn again,
under a new number, only when an outside Skill grant leaves none of its options legal.

The client answers with `HeroChoiceReply` (type 334): hero, number and option. No
option means "later". The server checks the owner, the number and the option
(`newHorizonsLevelUp::isValidOption`), and replicates the result with
`HeroLevelGained` (332), `HeroChoiceUpdate` (333) and the existing offer packs.
An answer sent during a battle is stored on the hero and applied after it, so
a replayed battle or a load cannot lose it. Packets 273 and 313 are retired.

The choices stay with the hero through defeat, dismissal, prison, a new owner and
the next campaign scenario. A new owner is asked under a new number, so that a late
answer of the former owner is refused.

A format 1213 or earlier save loads with nothing pending. The level-up offers it
stored in the game handler become the hero's current choice. An older writer
refuses a hero with a waiting choice.

### Inspected neutral armies

Since format 1213 each neutral wandering army
(`CGCreature`) stores the set of players who saw its exact numbers in the question
before a fight (`inspectedBy`). The client reports it with `InspectNeutralArmy`
(type 331), and the server answers with `SetObjectProperty`
(`NEW_HORIZONS_ARMY_INSPECTED`, the player). A format 1212 or earlier army loads with
nobody in the set. An older writer refuses an army with a non-empty set and the
property update.

Format **1212** is `NEW_HORIZONS_HAZARDOUS_BEASTS`. Perk captures carry the
`hazardousBeastsPolicy` marker: the Fortress Skill `new-horizons:bulwarkOfTheMire`
is Handling of Hazardous Beasts and Shroud of Nighon has Permanent Shadow. An older
writer refuses the marker and an older reader rejects it. A capture without the
marker, from format 1211 or earlier, is converted when the server loads it
(`CGameState::migrateHazardousBeasts`, `NewHorizonsHazardousBeastsMigration.h`): both
Skill blocks and Bron's and Broghild's starting perk rows take the shipped ones,
Bulwark perks are refunded so their tiers reopen as offers, and Vanish becomes
Permanent Shadow. A failed conversion leaves the game on its recorded rules.
Format 1212 also admits the `BEAST_ABILITY` and `IGNORES_OPPORTUNITY_ATTACKS`
bonus types: `Bonus::serialize` refuses them for a writer of an older format,
and in-process owned copies use the matching `hazardousBeastsBonuses` profile.
The kingdom's recruitment ledger (`newHorizonsEstates::KingdomState`) gains an
eighth slot, Domestication's cumulative Gold; a format 1211 or earlier ledger
loads its seven Conscription slots and an empty eighth. Battle state of the
Hazardous Beasts abilities lives in hidden one-battle `BEAST_ABILITY` records on
the stacks, so it needs no unit-state fields.
Format 1211, `NEW_HORIZONS_OPPORTUNITY_ATTACK`, added the per-round attacks of
opportunity counter; format 1210, `NEW_HORIZONS_UNIFIED_ACTIVATION`, the Holding
stance and the moved-this-activation state.

Format **1209**, `NEW_HORIZONS_RESISTANCE_RULES`, was the minimum accepted format before 1226. Every new game since captures the
Resistance block of the magic rules. Format 1208, `NEW_HORIZONS_CLEAVE_STATE`: a binary
stack descriptor carries the unit's Cleave use of its current activation; read
from an older format it is unused, and an older writer refuses a unit that has
used Cleave. Format 1207, `NEW_HORIZONS_MAGIC_SHOT_AND_GROUNDING`, admitted the
`MAGIC_SHOT` and `SPELL_GROUNDING` bonus types, as format 1206,
`NEW_HORIZONS_RESISTANCE`, admitted `RESISTANCE` and `RESISTANCE_PENETRATION`:
a writer of an older format refuses a bonus of a type its format does not know,
and in-process owned copies use the matching `magicShotAndGrounding` or
`resistanceBonuses` profile. `BattleStackAttacked` carries the damage
kind named by its producer; read from an older format it is unclassified, and
a value that names no kind is refused. Every supported save now starts at a
format that knows these types, so `Bonus::serialize` no longer guards bonus
types by format.

Format 1205 is `NEW_HORIZONS_REINFORCED_MACHINES`. Heroes captured from the installed perk
rules carry `supportMachinePolicy` 2 (doubled Cart and Tent hit markers, two
per melee strike) and `sylvanTacticsPolicy` 6 (Fleetfoot after each Wait).
`SylvanTacticsState` gains `fleetfootAfterWait`, `fleetfootActivation` (the
stack whose activation resumed from a Wait) and `fleetfootResumed` (the stacks
whose Wait already resumed this round); older saves load them empty and
keep their captured marker and first-activation Fleetfoot rules. An older
writer refuses either capture or a set Fleetfoot field, and an older reader
rejects the captures. Format **1204**,
`NEW_HORIZONS_TOWN_NAME_SPECIALIZATIONS`, added per-town specialization name
provenance and weekly visit tracking for Heroes V–model town-name
specializations across all 144 town names (supported older saves retain their
captured specialization state). Format **1203**,
`NEW_HORIZONS_ON_HIT_CART_EFFECTS`, added per-unit `CartIgnitionState` for
Inferno's Hellforge burning-hex effect (hex, damage, source, armed). Older
stack descriptors and unit updates reject active ignition state and clear it
on load. Format **1202**, `NEW_HORIZONS_ELEMENTAL_TIDES`, adds no field:
heroes captured from the installed perk rules carry `elementalAttunementPolicy`
version 2 (Elemental Tides) and its perk roster; saves before 1202 keep version
1, the spell-cast Attunement and its perks. Tide bonuses, the Water slow and
Swell use existing bonus types and temporary hit points. An older writer refuses
a version 2 capture before writing the world, and an older reader rejects one.

Format **1201**,
`NEW_HORIZONS_TENT_ACTIONS`. A stack's Tent state (`TentRiderState`) is now the
Shaman's Yurt tonic: its share of removed HP in basis points, its HP cap and
whether the recipient's current normal activation armed it (unit-state JSON keys
`tentTonicBP`, `tentTonicCapHP`, `tentTonicArmed`). Formats 1177 to 1200 stored
seven faction Tent riders and their clocks; a reader discards them (their
mechanics are retired), and an older writer emits that empty layout and refuses
a held tonic. Unit-update packets with a tonic refuse older formats.

Format **1200**,
`NEW_HORIZONS_GOVERNOR_FACTION_PROGRAMS`. It adds eleven faction-program
project types (Post Horses, Royal Stables, Fountain Pilgrimage, Order of Fire
Adepts, Infernal Pact, Amplifier Attunement, Portal Attunement, War Seminars,
Ballista Crews, Blood Rites and Phoenix Rookery) to project and track keys, and
War Seminars receipts to the weekly allowances. The captured
`towns.governorRules.projectExpansionVersion` value 2 enables them and retires
Relay Stables, Gate Relay, Desert Waystations, Snow Roads, Brimstone
Stormclouds and Deep Portal from new matches; saves with value 1 or no marker
keep every project they offered. An older writer refuses value 2, its quote
rows, the new types or their receipts before writing the world, start, lobby
or map-information prefix. Fountain Pilgrimage stores its remaining combats in
the existing bonus `turnsRemain` field, so bonuses need no new field.

Format **1199**,
`NEW_HORIZONS_HOUSE_OF_WISDOM_REFRESH`. It appends each town's House of Wisdom refresh
month (the calendar month whose first day produced the current stock, 1 for the initial
stock) after the Elemental Nexus state, and a `refreshMonth` field to
`SetHouseOfWisdomScrolls` (-1 for a purchase or another stock change). Saves before 1199
load with month 0, so their first monthly refresh happens at the next month start. An older
writer drops the month without loss, because refreshes only happen on a month's first day,
and refuses a refresh packet.

Format **1198**,
`NEW_HORIZONS_STANDING_CART_EFFECTS`. It adds no saved field. The battle side's
Cart state (in `BattleStart`) carries the Soul Reliquary's souls and battle-start
Spell Power instead of the retired Quiver and Capacitor round receipts and the
Reliquary's restored-victim set; an older `BattleStart` is read with those
receipts discarded and an empty Reliquary. The Arcane Capacitor's shred travels
in the unit-state JSON with a default of 0.

Format **1197**,
`NEW_HORIZONS_GOVERNOR_ONLY_STEWARDS`. It adds no wire field: it protects
captured rule changes of 2026-12-07. Estates policy 3 (`estatesPolicyVersion`
in the perk rules) marks the Town Development package: stewards exist only as
governors, so a match with Town Development off has none and no active town
specialization, and the Stewardship perk raises Hall Gold by 20%. Clavius's
`graveProfiteer` hero-rule row replaces `lordOfTheCrypts`. The captured-rule
table refuses to write either to an older format and rejects an older format
that claims them. Saves before 1197 keep Estates policy 2 and Lord of the
Crypts: any hero may steward and specializations stay active, except in a beta
match of formats 1190 to 1196 started with an explicit Governors-off request,
which has no stewards and no specializations either.

Format **1196**,
`NEW_HORIZONS_SUPPORT_MACHINE_MARKERS`, adds no saved field. Ammo Carts and
First Aid Tents count hit markers (their creature Health was 2 until format
1205 doubled it; a capture without `supportMachinePolicy` is normalized back to
its original capacity at battle start, and a battle in progress in a save below
1205 has its capacity bonus rebased on load), and the
battle-only Spare Parts flag travels in the unit-state JSON with a default. A
`BattleStart` read from an older format drops the retired Reinforced Pavilion
Tent Health bonus, so an older replay's Tent has the base 2 markers. On load, a
world or hero whose captured Quartermaster table is the original one (its first
perk named Surgeon) takes the shipped names and texts; the revised table keeps
every perk identifier at its tier, so selections stay valid.

Format **1195**,
`NEW_HORIZONS_ELEMENTAL_NEXUS`, adds each town's Elemental Nexus state (the
growth mode, a validated wire value 0-4 for Rainbow, Air, Water, Fire and Earth,
and the absolute week of its last change, -1 for never) after the town's
specialization, plus the `ChangeElementalNexusMode` request (type 330) and the
`SetElementalNexusMode` update (type 329). Saves before 1195 load every town with Rainbow
and no change this week. An older writer refuses a town whose Nexus state is not
the default, and both packs refuse older formats.

Format **1194**,
`NEW_HORIZONS_SECRET_TUNNEL`, adds no field. Towns loaded from an older format
rebuild their building bonuses once, so a Stronghold Secret Tunnel grants its
sorties instead of the Escape Tunnel's retreat.

Format **1193**,
`NEW_HORIZONS_GOVERNOR_PROJECT_EXPANSION`. It adds the seven new Governor
project types (Tax Reform, Public Works, Commodity Exchange, Forestry, Armory
Drills, Scriptorium and Ossuary Rites) to project and track keys, and appends
the per-town weekly allowance receipts (Public Works orders, Armory drills and
Ossuary hit points) to the Governor
administration state after the Foundry receipts. The captured
`towns.governorRules.projectExpansionVersion` marker and its rule keys enable
the projects and the growth Fishery; saves before 1193 have no marker, offer
none of the new projects and keep the Gold Fishery. An older writer refuses
captured expansion rules, new project types or allowance receipts before
writing the world, start, lobby or map-information prefix. The
`GovernorAllowanceSpent` pack (type 328) requires this format.

Format **1192**,
`NEW_HORIZONS_CARAVANS_OPTION`, appends an optional new-game Caravans
request to `ExtraOptionsInfo` after the Day's March request. The world needs
no new field: initialization writes an off request into the captured
`caravans::Settings::enabled` flag, which every caravan format since 1181
carries. Loading never re-reads the request, so older saves keep their captured
rule (on unless the installed rules disabled caravans). An older writer refuses
a Caravans-off request before writing the world, start, lobby or
map-information prefix; on is the meaning of the absent field.

Format **1191**,
`NEW_HORIZONS_DAYS_MARCH_OPTION`, adds the match-wide Day's March switch
(a validated boolean, on by default) to the world header after the Leadership
mode, and an optional new-game request to `ExtraOptionsInfo` after the
Governors request. The host captures the request into the world during
initialization; loading never re-reads it. Saves before 1191 load with Day's
March on. An older writer refuses Day's March off in the world or a request
before writing the world, start, lobby or map-information prefix; on is the
meaning of the absent field. Stack march-left state keeps its 1168 encoding.

Format **1190**,
`NEW_HORIZONS_GOVERNORS_OPTION`, appends an optional new-game Governors
request (wire values 0 for off and 1 for on) to `ExtraOptionsInfo` after the
Leadership mode request. The world needs no new field: the host writes the
request into the map's existing `towns.governors` setting before map objects
initialize, and saves have carried that captured setting since 1183. Loading
never re-reads the request, so every older save keeps its captured value
(Beta 14 and later saves are on). Readers reject unknown request values. An
older writer refuses an off request before writing the start, lobby,
map-information or world prefix; on is the meaning of the absent field.

Format **1189**, `NEW_HORIZONS_LEADERSHIP_MODES`, adds the match-wide Leadership mode
(No, Soft or Hard; wire values 0, 1 and 2) to the world header after the
Leadership bypass, and an optional new-game request to `ExtraOptionsInfo`
after the neutral army start option. The host captures the request into the
world before map and hero initialization; loading never re-reads it. Readers
reject unknown mode values. Saves before 1189 load as Soft, so a 1188 save
with the bypass on loads as Soft plus its saved bypass. An older writer
refuses a non-Soft world mode or request before writing the world, start,
lobby or map-information prefix; Soft is the meaning of the absent field.

The published Beta 17 writer uses format **1188**,
`NEW_HORIZONS_LEADERSHIP_BYPASS`. It appends a default-off match-wide
Leadership efficiency bypass to the world header after the day. Supported
older saves load with the bypass disabled. An older writer refuses an
enabled bypass before writing the world prefix.

The existing `PlayerCheated` packet carries an optional bypass value at
1188. Absence leaves the match setting unchanged, and explicit false turns
the bypass off. Older packet readers clear this field. Older packet writers
reject any explicit bypass value before writing the packet payload. Both
endpoints must use the same format. The issuer retains the ordinary cheated
score flag even after disabling the bypass.

The published Beta 16 writer uses format **1187**,
`NEW_HORIZONS_GOVERNOR_TERRAIN_PROTOTYPES`. It captures terrain provisioning
rules and persists each Foundry's weekly Stores receipt. Foundries use the
existing project and Cart Stores packet IDs. The Cart Stores packet carries
the Foundry receipt and applies it with the refill. Earlier saves retain their
captured Cistern recovery and have no Foundry receipt. Earlier writers reject
enabled provisioning rules and Foundry state before the relevant prefix.
The Foundry has since been retired with Stores: saved ranks and receipts load,
save and keep their format guards, but no longer have an effect.
JSON map format 10 can capture these rules in `newHorizonsGovernorRules`.

Format **1186**, `NEW_HORIZONS_TOWN_SPECIALIZATIONS`, saves each town's
specialization ID and captures the definitions, development-based governor XP
coefficients and construction prerequisite rule in game settings. Town
level is derived from the existing building set. Earlier saves start without a
specialization and retain their captured governor XP and construction rules.
The format adds no network packet IDs. Both formats retain the 1177 semantic
codec for owned Bonus copies.

The published Beta 15 writer uses format **1185**,
`NEW_HORIZONS_FIRST_TAVERN_HIRE`.
It appends each player's remaining first paid Tavern hire availability. Fresh
players receive one 1,000 Gold hire. Successful Tavern recruitment consumes it
on both simulation and client state. Starting heroes, free grants and changes
in the owned hero roster do not consume or renew it. Earlier saves load with
this availability disabled. An older writer refuses an available discount
before writing a player or world prefix. Owned Bonus copies retain the 1177
semantic codec.

The published Beta 14 writer uses format **1184**,
`NEW_HORIZONS_GOVERNOR_PROJECT_TRACKS`. It retains five-rank regional and
faction programs, commissioned land targets, salted land, project focus and
Governor caravan dispatch reservations. Earlier supported saves keep the rules
captured in their own format.

Format **1183** introduced Governor administration as
`NEW_HORIZONS_GOVERNORS`. It captures Governor rules, persistent jurisdiction
claims, project progress and completed development, absolute appointment
deadlines, and any improved maximum wall or gate HP captured by an active
siege. Projects add packet IDs 326 and 327. Earlier saves retain their captured
rules, including the separate 1182 research preview.

The local Beta 13 Governor research preview uses format **1182**,
`NEW_HORIZONS_GOVERNOR_RESEARCH`. It captures the opt-in governor rules
and persists active and completed spell research on each town. Earlier saves
load with the preview rules disabled and no research. The preview appends
packet IDs 324 and 325 for research updates and commission requests.

The Beta 13 public writer uses format **1181**,
`NEW_HORIZONS_CARAVANS`, appending captured settings, the next journey ID and
active journeys with detached cargo. Earlier supported worlds load with caravans
disabled and an empty list. Earlier writers reject enabled rules and issued
journeys. Packet IDs 322 and 323 append caravan commands and updates. This is the Beta 13 save boundary.

The preceding public writer uses format **1180**, `NEW_HORIZONS_BATTLE_STALEMATE`. It adds
the battle's stalemate window (stalled full rounds, each side's lowest creature
health and the units alive at the last round boundary) so the round limit keeps
counting across save and load. Earlier battles start a new window at the next
round boundary. Owned Bonus copies keep the 1177 semantic codec.

Format 1179, `NEW_HORIZONS_QUARTERMASTER`, captures the Quartermaster roster
(`quartermasterPolicy` in the perk and hero
rules, the 34th Skill) and appends five round receipts to each side's Cart
effect state after every older field: Supply Line's second Quiver shot and
Capacitor refund, the first Ballista hit (Mana Bolts, Spell Conduit), a pending
Spell Conduit reduction and Arcane Volley. Older writers reject a Quartermaster
capture or a populated receipt before writing a prefix; older readers refuse a
capture that claims it. On load the server upgrades Beta 12 equipment captures
(Warcasting roster with War Machines Triage) to the Quartermaster roster: moved
Tent and Cart perks and their tiers follow the hero, and older historical captures
keep their recorded War Machines perks.

Format 1178, `NEW_HORIZONS_CART_STORES`, appends each artifact instance's
Ammo Cart Stores after every older field, with -1 meaning a
full Cart for whichever hero holds it. Owned Bonus copies keep the 1177
semantic codec. Stores have since been removed: the byte is still written as -1
and a saved value is validated and discarded. The retired `SetCartStores` packet
(type 320, format 1178) stays registered so older streams deserialize, and
applying it changes nothing.

Format 1177, `NEW_HORIZONS_FACTION_SUPPORT_EQUIPMENT`, preserves local equipment
shops, passive Cart and Tent rider state, and spell-effect application chronology. Owned Bonus copies use the 1177 semantic
codec so chronology survives detached ownership. Earlier writers reject nonzero
chronology before writing a prefix.

Format 1176, `NEW_HORIZONS_ACTIVATION_INPUT_READY`, makes a battle activation
first apply its ordinary lifecycle and start effects, then release the surviving
actor to its controller through an input-only readiness receipt. The receipt
validates the current actor and activation serial and consumes a pending serial
once. Replay snapshots retain that scalar so an activation boundary never repeats
its lifecycle on replay. Format 1176 contains no equipment fields.

Public readers support format 1228 only. Format 1175 identified the separate
equipment preview layout and is rejected before save, replay-payload or
connection decoding. The version checks for formats older than 1228 remain in
the code until the post-release cleanup and are no longer reachable from a save.

Historical notes on earlier formats follow. Format
**1174**, `NEW_HORIZONS_CONFLUX_SPECIALTIES`, captures the Conflux
revised hero rules and starting books,
spell-learning Gold rewards and Storm Herald's ranged-chain origin metadata.
Supported older saves retain their captured rules and initialize omitted new state
to zero or its empty sentinel. Older writers reject captured Conflux rules,
revised starting books and populated new state before discarding it. Historical
owned Bonus copies retain their selected semantic codec.

Format 1173, `NEW_HORIZONS_FORTRESS_SPECIALTIES`, captures Fortress hero rules
and starting books. Its scaled Poison and stronger Cripple effects use existing
Bonus fields, with validation that rejects their new values in older formats.

Format 1172, `NEW_HORIZONS_STRONGHOLD_SPECIALTIES`, preserves Staffbreaker
stacks and Order bonuses, Stronghold combat progress, and fractional outgoing
damage bonuses. Retained Stronghold growth additionally requires that hero's
explicit true entry in captured `revisedSpecialties.strongholdLevelScaling`,
the captured generic scaling policy and its own ordinary specialty. Each entry
is independent. Missing entries retain preceding formulas on load and re-save.
Presence of this map requires 1172 even when empty or malformed; normal rule
admission rejects unknown heroes and values other than true.

Format 1171, `NEW_HORIZONS_DUNGEON_SPECIALTIES`, records Running Start's
combat-entry snapshot and the actual Mana refunded during combat. Supported
older saves initialize these fields to zero. Older writers refuse captured
Dungeon specialty rules and the revised Alamar, Jeddite and Deemer starting books.

Format 1170, `NEW_HORIZONS_NECROPOLIS_SPECIALTIES`, records Residual Life's
combat progress and tracks creatures restored by Eternal Servitude until battle
cleanup. Earlier supported saves start with zero progress and no creatures
marked for permanent restoration.

Format 1169, `NEW_HORIZONS_MARCH_LEFT`, adds each army stack's
Day's March state (its day and that day's share of the march left), the
movement-limit flag of `SetMovePoints` and the `LowerStackMarchLeft` packet.
Older saves load with every stack's march full; writing an older format drops
only today's march. 1168, `NEW_HORIZONS_WARCAST`, protects the captured
`warcastPolicy` marker (the 33-Skill roster with Warcasting, `new-horizons:warcast`,
in both the perk and the hero rules) and each Order's Warcasting snapshot
(warcast recipients and shares, riders, Commander's Meditation and the Unbroken
Command carry). Older formats load the snapshot inert and refuse to write either.
A 32-Skill capture keeps `new-horizons:warcasting` with its rules; admission only
renames its displayed Skill name from Warcasting to Spell-Forge.
1167, `NEW_HORIZONS_SYLVAN_AMBUSH`, protects captured Sylvan
Tactics policy 5 and each battle unit's Ambush state (Concealment, pending
strike, approach record and victim marks). Older formats load that state inert
and refuse to write it. 1166, `NEW_HORIZONS_REVISED_SPECIALTIES`, protects captured
revised specialties, core Stewardship (Estates policy 2) and Spellcraft policy 2.
1165, `NEW_HORIZONS_DOUBLE_CAST_CHOSEN_PRAYERS`, added Double Cast offer/use state
and chosen prayer action fields. 1164 and 1165 saves load with their captured rules. On load (and when a tavern hero
is recruited), heroes whose captured specialty rules lack their passive creature
bonuses regain only the missing rows; this repairs Windows 0.93.0 saves, where
Stonecaller, Archshaman and Gold Standard were never installed. Format 1163 introduced the shared captured-rule
table but predates the replacement faction perk identities and prayer state.
The unpublished 1162 feature layout is also rejected. `CLoadFile` rejects earlier formats before
reading their payload. Retired spell and Metamagic state is not converted or
reinterpreted; existing save files remain untouched.

Immutable captured mastery, perk, class-capability, hero-development and world
magic documents are interned in a game-owned table emitted before map or hero decoding. Hero
RuleSet identities retain independent component captures; loading never substitutes
installed defaults. Equality includes nested identifier scopes and override flags.
Typed perk, mastery, development, capability and Metamagic projections are compiled
at admission, while mutable selected perks, ranks and progression receipts keep
their own validation. Battles share the exact captured world magic owner;
standalone references retain an explicit envelope rather than an installed default.

Recognized obsolete perk presentation is normalized once at immutable catalogue
admission, for both authored captures and imports. Only exact known legacy strings
change; gameplay numbers, custom text, source provenance, identifier scopes and
override flags remain captured. Binary inline, pooled and JSON imports share this
contract. Legacy acquired-tier normalization remains per hero; strict current
progression still rejects conflicting selections. A raw 1163 table containing two
rows that become the same document after presentation normalization is rejected
atomically as a duplicate, rather than remapping its component identities.

Standalone binary hero snapshots carry their own table envelope. Standalone perk
or mastery components carry an explicit inline envelope when no table scope exists.
The current format retains the new-game replay capture policy; see
[Replay persistence](ReplayPersistence.md) for rolling and full-game recording.
Serializer scopes restore their previous context on exceptions; decoded immutable
components own their lifetimes independently of a live world. Native prepared
pointers and dense runtime perk handles are reconstructed, never persisted.

Connection admission independently validates the fixed protocol header before
packet interpretation, including the first packet. Live gameplay peers require
matching protocol versions for the caravan commands and state updates. See
[Networking](Networking.md#gameplay-communication). A save-format minimum alone
does not protect this boundary.

Format1159 separates the corrected Leadership profile and Authority meanings from
1158's retired army Command history. Capability rules v7 and Necromancy policy4
capture current efficiency and Requirement discounts. Historical unified progression
retains mandatory pending tier choices. Format1160,
`NEW_HORIZONS_FOUR_OFFER_PROGRESSION`, adds the distinct four-offer policy and
pending parent identities, with live perk eligibility checked when choosing.
Format1161 added revised Estates policy and transaction state. These historical
layouts do not admit pre1164 saves or silently migrate their selected perk tiers.
Unsupported writes reject new captures before enclosing prefixes. Battle-side state retains permanent combat-start
composition for Authority and detached copies. Old Command awards and incompatible
perk definitions are rejected rather than reinterpreted. Elemental Attunement,
Magic Arrow, Metamagic, Warfare and unrelated faction profiles remain distinct.
Historical descriptions below
explain prior layouts; they do not grant ordinary save-load admission.
Explicit local bonus-clone profiles remain separate from on-disk save support
and must retain their own exact validation. A format declaration alone does
not establish successful save/reload, gameplay or platform acceptance.

### Historical Command/Authority capture

Hero Command state stores a high-water receipt, last capture level and ordered
awards. Each award retains milestone, recipient, acquisition level, optional
selected enhancement and fixed contribution. Binary/JSON reads validate a
candidate before installation; load, copy and preview never earn awards or
recompute their acquisition-level values. A captured Command hero missing its
history is invalid, rather than reconstructed from its current level.

The 1158 guards cover captured settings/map/world/start data, hero progression,
campaign crossover and dedicated enhancement query/update packets. Unsupported
writes must reject populated state before their enclosing prefixes; readers must
not install partial history. Those historical captures require coherent Command/Authority
and Warfare markers and reject the retired finite-payment policy. Retained
historical readers and local descriptor profiles do not admit pre1158 save files,
convert numerical Leadership, or reinterpret old perks under current labels.

### Retained native rules profiles

New games retain the Attunement policy. Magic Arrow has no policy of its own: its row in
the captured magic rules holds only its damage, and `BattleAction` carries no charge level.
Elemental spell tags are captured independently of magic schools.

Battle-side state owns the four-bit elemental Attunement mask and the Hero Action
ledger. Deserialization and hypothetical copies preserve active elements and
action expenditure; neither operation reruns battle-start initialization.
The old maximum/remaining Command fields remain historical layout, not a current
payment source. Order snapshots retain their issuance-time Heroic Spirit
efficiency. The retired extra-Order and Rebirth-summoning mechanics are outside
the current rules. Earlier save formats are rejected instead of migrated.

## Captured army generation settings

`NEW_HORIZONS_NEUTRAL_ARMY_SIZE` protects a reduced captured
`creatures.neutralArmySizePercent`. Historical absence becomes 100 on binary
load; fresh map overrides inherit defaults until initialization captures them.
Save/load never reapplies initial count scaling. Direct settings, map, world
and initialized-lobby writers reject unsupported reduced captures before their
prefixes; readers reject unsupported reduced overrides before mutation. See the
[army-size and recruitment-growth runtime contract](NewHorizonsNeutralArmies.md)
for current defaults, generation, renewal, exclusions and rounding.

`NEW_HORIZONS_RECRUITMENT_GROWTH` similarly protects any captured
`creatures.recruitmentGrowthPercent` other than the identity value 100, including
zero and values above 100. Binary absence becomes 100; fresh-world initialization
captures the effective installed or overridden value without rescaling stock.
Direct settings and enclosing map/world/initialized-lobby writers reject
unsupported captures before their prefixes; readers reject unsupported overrides
before mutation. Loading retains old stock, armies and explicit captured values.

## Unclaimed creature-bank troops

`NEW_HORIZONS_BANK_CREATURE_REMAINDER` appends an explicit pending-creature
reward marker to rewardable objects. New bank rewards use it only when an incoming
creature has a per-slot limit in the visiting hero's saved Leadership rules; legacy
contexts keep their original lifecycle. The existing bank army owns the exact
unclaimed troops; the marker is replicated by `BANK_PENDING_CREATURE_REWARD`.
Pending troops are loot rather than guards. Closing an exchange preserves them,
a revisit offers the stored army without repeating other rewards, and periodic
reward/visitor renewal waits until the army is collected and the marker clears.
Historical loads default the marker to false, including reused objects; a cleared
flag and surviving army never synthesize reward identity. Writers targeting an
older format reject a pending marker before the rewardable object's prefix.

## Captured Genie and Sage specialties

`NEW_HORIZONS_GENIE_SAGE` admits the optional version-1
`genieSageSpecialties` policy in saved hero development. Historical absence keeps
Thane's and Iona's previous specialties and starting-perk history. New Thane
initialization chooses Historian; each subsequently gained level adds one raw
Spell Power and Knowledge after normal growth, without additional RNG draws.
Earned ratings use the existing primary state; no accumulated-growth counter is
added. Class profiles and level-1 ratings keep their ordinary representation.

Iona's Genies gain named Luck casts through captured, creature-limited specialty
bonuses. They spend the existing stack `CASTS` counter shared with random Wishes.
The five-round Luck effects use canonical Fortune/Misfortune source IDs and a
Wheel marker, preserving same-family replacement, cancellation and Dispel.
Named creature actions are validated before random selection and action spending;
other mixed or weighted random casters retain their existing protocol.
Direct and enclosing development writers reject unsupported policy captures
through the existing specialty-serialization admission checks.

## Captured contexts and detached descriptors

Append each serialization feature after the last actual feature and before
**every** release, MINIMAL and CURRENT alias. Keep progression monotonic; an
implicit enumerator after an alias can reuse or lower a feature value and must
not lower the advertised current format. Preserve full counter width and explicit
domain limits rather than
narrowing a value to bypass an unsupported-type guard.

New-game registry completeness and loaded-snapshot validity are separate checks.
Preserve captured absence on reused objects and reinitialization; never fill it
from installed defaults or mutate shared prototypes. Use the owning world/battle
snapshot, not a conflicting fallback. Keep explicit zero in optional value APIs
distinct from legacy numeric zero-as-absence sentinels.

Where a setting explicitly supports null, preserve absent/null/object distinctions
through JSON, binary, copies and load/resave. Write authored map overrides, not an
installed snapshot invented by the writer. Do not generalize one setting's nullable
exception to unrelated settings or infer runtime admission from header/schema
acceptance alone.

Validate raw structural references before post-deserialization binding can
dereference them; initialized alive/ghost/controller checks follow the appropriate
local initialization. Detached battle teardown must not clear army links owned by
another battle. Descriptor fixtures must project independent stacks and faithful
metadata without mutating the original graph or serializing attached live stacks
as independent. The [battle descriptor limits](#reserved-double-command-continuation-fields)
below still apply; this does not add ongoing-battle world-save or general health
restoration support.

## Legacy border guard and gate conversion

The pre-`QUEST_REWORK` border-guard/gate layout is read-only compatibility input.
Its helper rejects writers before its payload bytes or object mutation, and
rejects a null decoded quest before reading the destination object base or
appending a quest. Valid records retain the legacy quest and synthesize the
colour's `requiredKeys` entry. Registered type10 guard conversion, type12 gate
identity, supported versions and the current quest-source layout are unchanged.

## Captured Skeleton-focused Necromancy

`NEW_HORIZONS_SKELETON_NECROMANCY` protects the optional versioned
`necromancyPolicy` in the captured perk registry. Present policy rows validate
strictly; historical absence keeps the previous perk meanings and is never filled
from installed defaults. The stable perk identifiers retain their historical
names, tiers and mechanics when this marker is absent.

Direct perk-state and hero writers, authored map overrides, pooled/map heroes and
enclosing world writers reject unsupported captures before writing their prefixes.
Campaign scenario/global crossover JSON pools and their StartInfo, lobby and world
envelopes apply the same guard, including heroes reserved outside the current map.
Readers reject an unsupported policy rather than silently discarding it. The old
Zombie, Wight, Bone Dragon and corpse provenance fields remain readable for
historical captures and specialty results.
The new policy includes ordinary magical casualties, still excludes destroyed
remains, and produces Skeletons from enemy living casualties. Graveplate no longer
raises Constructs/Elementals. Grave Knowledge instead restores the winner's
eligible original Skeleton/Skeleton Warrior losses in their original forms before
fresh raising consumes capacity. The existing winner-side Undead eligibility map
carries that filtered input; historical captures retain enemy Undead/Construct
raising. Temporary surplus, summons, clones and destroyed remains are excluded.

The same capability appends actual `recoveredSkeletons` and
`recoveredSkeletonWarriors` counts to the Necromancy result. Direct and enclosing
result writers reject unsupported nonzero receipts before their prefixes; older
readers reset them to zero. Recovery remains separate from fresh output, Mana,
Ossuary delivery and Vidomina's independent conversion. `applied` and
`blockedByArmyCapacity` describe fresh delivery; actual recovery counts remain
visible even when fresh raising is empty or blocked.

### Revised Necromancy policy

`NEW_HORIZONS_NECROMANCY_POLICY_V2` separately protects revision 2 of the
captured policy. Revision 1 retains its original perk tiers, retaliation and
magical-damage mitigation; absence retains the earlier conversion rules.
Revision 2 carries the revised passives, raising multiplier and Mana recovery
coefficients. Stable perk identifiers do not authorize applying their new
meanings to a historical capture.

Direct and enclosing writers check both capabilities before their existing
prefixes. A format supporting revision 1 alone rejects revision 2; readers
likewise reject unsupported or malformed policy rows. The revision adds no
serialized combat-passive cache or result fields. Hypothetical combat snapshots
remain detached from authoritative hero state.

## Captured individual specialty riders

`NEW_HORIZONS_INDIVIDUAL_SPECIALTY_RIDERS` protects the optional versioned
`individualSpecialties` block in captured hero-development rules. It contains
Isra's Grave Reaper and Malekith's Warlock's Formula coefficients; it adds no
per-hero runtime receipt. New games capture the installed block. Historical
snapshots without it retain their previous mechanics and specialty presentation,
even when installed defaults contain the new coefficients.

Direct and enclosing save writers reject unsupported captures before writing
their prefixes. Older-format readers reject a rider block rather than silently
discarding it. The capability is appended after the Fly day-end feature;
historical enumerator values remain unchanged.

## Captured school-scoped Spellcraft specialties

`NEW_HORIZONS_SCHOOL_SPELLCRAFT_SPECIALTIES` protects the optional versioned
`schoolSpellcraftSpecialties` block. Its four named coefficient rows are captured
for new games; historical absence remains absent. The existing
`individualSpecialties` version and its compatibility boundary are unchanged.
Direct and enclosing writers reject unsupported captures before their prefixes;
older-format readers reject the unsupported block rather than discarding it.

Original cast factors are transient mechanics context, not a new saved hero or
status field. Copies retain the original Hero-cast fact and numerical factors
derived from saved school membership, including an explicitly empty context. Reflection cannot
recapture the reflecting side's specialty. Cast-specific component bonuses
compose afterward; stored effects retain their evaluated numerical snapshot.

## Captured additional hero specialties

`NEW_HORIZONS_ADDITIONAL_SPECIALTIES` protects the optional versioned
`additionalSpecialties` table. Version 1 admits independently optional
`fieldPhysician`, `manaFurnace`, `graveArchivist` and `spiritTeacher` rows. Their numerical fields are defined in
the hero-rule schema; no missing row is filled into historical captures.
Present rows validate strictly; historical absence stays absent. Unknown keys or
semantic versions are rejected rather than silently ignored. The existing
individual and school-specialty tables retain their own versions and guards.

Field Physician scales Cure's fixed and Spell Power components separately before
Healer's existing Spell Power-only stage. Its Tent creature-healing budget also
feeds Battlefield Medic; repair output and cleansing count retain their ordinary
rules. Starting equipment remains governed by existing hero creation rules.
Direct and enclosing unsupported writers reject before their prefixes; readers
validate captured data before installing it.

Mana Furnace applies only at accepted `BattleStart`, after existing temporary
Buffer and signed drains. Both sides' policies and snapshots validate before
attachment or pool mutation. Each side records only the actual Normal recovery
in `manaFurnaceRecoveredNormal`, bounded by the configured maximum of 1,000,000.
The same additional-specialties capability explicitly protects this
appended runtime field as well as the optional policy table. Historical readers
default the receipt to zero; direct Side, BattleInfo and BattleStart writers
reject lossy output before their prefixes. Readers reject malformed receipts.
A fresh entry must carry zero, preventing replay of an already-applied grant.

Original initial Normal/Buffer snapshots remain the cancellation baseline;
restart rolls back before a fresh entry. Canonical Buffer cleanup is unchanged.
Legacy scalar completion limits retained Normal to the original Normal plus only
the actual persistent recovery, using saturated wide arithmetic, so unrelated
temporary combat bonuses do not become persistent. Active Intelligence and the
final accepted maximum bound the grant; neither Buffer nor capacity is increased.
World saves preserve the resulting pools without dispatching another entry.
They do not preserve or resume ongoing battles; descriptor codec coverage does
not establish midcombat save/resume support.

Grave Archivist and Spirit Teacher reuse the captured table capability without
adding runtime save fields. Their Learning enhancement scales only the core
Learning contribution. Eagle Eye selects distinct eligible enemy-hero casts using
stable descending spell level and original cast order; winner and retained-result
paths use the same selector. Spirit Teacher scales a separate raw Mentor award,
revalidated before granting XP. The existing 250/500 authorization coefficient and
weekly recipient receipts are unchanged; recipient XP modifiers apply once.
Historical row absence retains the former mechanics and specialty presentation.

The extended ordinary creature coefficients (format 1153 and later) are shipped
from 0.93.1 for every extended row whose accepted design is unchanged; new games
capture them, while 1164 and 1165 captures keep their absence and the generic
creature-line rider. Lorelei's and Alkin's rows stay absent until their revised
designs are implemented. The eleven Rampart rows shipped from 0.94.0-beta.1 add no saved
state: a 1166 capture made before them, such as a 0.93.1 save, has no Rampart
rows and keeps every historical Rampart specialty.

## Captured recovery specialties

`NEW_HORIZONS_RECOVERY_SPECIALTIES` protects the optional versioned
`recoverySpecialties` table and accepted-combat recovery receipts. Its independently
optional rows are `infernalWellspring`, `ritualReserve`, `deepTrance` and
`herbalSurgeon`; historical absence remains absent. Unsupported direct and enclosing
writers reject before their prefixes, and readers validate captures and receipts.

Deep Trance records the accepted-combat day on the hero and actual recovered Normal
Spell Points on the battle side. Entry validation precedes mutation; cancellation
and restart retain the existing rollback rules. Legacy readers reset absent
receipts, and pool completion retains only actual persistent recovery. These fields
do not add ongoing-battle world-save support. Herbal Surgeon's original-caster
percentage travels with the existing transient cast context; reflection must not
recapture the reflecting hero's specialty.

## Captured Learning and reclamation specialties

`NEW_HORIZONS_REMAINING_SPECIALTY_RIDERS` protects the independently optional
`learningExchangeSpecialties`, `swampSeerSpecialty` and `reclamationSpecialty`
captures. Historical absence remains absent; explicit zero remains a capture.
The shared `SpecialtySerializationContext` admits each family through the same
direct and enclosing guards, including world and lobby serialization. Unsupported
writers reject before their prefixes; readers validate before installing rules.
The older boolean compatibility wrapper cannot admit these later captures.

`NecromancyResult::reclaimerZombiesRaised` records the Zombie subset funded by
reclamation. Current readers validate its bounds and conservation with the final
batch; historical readers reset it to zero. Direct result and enclosing
`BattleResultsApplied` writers reject lossy output before either prefix. This
suffix does not reinterpret historical casualty summaries or add battle saving.

## Captured Fly day-end policy

`NEW_HORIZONS_FLY_DAY_END` protects the presence of
`fly.requireLegalDayEnd` in captured magic rules, including an explicit false.
It does not change magic ruleset version3 or append another hero field. Direct
and enclosing unsupported writers reject before their prefixes; older readers
reject unsupported captures rather than discard the policy. Water Walk keeps
its separate existing compatibility boundary.

New games capture the installed Fly policy. Loaded worlds retain their own
absence/false/true value; initialization must not fill absence from defaults.
The existing flight-layer receipt is tracked when required by protected barriers
or Fly landing policy. Barrier collision still follows only its own policy.
An eligible AIR receipt on ordinary land may end the day without a fictitious
same-coordinate LAND move; the existing NewTurn transition resets the receipt.

Landing plans are transient values, not saved routes or additional receipts.
They do not rescue an already stranded historical hero with no legal movement.
See [AI travel execution](AI.md#same-day-travel-landing).

## Strict perk-tier progression

`NEW_HORIZONS_STRICT_PERK_PROGRESSION` (1118) protects captured
`perkProgressionPolicyVersion: 1`. It permits one Basic, one Advanced and one
Expert perk per Skill, in order. The marker is independent of weighting
`offerWeightPolicyVersion: 2` and its configurable preference ratio; it does not
change the class-weight table or XP curve.

Missing progression markers preserve the world's historical rules, including
previously legal duplicate tiers under weighting policy2 and pending offers.
Do not inject current defaults into an old hero or remove its legal selections.
Strict captures reject duplicate/gapped tiers instead of running the historical
tier-conflict normalizer. Direct and enclosing unsupported writers/readers must
reject strict rules, including settings/worlds without heroes, rather than drop
the marker or silently reinterpret them. Historical marker-absent policy2 remains
representable at its original 1117 boundary.

## Combat activation snapshot state

`NEW_HORIZONS_COMBAT_ACTIVATION_SNAPSHOT` appends two existing combat receipts:

- `CStack` stores Veteran's signed 64-bit physical-damage accumulator. Negative
  values are invalid; older readers initialize absent history to zero. Writers
  targeting older formats reject nonzero history before emitting a stack prefix.
- `BattleInfo` stores a bounded No Quarter lifetime sidecar keyed by unit ID.
  Entries must be unique, reference existing units and contain one or two remaining
  activations. Each entry must match exactly one No Quarter Morale penalty.
  Decode validates the whole sidecar before assigning counters. A legacy penalty
  without an unambiguous lifetime is rejected rather than inventing a duration.
  Codec validation reads serialized local markers, not the searchable bonus
  graph, which need not be bound yet in an in-memory or BattleStart descriptor.

`BattleInfo` and `BattleStart` perform the same unsupported-state checks before
their own prefixes. Stack rebinding preserves both restored receipts.

This extends combat descriptors, not the ordinary midcombat-save contract.
Binary stack descriptors still do not carry ordinary current health; existing
authoritative unit-state JSON remains its carrier. Normal combat saves remain
blocked, and this change does not establish complete battle resume support.

## Optional component help reason (spell-acquisition feedback)

`COMPONENT_HELP_REASON` appends `Component::helpReason`, an optional localized
`MetaString`, after the existing type, subtype and value. Spell reward components
carry the actual recipient's missing School rank only when that is the sole
learning blocker. The client appends this reason to the ordinary spell description;
it does not infer a selected hero or change learning/casting eligibility.

Older reads clear the optional field, including when reading into a reused
Component. Older writes omit this presentation-only metadata without changing
the source Component or its existing identity/value bytes. This omission loses
only explanatory text, not gameplay state. Focused current/older serialization
and recipient classification acceptance is tracked under UP280; rendered help
and playable delivery remain separate gates.

## Primary Experience reward classification (Historian foundation)

`NEW_HORIZONS_PRIMARY_EXPERIENCE_REWARD` appends the explicit Boolean
`Reward::primaryExperienceReward`. Missing JSON and older binary reads default
false; non-Boolean authored/map JSON is rejected. Unsupported true direct Reward
writes reject before that Reward's payload. This is not a zero-byte guarantee
for an enclosing world save. Ordinary reward previews and grants share the same
classified fixed-XP calculation. Learning Stone is the first authored source;
Historian remains planned pending the other source classifications, and this
representation does not activate the perk or classify mixed/level rewards.
Focused execution/serialization acceptance is tracked under UP276.

## Armorer Last Stand (source/native verified)

`NEW_HORIZONS_ARMORER_LAST_STAND` appends a per-side combat-used flag.
Accepted physical attack updates carry the selected side and, for lethal
retaliation saving the acting attacker, activation-ended provenance. UnitChanges
JSON retains separate Last Stand Defending and activation-ended markers; their
expiry is the next real activation, not round rollover. Guardian absorption is
separate from ordinary health in the shared lethal-hit calculation.

Older reads default to unused; populated unsupported direct/enclosing writers
must reject before payload bytes. Binary battle descriptors omit general
CUnitState and therefore reject either active Last Stand transient unit marker,
even in the current format. Side-used history alone may roundtrip; this does
not add ongoing-battle save/resume or restore omitted health/Defend lifetimes.
Principal live/packet and detached-AI acceptance passes in UP079:13 focused
cases and22 activated adjacent cases, zero skips. Broader interactions remain
deferred; this is not evidence of midcombat save/resume support.

## Battlefield Mastery round award (source integrated; native validation pending)

`NEW_HORIZONS_BATTLEFIELD_MASTERY` appends two historical per-side award-round
stamps to BattleInfo. Each defaults to -1; nonnegative stamps must not exceed
the current round. Rollover does not reset them. UnitChanges JSON carries separate
Wait/Defend doubled-rank markers with their existing effect lifetimes, and a
validated SetBattlecraftMasteryAward update changes marker plus side stamp
atomically. Unsupported writers reject populated state before payload bytes.

Binary battle descriptors do not retain general CUnitState Wait/Defend lifetime;
even current BattleInfo/BattleStart writers reject active mastery unit markers
rather than pretend to restore an ongoing battle. A historical side stamp alone
can round-trip in the current format. Older reads start at -1. This extension
does not add midbattle save/resume; focused acceptance is tracked in UP-156.

## Round-bounded spell response (UP180; partial runtime/native accepted)

`NEW_HORIZONS_SPELL_RESPONSE` appends `SpellResponseState` to each battle side.
Its `armedInRound` is `-1` when empty, otherwise a nonnegative trigger round.
Readiness includes that round and the following round; checking readiness does
not mutate state or require polling. A later trigger refreshes the same window,
not a second charge. Accepted consumption clears it. Detached battle copies
must retain their own state and apply updates without modifying the live battle.

Older reads default to empty instead of reconstructing a trigger from spell
history. Unsupported writers must reject populated direct and enclosing records
before payload bytes; the new state-update packet is unavailable to older wire
formats. Malformed negative stamps and invalid packet targets are rejected.
This representation does not enable complete ongoing-battle save/resume.

The current catalogue marks Counterpressure active. An accepted enemy Hero spell
arms readiness only when it actually changes that side's army: Dispel removing
its Curse counts even though beneficial, while rejected empty Dispel and a
semantically identical effect refresh do not. Focused live/detached regression
coverage does not establish complete interaction or platform acceptance.

Detached response updates validate the modeled side's actual hero capability,
as live updates do. A player-filtered hero query may hide an opposing hero;
that must not invalidate a legitimate internal effect receipt. Public hero
queries remain filtered. Missing Counterpressure, invalid sides and expired
round windows still reject before changing detached state.

## Ordinary Hero Action sequence (UP244; source/native accepted)

`NEW_HORIZONS_HERO_ACTION_SEQUENCE` appends three right-aligned Action entries
to `AlternatingHeroActionState`. Leading NONE entries represent fewer than
three accepted ordinary Hero-paid actions; remaining entries are SPELL or
ORDER. Unknown entries and internal NONE gaps are invalid. The existing
receipt-filtered authoritative and detached hooks record the same facts,
including zero-empowerment actions. Readiness expiry preserves this history.
Typed Spell/Order grants and creature actions do not enter it.

Older reads start with empty history, not inferred prior actions. Populated
unsupported state and enclosing SideInBattle/BattleInfo writes reject before
payload bytes; BattleStart rejects before either packet field. This prerequisite does not activate Perfect Rhythm or choose
its Master Synthesis stacking rule, and does not lift ongoing-battle save
restrictions. Focused acceptance and playable delivery are tracked separately
in UP244.

## Battlecraft Pre-emptive Strike round state (source/native accepted)

`NEW_HORIZONS_BATTLECRAFT_PREEMPTIVE_STRIKE` protects the new
`CUnitState::battlecraftPreemptiveStrikeRound` carried in unit-state JSON.
`-1` means no dispatched reaction; nonnegative values identify the last round
in which this stack dispatched the Battlecraft reaction. Missing older JSON
defaults to `-1`, and values below `-1` are invalid. State copies retain the
stamp. Another Defend or round rollover does not reset it: availability compares
the current round.

Populated unsupported direct `UnitChanges` and enclosing `BattleUnitsChanged`,
`BattleStackAttacked`, `BattleAttack` and `StacksInjured` writers reject before
their payload bytes. This extends replicated/detached combat state, not complete
ongoing-battle world-save support. Principal execution/transport acceptance is
tracked in UP157; existing casualty and form guards remain intact.

## Mandate of Heaven completed-pair cap (source/native accepted)

`NEW_HORIZONS_MANDATE_OF_HEAVEN` permits the existing Divine Mandate completed-
pair count to reach4. It appends no fields and does not introduce a second
once-per-combat flag. Expert heroes with the selected active perk derive a
four-pair cap; other existing rank caps are unchanged. Completed history remains
total accepted pairs rather than a mutable remaining-use counter.
Count0–3 preserves the existing layout. Unsupported old direct and enclosing
writers must reject count4 before payload bytes; old-format reads must not
accept an out-of-format fourth pair. Current history is not clamped if later
rank/perk changes lower the derived cap: further grants fail closed instead.
This does not lift whole-battle health/provenance save restrictions. See UP108.

## Knightly Sequence Order efficiency (source/native accepted)

`NEW_HORIZONS_KNIGHTLY_SEQUENCE` appends the separate
`HeroOrderState::knightlySequenceEfficiencyBonusPercent` contribution:0 for
ordinary Orders,5 for a selected Divine Mandate Order with the active perk.
Sacred Command retains its independent0/10 provenance. Shared numerical
consumers sum the two captured contributions, without scaling fixed terms.
Old reads default Knightly to0; populated unsupported direct/enclosing writers
must reject before bytes, and progress updates cannot rewrite the contribution.
The paired Spell discount is derived from the existing typed allowance and
needs no direction ledger or new Mana state. This does not lift existing
whole-battle save health/provenance restrictions. Acceptance is tracked in UP108.

## Sacred Command Order efficiency

`NEW_HORIZONS_SACRED_COMMAND` appends
`HeroOrderState::sacredCommandEfficiencyBonusPercent` after the existing Order
descriptor fields. Zero denotes an ordinary Order; 10 denotes an Order issued
using the selected Divine Mandate allowance with Sacred Command. The shared
pre-acceptance preparation captures this contribution independently of
Warcasting, so later effects retain the accepted value after the opportunity
is consumed. Flat formula terms are not scaled.

Older records default to zero. Populated unsupported direct and enclosing
writers must reject before their payload bytes; invalid contributions are
rejected, and progress-only Order updates cannot change the captured value.
This extension does not implement complete midbattle save/resume; the existing
health/provenance and creature-form fail-closed restrictions still apply.
Implementation and focused validation are tracked separately under UP108.

## Reserved Rebirth descriptor fields

`NEW_HORIZONS_ELEMENTAL_REBIRTH` retains the nonnegative frozen
`CStack::battleStartMaximumAggregateHP` descriptor field. The separately gated
original-output HP field also remains reserved. Unsupported leaf and enclosing
writers must not silently drop populated metadata. These capability values and
codec checks do not authorize replacement summons: current format1158 retains
Elemental Attunement and has no Rebirth creation path.

Descriptor roundtrips do not restore general unit health or casualty provenance.
Ordinary game saves do not serialize an ongoing battle, and unsupported active
health/provenance state must fail closed rather than initialize invented health.
Independent ordinary summoning spells remain separate from the retired mechanic.

## Explicit elemental spell damage

`NEW_HORIZONS_ELEMENTAL_SPELL_DAMAGE` gates the appended `ELEMENTAL_SPELL_DAMAGE`
Bonus type. Its subtype is an explicit damage element, not a Magic School.
Current Bonus records preserve the type/subtype/value normally; direct writers
reject unsupported old formats before their payload. Static spell element
metadata is loaded with spell definitions and adds no per-hero counter or saved
spell-state field. Ordinary equipment identity and bonus inheritance remain the
source of the equipped Orb effect.

`NEW_HORIZONS_INCOMING_ELEMENTAL_SPELL_DAMAGE` separately gates the appended
recipient-side `ELEMENTAL_SPELL_DAMAGE_RECEIVED` Bonus type. Bonus records and
stack-effect packets refuse unsupported old writers instead of dropping the
modifier. The earlier outgoing-element milestone remains sufficient for the
outgoing type alone. No new per-stack mutable field is introduced.

## Independent Conflux Core recruitment

The New Horizons Conflux catalogue uses eight recruitment rows, preserving the
first seven dwelling indices and appending the independent Sprite dwelling.
Current town stock and captured creature-growth rules use their existing saved
representations. No new field or binary-format version is introduced.
An old seven-row Conflux stock vector cannot be interpreted under that catalogue:
town decode rejects it before gameplay, with a request to start a new game.
It does not move, convert or delete old Sprite stocks, or rewrite the save file.
Eight-row current records retain their independent stocks through ordinary loads.

## Rewardable next-level Experience

`NEW_HORIZONS_REWARDABLE_NEXT_LEVEL_EXPERIENCE` appends
`Reward::heroExperienceNextLevelPercent`, an integer from 0 to 100. The
percentage is applied to the hero's current Experience gap to the next level;
the base portion is rounded down and then uses the ordinary hero Experience
gain modifier. Rewardable configurations and Experience-component previews use
the same calculation. Older records reset the field to zero, and writers reject
a populated field before writing Reward payload bytes when the target format
does not support it.

## Creature ability suppression (source/native accepted; delivery pending)

`NEW_HORIZONS_CREATURE_ABILITY_SUPPRESSION` gates the appended
`CREATURE_ABILITY_SUPPRESSION` Bonus type. Value 1 restricts special, triggered
and activated creature capabilities; value 2 additionally suppresses explicitly
classified passive offensive traits. The timed spell bundle carries ordinary
Spell-effect source/provenance and expiry. It filters evaluated views rather
than deleting intrinsic bonuses, so expiry and Dispel can restore capabilities.
Direct Bonus and enclosing SetStackEffect writers reject unsupported old formats
before their payloads. UP194 passes the focused build/native gate, including real
cast, expiry/Dispel, detached projection restoration and BattleAI coverage.
This does not add ongoing-battle save/resume support. Broader integration,
rendered UI, status-popup wording and playable delivery remain separate.

## New Horizons Forced March state

`NEW_HORIZONS_FORCED_MARCH` appends two absolute-day hero markers: the last
successful exhaustion allowance and the pending next-combat Morale penalty.
Both default to `-1`. A dedicated typed packet carries the complete snapshot;
expiry is evaluated against the current day, without a reset scan.
The battle captures the pending penalty in a generic per-side first-round
Morale modifier, consumed only at authoritative battle startup. The shared
Morale calculation uses that modifier only during round 1, so Time Stop does
not extend it. Old records default to unused/zero; populated state must reject
unsupported writes before payload bytes rather than silently lose the use.
This descriptor extension does not add ongoing-battle save/resume support.
UP192 tracks implementation and focused acceptance separately.

## Explicit bonus status classification

`BONUS_STATUS_TAGS` appends `Bonus::statusTags` and `statusIdentity` after
spell-caster provenance. Tags are explicit author metadata, currently `DEBUFF`;
they do not infer classification from value sign, source, spell polarity or
allegiance. Empty identity retains the existing source/SID grouping identity;
an explicit identity can distinguish different statuses from the same source.
Older reads clear both fields. Populated metadata cannot be down-saved: direct
Bonus and enclosing SetStackEffect writers reject it before their payloads.
JSON uses `statusTags: ["DEBUFF"]` and optional `statusIdentity`, with the same
validation as current binary records. This representation alone does not define
Pandemonium's repeated-application count or activate that spell.

## New Horizons Diplomacy eligibility

`NEW_HORIZONS_DIPLOMACY_ELIGIBILITY` appends the explicit
`CGCreature::diplomacyEligible` map-authored opt-out. The matching optional
`diplomacyEligible` JSON property defaults to true. Older object records reset
the field to true; a false value cannot be written to an older format and is
rejected before object payload bytes. A missing/old captured hero perk-rule
snapshot continues to use legacy Diplomacy behavior rather than activating
rules from the currently installed registry.

## Necromancy Ossuary destination

`NEW_HORIZONS_NECROMANCY_OSSUARY` appends the result's `ossuaryTown` object ID
after special-casualty summaries. NONE denotes normal Hero delivery; a populated
town ID requires an active, successfully applied, positive raised army and no
capacity-block marker. Older records reset NONE; unsupported populated direct
and enclosing writes reject before payload bytes. Actual destination validation
and whole-batch army admission happen at post-battle authority time; the UI
consumes the selected destination without recalculating nearest towns.

## Necromancy Lord of the Dead

`NEW_HORIZONS_NECROMANCY_LORD_OF_DEAD` appends a snapshot flag to
`BattleResult` recording whether the original defeated army contained a living
Champion-tier creature, plus two post-battle summary counts: Skeleton equivalents
consumed and Bone Dragons actually raised. The flag is captured before ordinary
casualty mutation and uses the battle's explicit creature-category snapshot.
Older reads default the flag and counts to false/zero. A true flag or nonzero
Lord of the Dead summary cannot be written to an older format; both the direct
result and enclosing `BattleResultsApplied` validate and reject unsupported
writes before payload bytes. A Dragon result is valid only as exactly one Dragon
consuming exactly 12 offered Skeleton equivalents in an applied, nonblocked
summary.

## Special Necromancy casualty pools

`NEW_HORIZONS_NECROMANCY_SPECIAL_CASUALTIES` appends captured nonliving and
Undead eligible casualty maps and an explicit capture flag to `BattleResult`.
Older records reset these to empty/false; raw casualty maps cannot supply the
new perk inputs. The same boundary appends four nonnegative summary counts:
Death Lord and Grave Knowledge eligible inputs and their generated base
Skeleton-equivalent contributions, before category conversions. Unsupported
populated direct/enclosing writes reject before payload bytes. This does not
add ongoing-battle save/resume.

## Master of Bones output form

`NEW_HORIZONS_NECROMANCY_SKELETON_FORM` appends `skeletonCreature` after the
Wight count. NONE denotes the base/legacy Skeleton output; a populated form
identifies the actual configured upgraded creature, even in a mixed reward.
Older records reset the field to NONE. Direct and enclosing result writers
reject a populated form under unsupported versions before their payloads.
An explicit form requires a nonnegative creature ID and positive Skeleton
output count. Army and UI consumers use the authoritative form, not a separate
client-side perk or town-availability calculation.

## Soul Harvester result payload

`NEW_HORIZONS_NECROMANCY_WIGHTS` appends `wightsRaised` to the existing
Necromancy result without reordering older fields. Older summaries read with
zero Wights. Nonzero Wight outputs cannot be written in an older format:
both the result and enclosing `BattleResultsApplied` reject the write before
their payload. Negative Wight counts are rejected on write and read. Mixed
outputs use the explicit counts, not the legacy single-stack descriptor.

## Ordered usable casualty provenance

`BATTLE_CASUALTY_PROVENANCE` identifies state updates retaining ordered usable
casualty cohorts in each health JSON snapshot. Cohorts carry count, actual damage
nature and temporary-restoration identity. Resurrection selects newest usable
casualties first; temporary expiry preserves the prior death cause, while a new
death takes its new cause. Destroyed remains stay separate and non-restorable.
The original Battle Form health ledger owns provenance while a form is active.

Old snapshots with no recorded causes retain unknown prior deaths as OTHER;
they must not fabricate magical casualty history. New events record explicit
damage nature. UnitChanges, injury, attack and health-change packets reject
lossy older-format writes before their payload. Current JSON state snapshots
preserve matching health and ordered provenance together.

This does not add ongoing-battle save/resume. Binary CStack/BattleInfo/BattleStart
descriptors still omit general CUnitState; a casualty-only sidecar cannot restore
matching health or temporary resurrection. These descriptors reject nonlegacy
casualty provenance even in the current format rather than misrepresenting it.
Ordinary adventure saves do not contain ongoing battles and remain supported.

## Resolved initial deployment ordering

`BATTLE_INITIAL_DEPLOYMENT_ORDER` appends the resolved first side to the generic
`BattleDeploymentState`. Older records default to attacker-first. Initial
opportunities follow that resolved ordering, skipping sides without eligibility;
the separate final-relocation stage remains attacker-first. Live updates may
complete only the current opportunity and cannot change resolved ordering.
Non-default ordering cannot be written to older formats: the state, enclosing
BattleInfo, BattleStart and deployment-change packet reject before their payloads.
Grand Tactics resolves this field during battle setup; it adds no separate action
or duplicated client-side deployment allowance.

## New Horizons Portal of Summoning source (retired)

`NEW_HORIZONS_PORTAL_SOURCE` appends the town's external source-dwelling ID and
last successful selection absolute week. The Dungeon Portal of Summoning now
teleports between owned Dungeon towns through the Castle Gate machinery and no
longer recruits from external dwellings. The fields, the SelectPortalDwelling and
SetPortalDwellingSource packet type IDs, and RecruitCreatures' optional
Portal-town context remain serialized so older saves and records load; they have
no gameplay effect. The server rejects SelectPortalDwelling, and recruitment
ignores the stored source. Older Dungeon towns' extra legacy Portal creature row
is dropped in `postDeserialize`.

## Reserved Double Command continuation fields

`NEW_HORIZONS_DOUBLE_COMMAND` and its descriptor fields remain reserved numeric
and codec identities. Current `SideInBattle` validation rejects a nonempty
`DoubleCommandState`; retained leaf codecs or allowance enums cannot admit a
retired Order-only grant into a current battle. Each accepted ordinary Order
consumes the shared Hero Action, with no Command payment.

Battle descriptors still validate ledger, round and unit references. These
structural checks do not add running-battle save/resume: binary stack descriptors
omit general `CUnitState` health, and ordinary saves do not serialize ongoing
battles. Fresh health initialization is not restored combat state.

## Sorcery revision and timed summons

`NEW_HORIZONS_SORCERY_REVISION` protects the optional captured `focusMagic`,
`slow` and `livingArmor` spell clauses and the new temporary-summon state.
Absent clauses retain historical spell formulas, levels and Initiative-only
Slow behavior. Direct and enclosing writers validate this capability before
their payload prefixes; readers validate captured clauses before installing them.

Unit JSON carries optional integer `summonRoundsRemaining`. Missing or zero
means an ordinary combat-long stack; a positive value is an independently timed
summon. Copies, detached state and authoritative/projected spawn paths preserve
the same value. The casting round counts toward the lifetime, explicit spell
duration extensions apply normally, and stasis pauses countdown. Expiry uses the
ordinary ghost-removal path rather than Frozen or clone mechanics.

This does not add binary midbattle save support: `CStack` descriptors still omit
general unit health/state. Active timed-stack descriptors reject unsupported
serialization instead of restoring a fresh stack with an invented lifetime.

## Bonus effect hostility

`BONUS_EFFECT_HOSTILITY` appends `Bonus::appliedByEnemy`, a target-relative
application-time provenance flag. Current binary and bonus JSON snapshots
preserve it. Older readers cannot represent a populated flag, so down-saving
one is rejected before the bonus is written. Old records load false: their
unrecorded caster allegiance is not inferred. Dynamic propagated aura ownership
continues to use the existing owner updater and limiter, not this field.

## Bonus spell-caster owner

`BONUS_SPELL_CASTER_OWNER` appends `Bonus::spellCasterOwner` after the
target-relative hostility flag. Actual spell-effect applications record the
effective caster-side owner when known; copied bonuses preserve it, while
non-spell and legacy bonuses default to `CANNOT_DETERMINE`. This stable origin
lets a later effect transfer recompute `appliedByEnemy` for the new recipient
without attributing the effect to the transferring spell. Older readers cannot
retain a known caster owner, so down-saving it is rejected before the bonus
payload. Bonus JSON snapshots use the numeric PlayerColor ID, accepting player
IDs 0–7 and the supported `NEUTRAL`, `UNFLAGGABLE`, and `CANNOT_DETERMINE`
sentinels; old JSON without the property remains unknown.

## New Horizons Land Surveyor weekly allowance

`NEW_HORIZONS_LAND_SURVEYOR` appends a hero's last successful rewarded mine-
capture absolute week. Older hero records default to -1 (unused); a spent
marker cannot be down-saved to a format unable to retain it. The authoritative
capture path replicates the marker through the existing `SetObjectProperty`
packet's appended `NEW_HORIZONS_LAND_SURVEYOR_LAST_WEEK` property. That property
is rejected under an older wire version rather than silently discarded. Mine
ownership and resource grants continue through their ordinary packets; there is
no periodic allowance-reset scan and no new packet type registration.

## New Horizons Diplomacy weekly state

`NEW_HORIZONS_DIPLOMACY_WEEKLY_STATE` appends a hero's last Peacemaker use week,
the protected neutral creature's object ID, and last Tribute use week. Old hero
records default to `-1`, `NONE`, and `-1`; populated state cannot be down-saved
to a format that cannot represent it. Week markers below `-1`, negative
non-sentinel object IDs, and a protected target without a nonnegative
Peacemaker week are rejected. A spent marker with no protected target is valid
after deliberate attack; a stale target ID is inactive once its week no longer
matches the current absolute week, so no week-start cleanup scan is needed.

The `SetNewHorizonsDiplomacyState` packet carries the complete weekly snapshot
and has appended polymorphic type ID 293. `NEW_HORIZONS_RECRUITMENT_PACT_STATE`
appends the absolute expiry day of the hero's armed Recruitment Pact. Its
sentinel is `-1`; values below `-1` are invalid. The older weekly-state format
preserves its original three-field payload and defaults the Pact expiry to
`-1`. Writers reject a populated Pact state when saving to a format that cannot
represent it. The hero helper reports the Pact active only while its perk is
active and the current day is nonnegative and no later than the saved expiry;
expiration is evaluated on use, with no polling or cleanup scan.

The packet writer rejects formats without the weekly-state feature, and rejects
a populated Pact expiry when the newer feature is unavailable. Readers reset
fields absent from their format and validate the complete state before
application. The game-state visitor applies the full snapshot atomically to the
referenced hero.

## New Horizons battle Mana expenditure

`BATTLE_HERO_MANA_EXPENDITURE` adds accepted hero spell costs and paid opposing
Counterspell ward costs to `BattleSpellCast`, and the cumulative gross payment
ledger to each `SideInBattle`. Old records load zero; nonzero expenditure may
not be down-saved to a format that cannot represent it. Negative amounts and
inconsistent caster/ward metadata are rejected. Separate restoration, Buffer
grants and hostile drains do not reconstruct or alter this ledger.

Mana Conservation consumes the ledger at authoritative battle finalization and
restores only Normal Spell Points after ordinary result cleanup. This state
extension does not certify full battle-form binary save support; that separate
state still fails closed rather than losing creature-form provenance.

## Introduction

The serializer translates between objects living in our code (like int or CGameState\*) and stream of bytes. Having objects represented as a stream of bytes is useful. Such bytes can send through the network connection (so client and server can communicate) or written to the disk (savegames).

VCMI uses binary format. The primitive types are simply copied from memory, more complex structures are represented as a sequence of primitives.

### Typical tasks

#### Bumping a version number

Different major version of VCMI likely change the format of the save game. Every save game needs a version identifier, that loading can work properly. Compatibility depends on the format and its supported feature guards. The version identifier is a constant named version in Connection.h and should be updated every major VCMI version or development version if the format has been changed. Do not change this constant if it's not required as it leads to full rebuilds. Why should the version be updated? If VCMI cannot detect "invalid" save games the program behaviour is random and undefined. It mostly results in a crash. The reason can be anything from null pointer exceptions, index out of bounds exceptions(ok, they aren't available in c++, but you know what I mean:) or invalid objects loading(too much elements in a vector, etc...) This should be avoided at least for public VCMI releases.

#### Adding a new class

If you want your class to be serializable (eg. being storable in a savegame) you need to define a serialize method template, as described in [#User types](#user-types)

Additionally, if your class is part of one of registered object hierarchies (basically: if it derives from CGObjectInstance, IPropagator, ILimiter, CBonusSystemNode, CPack) it needs to be registered. Just add an appropriate entry in the `RegisterTypes.h` file. See polymorphic serialization for more information.

## How does it work

### Primitive types

They are simply stored in a binary form, as in memory. Compatibility is ensued through the following means:

- VCMI uses internally types that have constant, defined size (like int32_t - has 32 bits on all platforms)
- serializer stores information about its endianness

It's not "really" portable, yet it works properly across all platforms we currently support.

### Dependant types

#### Pointers

Storing pointers mechanics can be and almost always is customized. See [#Additional features](#additional-features).

In the most basic form storing pointer simply sends the object state and loading pointer allocates an object (using "new" operator) and fills its state with the stored data.

#### Arrays

Serializing array is simply serializing all its elements.

### Standard library types

#### STL Containers

First the container size is stored, then every single contained element.

Supported STL types include:

`vector`  
`array`  
`set`  
`unordered_set`  
`list`  
`string`  
`pair`  
`map`

#### Smart pointers

Smart pointers at the moment are treated as the raw C-style pointers. This is very bad and dangerous for shared_ptr and is expected to be fixed somewhen in the future.

The list of supported data types from standard library:

`shared_ptr (partial!!!)`  
`unique_ptr`

#### Boost

Additionally, a few types for Boost are supported as well:

`variant`  
`optional`

### User types

To make the user-defined type serializable, it has to provide a template method serialize. The first argument (typed as template parameter) is a reference to serializer. The second one is version number.

Serializer provides an operator& that is internally expanded to `<<` when serialziing or `>>` when deserializing.

Serializer provides a public bool field `saving`that set to true during serialization and to false for deserialization.

Typically, serializing class involves serializing all its members (given that they are serializable). Sample:

``` cpp
/// The rumor struct consists of a rumor name and text.
struct DLL_LINKAGE Rumor
{
	std::string name;
	std::string text;

	template <typename Handler>
	void serialize(Handler & h, const int version)
	{
		h & name;
		h & text;
	}
};
```

### Backwards compatibility

Serializer, before sending any data, stores its version number. It is passed as the parameter to the serialize method, so conditional code ensuring backwards compatibility can be added.

The generic example below illustrates version-conditioned reads. New Horizons
feature contracts above define supported captured formats and fail-closed
boundaries; absent fields are not permission to install current defaults.

Sample:

``` cpp
/// The rumor struct consists of a rumor name and text.
struct DLL_LINKAGE Rumor
{
	std::string name; //introduced in version 1065
	std::string text;

	template <typename Handler>
	void serialize(Handler & h, const int version)
	{
		if(version >= 1065)
			h & name;
		else //when loading old savegame
			name = "no name"; //set name to a sane default value
	
		h & text;
	}
};
```

### Serializer classes

#### Common information

Serializer classes provide iostream-like interface with operator `<<` for serialization and operator `>>` for deserialization. Serializer upon creation will retrieve/store some metadata (version number, endianness), so even if no object is actually serialized, some data will be passed.

#### Serialization to file

CLoadFile/CSaveFile classes allow to read data to file and store data to file. They take filename as the first parameter in constructor and, optionally, the minimum supported version number (default to the current version). If the construction fails (no file or wrong file) the exception is thrown.

#### Networking

See [Networking](Networking.md)

### Additional features

Here is the list of additional custom features serialzier provides. Most of them can be turned on and off.

- Polymorphic serialization — no flag to control it, turned on by calls to registerType.
- Vectorized list member serialization — enabled by smartVectorMembersSerialization flag.
- Stack instance serialization — enabled by sendStackInstanceByIds flag.
- Smart pointer serialization — enabled by smartPointerSerialization flag.

#### Polymorphic serialization

Serializer is to recognize the true type of object under the pointer if classes of that hierarchy were previously registered.

This means that following will work

``` cpp
Derived *d = new Derived();
Base *basePtr = d;
CSaveFile output("test.dat");
output << b;
//
Base *basePtr = nullptr;
CLoadFile input("test.dat");
input >> basePtr; //a new Derived object will be put under the pointer
```

Class hierarchies that are now registered to benefit from this feature are mostly adventure map object (CGObjectInstance) and network packs (CPack). See the RegisterTypes.h file for the full list.

It is crucial that classes are registered in the same order in the both serializers (storing and loading).

#### Vectorized list member serialization

Both client and server store their own copies of game state and VLC (handlers with data from config). Many game logic objects are stored in the vectors and possess a unique id number that represent also their position in such vector.

The vectorised game objects are:

`CGObjectInstance`  
`CGHeroInstance`  
`CCreature`  
`CArtifact`  
`CArtifactInstance`  
`CQuest`

For this to work, serializer needs an access to gamestate library classes. This is done by calling a method `CSerializer::addStdVecItems(CGameState *gs, LibClasses *lib)`.

When the game ends (or gamestate pointer is invaldiated for another reason) this feature needs to be turned off by toggling its flag.

When vectorized member serialization is turned on, serializing pointer to such object denotes not sending an object itself but rather its identity. For example:

``` cpp
//Server code
CCreature *someCreature = ...;
connection << someCreature;
```

the last line is equivalent to

``` cpp
connection << someCreature->idNumber;
```

``` cpp
//Client code
CCreature *someCreature = nullptr;
connection >> someCreature;
```

the last line is equivalent to

``` cpp
CreatureID id;
connection >> id;
someCreature = VLC->creh->creatures[id.getNum()];
```

Important: this means that the object state is not serialized.

This feature makes sense only for server-client network communication.

#### Stack instance serialization

This feature works very much like the vectorised object serialization. It is like its special case for stack instances that are not vectorised (each hero owns its map). When this option is turned on, sending CStackInstance\* will actually send an owning object (town, hero, garrison, etc) id and the stack slot position.

For this to work, obviously, both sides of the connection need to have exactly the same copies of an armed object and its stacks.

This feature depends on vectorised member serialization being turned on. (Sending owning object by id.)

#### Smart pointer serialization

Note: name is unfortunate, this feature is not about smart pointers (like shared-ptr and unique_ptr). It is for raw C-style pointers, that happen to point to the same object.

This feature makes it that multiple pointers pointing to the same object are not stored twice.

Each time a pointer is stored, a unique id is given to it. If the same pointer is stored a second time, its contents is not serialized — serializer just stores a reference to the id.

For example:

``` cpp
Foo * a = new Foo();
Foo * b = b;

{
	CSaveFile test("test.txt");
	test << a << b;
}

Foo *loadedA, *loadedB;
{
	CLoadFile test("test.txt");
	test >> loadedA >> loadedB;
	//now both pointers point to the same object
	assert(loadedA == loadedB);
}
```

The feature recognizes pointers by addresses. Therefore it allows mixing pointers to base and derived classes. However, it does not allow serializing classes with multiple inheritance using a "non-first" base (other bases have a certain address offset from the actual object).

Pointer cycles are properly handled. This feature makes sense for savegames and is turned on for them.

### New Horizons Confusion metadata

`NEW_HORIZONS_CONFUSION_STATE` appends `battle::ConfusionState` to the binary
`CStack` descriptor. Unit snapshots carry the same value in `state.confusion`:
`pending`, `pendingCaster`, `pendingConfounder`, and `previousResolved`.
Pending control and the last actually resolved Attack/Defend/Wander are separate.
Reapplication and ordinary round boundaries preserve history; a forfeited
activation clears pending control without inventing a resolved result.

Absent older JSON/binary metadata defaults to an empty value. Present fields
have strict types and identifiers. Pending caster provenance accepts a player
or Neutral; an empty pending effect requires `CANNOT_DETERMINE` and no
Confounder flag. These negative sentinel IDs are not numeric player bounds.
Older writers reject meaningful pending state or history before stack, update,
attack/injury wrapper or battle payloads are written, instead of dropping it.

`CUnitState` copies and detached JSON loads retain independent values, and
`CStack::localInit` restores the explicitly carried metadata after ordinary
unit initialization. This does **not** serialize the otherwise omitted general
combat health state or establish full ongoing-battle save/resume support.

`NEW_HORIZONS_CONFUSION_MARKER` adds the dedicated `CONFUSION_PENDING` bonus.
It uses a battle-long `SPELL_EFFECT` marker sourced to the actual spell, with
captured caster provenance, value 1 (ordinary) or 2 (Confounder), and a Debuff
status identity. Marker addition/refresh synchronizes pending control without
erasing history. Accepted removal clears pending only when no marker remains;
Dispel and projected AI removals use the same event-driven lifecycle.
The marker does not use automatic next-activation expiry, which precedes forced
resolution. Direct bonuses, enclosing effect packets and pending-state writers
reject older formats before their payloads. History-only metadata retains the
earlier state-format gate. This does not enable the unfinished forced-action
consumer. The registered effect type `newHorizonsConfusion` accepts only `type`,
`indirect` and `optional`; production saved-roster availability remains inactive
until the entire execution/AI/feedback path is complete.

### New Horizons generic Luck Serendipity

`NEW_HORIZONS_LUCK_SERENDIPITY` appends an independent
`LuckSerendipityState` to each `SideInBattle`: enabled capability, round number,
previous/current-round positive Luck history, and first-ordinary-attack use.
It is separate from the combat-long Sylvan perk with the same display name.
Round one has no previous-round opportunity; eligibility begins in round two.

Accepted `BattleAttack` packets carry the captured controlling side and its
post-strike history. The visitor validates causal attribution and monotonic
same-round transitions before applying mutations. Detached AI copies carry
independent histories and replay the captured controlling side, not a later
owner inferred after the strike.

Older reads default to empty history. Older writers reject meaningful state
before writing enclosing side, battle or attack payloads. This preserves the
existing fail-closed compatibility policy; it does not establish general
ongoing-battle health/save-resume support.

### New Horizons Learning Master Teacher

`NEW_HORIZONS_LEARNING_MASTER_TEACHER` appends two fixed recipient object IDs
to the hero's existing absolute-week Mentor history and to its typed state
packet. Empty slots use `ObjectInstanceID::NONE`, occupy the trailing positions,
and cannot accompany week `-1` with a populated recipient. Recipients must be
distinct nonnegative IDs different from the mentor. Packet application rejects
malformed state and a missing mentor before changing the hero.

Ordinary Mentor records its recipient as well, so later Master Teacher
acquisition cannot repeat or top up that award. Older reads clear recipient IDs.
An older used-week marker with unknown recipients stays spent for that week,
including across resaves; a later week's accepted meeting starts fresh history.
Known recipient IDs cannot be down-saved: direct hero and packet writers reject
that loss before their payload. This is not a zero-byte guarantee for enclosing
world saves. Week rollover requires no scan or state-reset polling.

Master Teacher uses the existing meeting/town authority and recipient Experience
modifier, not a new action. Source integration and focused native acceptance are
tracked separately in UP164.

### Default hero equipment creation intent

Fresh New Horizons Rion and Verdish receive their default First Aid Tent independently
of starting-stack chance. Explicit map equipment, including an empty artifact object,
remains authored. This loader-only intent is consumed by fresh initialization; it is
not new binary state. Binary and crossover reads retain their existing captured-hero
boundary and never request new default equipment. JSON writers preserve an explicit
empty artifact object so a map authoring roundtrip cannot turn it into DEFAULT.

## Embedded replay payload provenance

`NEW_HORIZONS_REPLAY_PAYLOAD_VERSIONS` records the exact snapshot encoding and
one encoding version per recorded packet. A chapter can contain packets from
multiple supported versions after loading and continuing an older game. The
canonical packet and replay-snapshot writers return bytes with their actual
writer version; prepared single/batch storage preserves each pair atomically.
Copies, retention, replay planning and cross-chapter fast-forward retain those
versions. A locally captured simultaneous-turn rewind uses its own current
writer version, independently of the historical snapshot that began playback.

Legacy logs contain no trustworthy per-payload provenance. They remain opaque
UNKNOWN records during ordinary load and current resave; the outer save version
is not inferred to describe every historical blob. Playback refuses a sequence
that needs UNKNOWN data before decoding it. A later known snapshot can anchor
later turns without discarding the earlier raw history. No trial decoding or
serializer guard relaxation is used. Unsupported writers refuse loss of known
provenance before direct chapter/log and enclosing world prefixes. UNKNOWN
storage is permitted; UNKNOWN execution is not. Metadata counts, supported
version ranges and empty-snapshot/tag consistency validate on decode, planning
and save. Append reservation checks the current array shape and incoming tags,
then reserves both arrays before its no-throw publication step.

## Successor formats and local bonus clones

Historically, published format1151 precedes neutral Leadership calibration1152, extended ordinary
specialties1153, optional Quick Study1154, and passive faction skills1155. Format gates validate the captured
policy and packet fields; a format number alone does not activate a policy.

Neutral calibration carries a resolved generation curve in captured game
settings. It changes no Bonus representation: its local bonus-clone profile is
1151. Extended ordinary specialties and optional Quick Study use bonus profile
1153. A connection must validate its exact owner and equal read/write epoch
before choosing an explicit recognized profile. An unknown epoch or mismatched
profile refuses; a clone profile never grants native source or action authority.

Format1154 adds `optionalRerollAvailable`, `replacesQueryID`, and `reachedLevel`
to `HeroLevelUp`. Older-format reads initialize these to false, no replacement
query, and zero. Writing a nondefault optional offer to an older format refuses.
Captured optional Quick Study rules also require the1154 gate in game settings
and hero perk state. These older-format read paths do not permit writing a new
captured policy to a format that cannot represent it.

Historical format1155 adds captured passive Metamagic, Divine Mandate and temporary Gating
policies and their battle state, including Arcane Marks and automatic-cast
receipts. Populated successor state refuses older writers before the enclosing
payload prefix; older captures retain their historical policies and defaults.

The optional captured `bloodragePolicy` version2 uses the same1155 admission.
Absence retains the original Bloodrage perk rules; loading never fills it from
installed defaults. Conditional and earned personal grants use the existing
percentage fields. Side snapshots decode structurally without a hero callback. Authoritative
BattleStart admission binds them to the owning hero's captured policy before
training, local initialization or gameplay changes. Revised captures also bind
the saved rank to that side hero; historical captures retain their original
rank-domain admission. Earned personal amounts
persist across subsequent control changes.
Avatar consumes the attack-local effective Rage through the Creature Defense
channels. No field or format number is added. Direct and enclosing perk-policy
writers reject this marker below1155, and readers reject unknown policy keys.

Earlier unreleased experiments used different meanings for1152/1153. Their files
and forced-version transport captures are unsupported experimental artifacts,
not migration inputs. Extended captures presented as neutral1152 are rejected
by capability and captured-policy validation. An epoch alone cannot distinguish
an old experimental payload that contains no distinguishing fields; keep such
artifacts separate from supported saves. Both packet endpoints require the same
coherent wire layout. The current source format does not establish release or
platform acceptance.
