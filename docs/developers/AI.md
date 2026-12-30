# AI

There are two types of AI: adventure and battle.

**Adventure AIs** are responsible for moving heroes across the map and developing towns  
**Battle AIs** are responsible for fighting, i.e. moving stacks on the battlefield  

## Independent New Horizons controllers

Every game uses `HorizonsAI` for adventure and `HorizonsBattleAI` for combat. Both controllers are C++ implementations. They require game data and use the engine's rules, pathfinder and validated commands. There are no model weights or training step.

The adventure controller scores visible goals and compares short sequences of objectives. It revisits a decision when the server acknowledges movement, a battle or a town action. Each hero remembers directed edges actually crossed during its turn. It can turn back from a dead end, but cannot spend the rest of that turn repeating the same edge. Town recruitment uses the saved Leadership rules. Governor appointments preserve a field commander. Project scores use cost, completion time and quoted income or growth. The score weights are implementation assumptions.

The combat controller selects a legal action for each active stack. Enemy damage, expected retaliation, reachable attack positions and future contact contribute to its scores. Hero actions compete for casting mana and command opportunities through the game's spell and Order rules. The implementation and its supported action types live under `AI/HorizonsBattleAI`.

Stances, Commands and spells share one Hero Action a round, so all are priced in army value from one reading of the battle, `RoundOutlook`. `StanceForecast` compares the battle under each stance with the one in force, and `OrderForecast` holds one function per Command. `SpellForecast` holds a table with one row per spell; `SpellAims` proposes the targets. A new spell that heroes can learn needs a row there, or computer heroes never cast it. The [controller's README](../../AI/HorizonsBattleAI/README.md) explains the measures.

To see what computer heroes had and did not use, run a headless game with debug logging and read the `HorizonsBattleAI option` lines: `known`, `legal`, `generated`, `worthwhile` and `chosen` count the prompts at which a spell or Order got that far.

### Refused requests

The server validates every request and can refuse one. Neither controller may repeat a refused request without a bound.

`HorizonsAI` reads `PackageApplied::result` for each request it sent:

- A refused query answer is sent again with a safe legal answer (0, or the first legal level-up reply), at most three sends for one query.
- The choice of a gained level, a Mastery, a Command enhancement or a commander's level is no query. It waits on the hero (`CGHeroInstance::getChoices`) and blocks nothing. `heroChoicePending` announces it. A controller answers with `CCallback::chooseForHero`, outside battle and before it plans its turn; every such choice receives an answer, the first option when the scorer fails. See [pending hero choices](Serialization.md#pending-hero-choices).
- An answer refused because a battle opened on top of its query is kept and sent again after the battle.
- A refused field command retires that objective for the day. Town attempts are recorded before they are sent. Three refusals in a row end the day's planning.
- Only an open query or a flying or water-walking hero without a legal landing blocks `EndTurn`. Before `EndTurn` the controller walks `newHorizonsTravel::planRequiredLanding` for each hero. A refused `EndTurn` answers the still-open query once more. After three refusals in a row the controller logs an error and waits; an accepted answer or the next turn resumes it.
- `horizons::canSwapGarrisonHero` mirrors `CGameHandler::garrisonSwap`, so a garrison swap the server would refuse is never sent.

`HorizonsBattleAI` learns of a refusal in two ways. For a unit or hero action the server returns the prompt with `BattleUnitTurnReason::ACTION_REJECTED` ([`BattleRejectedActionRecovery.cpp`](../../server/battles/BattleRejectedActionRecovery.cpp)); `CAdventureAI` forwards `battleActiveStackReasonChanged` to the battle controller. The controller then sends Defend, then `NO_ACTION`. A continuation and a Crisis choice get `NO_ACTION` first, and a Battle Plan or Double Command prompt gets a different Order. If those are refused too it retreats when the rules allow, and otherwise stops answering with an error in the log. A refused deployment request produces no prompt, so `HorizonsAI` calls `CBattleGameInterface::battleRequestRejected` and the controller ends the tactics phase.

A siege that cannot finish is bounded by the engine, not by the controller: [`BattleStalemate.h`](../../lib/battle/BattleStalemate.h) withdraws the attacker after 30 full rounds without a destroyed stack or a 1% health loss.

`HorizonsAITest` drives the real `HorizonsAI` through its callbacks with a scripted authority that accepts or refuses each request. `HorizonsBattleAIRejectionTest` covers the returned prompt and the refused deployment.

### Town economy, heroes and stakes

`horizons::developTowns` runs each town in this order: hire, take the garrison's troops, build, recruit, buy a support machine.

- **Build order.** `buildingPriority` ranks the next Town Hall, City Hall or Capitol and every structure it still requires above everything else. Dwellings, fortifications and the remaining structures follow.
- **Treasury reserve.** While the next step towards a hall only lacks gold and everything the hall still needs is at most `hallDays` days of income away, `treasuryReserve` keeps the step's price back. A threatened town ignores the reserve. While a goal is short of power, recruitment ignores all but `goals.shortHallShare` of it. Recruitment, other structures, support machines and a third or later hero spend only the gold above it. Without the reserve, daily recruitment emptied the treasury and the Town Hall was never built.
- **Patience.** A goal needs the power to beat the largest guard its visible number allows. Refused for `goals.patienceDays` days, it needs only `goals.expectedMargin` times the expected guard, because an army at the limit of its hero's command stops growing. A loaded game starts counting again.
- **Heroes.** `hireWorth` prices a hire: the troops the hero brings, a share of a day's walking that shrinks with the heroes already there, and a governor's seat if a town has none. The player hires while that is worth the gold and the target count for the day and the number of towns is not reached (`heroTargets` and `heroesPerTown` in `play.json`). Among the tavern's offers a hero who may command more than the best one at hand ranks higher.
- **Stakes.** `conquestReward` adds 60% of the defending army's strength to the value of an enemy hero or town, so a large army accepts a costly fight it wins. `enemyHeroFactor` scales an enemy hero's visible army by its level (`fights.heroFactor`, `heroLevelFactor`, `heroFactorLimit`); the level stands in for the attributes, skills and spells the controller cannot see. The player's own hero uses `CGHeroInstance::getFightingStrength`, which counts the Attack and Defense that its creatures receive.

- **Losses.** A fight is refused when the expected guard exceeds `acceptRatio` of the hero's power, or `playerRatio` for another player's hero or town. Below that the projected loss is `lossShare` times the ratio to the power `lossExponent`, both fitted to logged fights. The `guard choice` lines are written only at trace level: there are hundreds a turn.
- **Safety.** The `safety` settings hold the reach an unseen movement is given, how long an enemy out of sight is remembered, when a hero flees a battle, and when a tavern is too close to an enemy for hiring. The `attacks` settings say what an enemy town or hero is worth, and `attackDays` how far away it is still attacked. The `boats` settings limit how many heroes sail. The [controller's README](../../AI/HorizonsAI/README.md) explains the rules.

The numbers live in [`adventure.json`](../../config/ai/horizons/adventure.json), chosen with the benchmarks below. Those that depend on the chess piece of "Computer's Play" live in [`play.json`](../../config/ai/horizons/play.json); the [controller's README](../../AI/HorizonsAI/README.md) explains it.

### Strength benchmarks

Two headless benchmarks measure the controllers against the older ones. Record both before and after a scoring change, and keep the change only if neither gets worse.

- **Battles.** [`headless_duel.py`](../../tools/tests/headless_duel.py) plays one battle-only map with `--battle-ai` per side. A suite plays every position and seed twice with the controllers' sides exchanged. Most positions are decided by the armies, so compare the surviving-value margin and the positions lost from both sides, not only the win count.
- **Campaigns.** [`ai_campaign_match.py`](../../tools/tests/ai_campaign_match.py) plays an AI-only match on a real map with `--ai` and `--battle-ai` per colour, up to a fixed day. The server logs one `Standing` line per player and day (towns, heroes, army strength, best hero level, experience, income), and the driver sums the last standing per adventure controller. Play each map and seed twice with the seats exchanged. The headless client ends a test game when red wins or loses.

- **Scorecard.** [`adventure_ai_scorecard.py`](../../tools/tests/adventure_ai_scorecard.py) reads the client logs of headless games and prints, for a chosen day, towns, heroes, hero level, experience, army, income and explored share, the time each turn took with and without its battles, the battles by opponent (neutral guard, hero, town) every hero lost with the day and what beat it, and how many fled a battle and lost only their army. It reads only lines the engine writes for every seat: `Standing`, the turn hand-overs, and the headless `Battle N side ...` lines. So it scores `HorizonsAI`, another controller or a person the same way. For `HorizonsAI` seats it adds, from that controller's own log lines, mines, idle hero-turns with their reasons, days on which a seat moved nobody, gold left at the end of the turn by week, and projected against actual losses, and the army value lost while defending or fleeing as a share of the armies that stand, for heroes alone and with the garrisons. With `--seats` it prints one line per player from the engine's lines alone, including mines, gold and movement used.

The driver's `--trace` option sets the `global`, `network` and `ai` loggers to `trace`: every request, every applied packet and every step the controller takes.

By default the game logs `global`, `network` and `ai` at `debug`. `HorizonsAI` then writes a few lines per seat and day (the seat's state, its goals, battles, purchases, refusals) and leaves out the lines there are hundreds of: every step, every hero's chosen objective, every hero and town at the start and end of a turn. Rows of the scorecard that come from those lines (idle hero-turns, days nobody moved) need `--trace`; the engine's own lines do not. Time turns without it. [Bug reporting](../players/Bug_Reporting_Guidelines.md#detailed-log) says how a player switches detailed logging on.

### Letting another program play a seat

`AI/BridgeAI` is a development tool: a seat whose adventure decisions come from another program, for example a script or a language model, so that the computer players can be measured against other play. Its battles are fought by `HorizonsBattleAI`. It is compiled only with `-DENABLE_BRIDGE_AI=ON`, only on Linux, and the release archiver refuses a library that contains it.

[`seat_bridge.py`](../../tools/tests/seat_bridge.py) starts a headless game with the bridge as red and owns the connection to it:

```sh
seat_bridge.py run --out RUN --snapshot BUILD --assets ORIGINAL_DATA --days 28 &
seat_client.py RUN/seat status
seat_client.py RUN/seat ask paths hero=12
seat_client.py RUN/seat do move hero=12 object=340 fight=true
seat_client.py RUN/seat do end_turn
```

- **What the player sees.** `RUN/seat` holds only the socket and the transcript. An observation contains what the interface would show that player: explored land, count bands instead of exact numbers, no level of a rival hero. `RUN/private` holds the logs of all seats and must stay out of the player's reach. All reads that depend on visibility are in `AI/BridgeAI/Observation.cpp`; keep them there.
- **Protocol.** One JSON object per line over a local socket. The game sends `hello`, then a `decision` for each turn or question, with the full observation once a day and otherwise a merge patch (RFC 7396). The controller sends `{"id":N,"cmd":...}` to act or `{"id":N,"ask":...}` to look something up. `seat_client.py SEAT help` lists both with their fields.
- **Refusals.** `bridge` means the request was malformed or not legal for this seat, `not_sent` that the game's callback declined it, and `server` that the server refused it. After the first two the same decision stays open.
- **Limits.** A decision that takes too long gets the default answer or ends the turn. So do ten refusals in a row and too many commands in one turn. If the controller is lost, the game stops, or with `--on-lost end_turn` the seat only ends its turns. `run.json` marks a game in which the bridge decided anything as not valid.
- **Replay.** `seat_bridge.py replay --of RUN` sends the recorded requests again and stops at the first observation whose hash differs.
- **Not covered.** Retreat and surrender, universities, artifact markets, artifact assembly and the spells that show the world map.

[`seat_reference.py`](../../tools/tests/seat_reference.py) plays the seat with a simple greedy player or a seeded random one.

### Controller selection

Players cannot choose a controller. Quick Combat, visible auto-fight, enemy, allied and neutral battles all use `HorizonsBattleAI`, and every computer player uses `HorizonsAI`. The game and the launcher offer no controller option.

[`battleAISelection`](../../lib/callback/BattleAISelection.h) owns this rule. It does not read the `ai.*` settings. Profiles written by older versions may still hold values such as `Nullkiller2`, `BattleAI` or `BattleAIQuick`; they stay in the [settings schema](../../config/schemas/settings.json) only so those profiles validate, and they select nothing. A player's name does not select a controller either.

Developers can still compare controllers in a headless run:

| Option | Seats | Accepted names |
| --- | --- | --- |
| `--ai NAME` | Adventure controllers in player-color order, starting with red. Repeat for more colors. | Any registered adventure controller |
| `--battle-ai NAME` | Battle controllers in the same order | `HorizonsBattleAI`, `StupidAI`, `EmptyAI` |
| `--neutral-battle-ai NAME` | The neutral side | `HorizonsBattleAI`, `StupidAI`, `EmptyAI` |

These options work only together with `--headless`. Colors without an option use the New Horizons controllers. The client stores the request in the `session` settings node, which is rebuilt from the command line at every start and never written to disk. An unavailable name stops the client before the game starts. Check the per-battle `Battle N player COLOR uses NAME` log entry to verify a comparison.

A standalone build can set `ENABLE_NULLKILLER2_AI=OFF`. A comparison build can include that library. Tests construct legacy controllers directly through `AIFactory` or their own classes.

### Other battle implementations

`StupidAI` and `EmptyAI` are simple diagnostic opponents. Older names such as `BattleAI` can still appear in saves; `AIFactory` answers them with `HorizonsBattleAI`.

## Nullkiller AI

Adventure AI responsible for moving heroes on map, gathering things, developing town. Main idea is to gather all possible tasks on map, prioritize them and select the best one for each heroes. Initially was a fork of VCAI

### R2 perk development

For new strict progression, Nullkiller checks offered perks through the shared
`canAcquirePerk` rule and retains its faction, tactical and value preferences.
An occupied tier cannot supply another legal choice, so no capacity-reservation
heuristic runs for these worlds. Weight policy2 and preference ratio `R = 2.0`
control parent probabilities, not tier legality.

Only historical captured policy2 without the strict progression marker first
prefers offered perks that do not
increase the shortage of slots needed for the parent's remaining active tiers.
The calculation uses the hero's saved registry, selected tiers and per-Skill cap;
it does not change eligibility, class weights or offer generation. Existing
faction/value preferences then rank the capacity-preserving candidates. If only
capacity-consuming perks compete with a Skill choice, the existing Skill
evaluator decides. Other historical perk policies retain their previous preferences.

If no Skill or capacity-preserving perk is offered, the AI still selects a legal
offered perk. This is a preference, not a guarantee of reaching every tier:
forced offers, class restrictions and earlier investments can prevent that.
Faction-path fixtures must isolate both learned Skills and authored starting
perks while retaining the captured rules. Historical duplicate-tier tests must
explicitly capture that old policy; current strict tests must reject a second
Basic, Advanced or Expert choice for the same Skill.

With Nullkiller2 enabled and an [isolated profile](Testing.md), run
`vcmitest --gtest_filter='NewHorizonsPerkAIJourneyTest.*' --gtest_output=xml:journeys.xml`
for the bounded sequential-offer pilot. It compares policy2 ratios1/1.5/2/3
for canonical Solmyr/Christian starting Skills, perks and class weights, using
seed17 and synthetic next-level XP through level20. XML properties retain offers,
accepted replies, development snapshots and initial/final RNG state. The fixture
uses ten Pikemen, disables Masteries and creates a fresh AI interface per level;
it is not a campaign, persistent-AI-memory test or estimate of population odds.
Different ratios can legitimately produce different downstream RNG histories.

### Adventure route integrity

Keep adventure path storage bounded. Admission or reclamation changes must preserve
queued/predecessor pointer identity, cheaper re-relaxation, required battle actions
and deterministic route selection under saturation. An `UNKNOWN` action does not
prove that a node is unreferenced or safe to recycle; allocation-limit warnings
alone justify neither increasing capacity nor discarding route alternatives.
Pair pool tests with saturated route-reconstruction controls.

Special actions on future-day chain nodes must wait for that day; earlier legal
current-day approach nodes may still execute. Preserve the future route rather
than spending its spell opportunity prematurely.

A visit can consume all remaining movement after a same-day route was planned.
An exhausted actor that has not reached its node must use the existing hero lock
and parent-index blocking to defer dependent actions, including exchanges. An
already reached node remains complete; an unexplained mismatch with movement
remaining retains its failure handling. The Swan Pond cases in
`HeroChainSourceAnchorTest` exercise the native reward and dependency blocking.

An exchange chain can retain a receiver-readiness entry before its donor arrives,
even when the receiver already occupies the meeting tile. `exportAIPathNode`
certifies that native dependency; coordinates alone do not establish intent.
Execution rechecks the current actor, indexed donor dependency, day/layer and
hero-only tile before satisfying the entry without movement. Keep donor movement
and exchange ordering intact. Real object visits, special actions and unknown
same-tile intentions retain their ordinary handling. This provenance is transient,
not saved state. `HeroChainSourceAnchorTest` covers generated exchanges and copied
or truncated dependencies.

Adventure spell goals check general casting admission even without a target tile.
`AdventureSpellExecution` pairs the outgoing request with its authoritative
`PackageApplied` result by player, type and request ID, including replies arriving
before `requestSent`. Its scoped receipt is not saved, and no receipt lock spans
submission or waiting. Request acceptance is not universal effect completion:
legacy cancellation can return an accepted request. Keep effect-specific
postconditions, including Summon Boat materialization and Town Portal movement.

### Same-day travel landing

`newHorizonsTravel::planRequiredLanding` is the shared deterministic producer
used by travel safety and AI execution. An empty plan means the hero is already
eligible to end the day; it is not an instruction to move onto the same tile.
No plan means required landing is unreachable with the current day's movement.
Captured Water Walk and Fly policies remain distinct, including historical
worlds. See [the serialization contract](Serialization.md#captured-fly-day-end-policy).

Nullkiller2 replays the finite steps through ordinary validated movement
requests and its existing wait/unlock path. Reacquire heroes after waits and
verify ownership, day, position, movement and applicable flight-layer receipts.
Recheck every owned hero before submitting EndTurn once. Rejected or changed
steps retain the turn without an unbounded retry, teleport or movement grant;
this does not recover an already stranded historical save.

Reachability never spends a speculative Forced March allowance. Only a found
route's terminal exhaustion may annotate the existing post-move grant for
readback. An annotated step requires exact movement and both existing receipt
days; it does not relax authoritative validation or the once-per-day rule.

### Parts

Gateway - a callback for server used to invoke AI actions when server thinks it is time to do something. Through this callback AI is informed about various events like hero level up, tile revialed, blocking dialogs and so on. In order to do this Gaateway implements specific interface. The interface is exactly the same for human and AI
Another important actor for server interaction is CCallback * cb. This one is used to retrieve gamestate information and ask server to do things like hero moving, spell casting and so on. Each AI has own instance of Gateway and it is a root object which holds all AI state. Gateway has an event method yourTurn which invokes makeTurn in another thread. The last passes control to Nullkiller engine.

Nullkiller engine - place where actual AI logic is organized. It contains a main loop for gathering and prioritizing things. Its algorithm:

* reset AI state, it avoids keeping some memory about the game in general to reduce amount of things serialized into savefile state. The only serialized things are in nullkiller->memory. This helps reducing save incompatibility. It should be mostly enough for AI to analyze data avaialble in CCallback
* main loop, loop iteration is called a pass
  * update AI state, some state is lazy and updates once per day to avoid performance hit, some state is recalculated each loop iteration. At this stage analysers and pathfidner work
  * gathering goals, prioritizing and decomposing them
  * execute selected best goals

Analyzer - a module gathering data from CCallback *. Its goal to make some statistics and avoid making any significant decissions.

* HeroAnalyser - decides upong which hero suits better to be main (army carrier and fighter) and which is better to be a scout (gathering unguarded resources, exploring)
* BuildAnalyzer - prepares information on what we can build in our towns, and what resources we need to do this
* DangerHitMapAnalyser - checks if enemy hero can rich each tile, how fast and what is their army strangth
* Pathfinder - core thing used to calculate paths including bypassing monsters, quests, using advmap spells
* Graph - experimental thing connecting all objects into a network by paths (using common hero characteristics), does not work without maphack, allows simplified faster paths calculation. Possibly can be used for something else
* ArmyManager - for now only helps calculating best army from two CreatureSet objects. Later may be responsible for forming ideal army for each main hero so that we know what we need to build and buy.
* ObjectClusterizer - aggregates all objects into clusters depending on which object blocks way towards them.
* DeepDecomposer - sometimes pathfinder may return path through some object which canno be simply bypassed but instead it requires something to be done first. DeepDecomposer allows to detalizing such paths. Examples: building a boat requires capturing shipyard, bypassing bordergate requires visiting masterkey tent. See AbstractGoal
* FuzzyEngines - looks like some legacy from VCAI

### Goals

Units of activity in AI. Can be AbstractGoal, Task, Marker and Behavior

Task - simple thing which can be done right away in order to gain some reward. Or a composition of simple things in case if more than one action is needed to gain the reward.

* AdventureSpellCast - town portal, water walk, air walk, summon boat
* BuildBoat - builds a boat in a specific shipyard
* BuildThis - builds a building in a specified town
* BuyArmy - buys specific amount of army in AIValue in specific town
* DigAtTile - for grail, not implemented yet
* DismissHero - sometimes we may want to get rid of some scout
* ExchangeSwapTownHeroes - puts specifc hero in garrison or extracts hero from garrison. Also makes possible upgrades and buys army in town (used by defence and startup behaviors)
* ExecuteHeroChain - moves hero accross some path (or a few heroes forming a chain in order to move army to the target hero), can bypass simple obstacles like monsters, garrisons
* ExploreNeighborTile - after AI visits initial tile for exploration - makes a few sequential explorations of nearby tiles to save some performance
* RecruitHero - recruits specific hero in specifc town
* SaveResources - locks some resources for later use during next day
* StayAtTown - stay at town for the rest of the day (to regain mana)

Behavior - a core game activity

* CaptureObjectsBehavior - generally it is about visiting map objects which give reward. It can capture any object, even those which are behind monsters and so on. But due to performance considerations it is not allowed to handle monsters and quests now.
* ClusterBehavior - uses information of ObjectClusterizer to unblock objects hidden behind various blockers. It kills guards, completes quests, captures garrisons.
* BuildingBehavior - develops our towns
* BuyArmyBehavior - buys army in towns
* GatherArmyBehavior - picks army from towns and brings it to main hero by scout, or main itslef goes for it
* RecruitHeroBehavior - recruits hero it it is either stronger than any main or there is something to gather
* StartupBehavior - scripted behavior which helps a bit on the first day. It keeps main hero in town garrison and accumulates army from initial heroes bought in tavern
* StayAtTownBehavior - stay at town to gain mana from mage guild
* DefenceBehavior - defend towns by eliminating treatening heroes or hiding in town garrison

AbstractGoal - some goals can not be completed because it is not clear how to do this. They express desire to do something, not exact plan. DeepDecomposer is used to refine such goals until they are turned into such plan or discarded. Some examples:

* CaptureObject - you need to visit some object (flag a shipyard for instance) but do not know how
* CompleteQuest - you need to bypass bordergate or borderguard or questguard but do not know how
AbstractGoal usually comes in form of composition with some elementar task blocked by abstract objective. For instance CaptureObject(Shipyard), ExecuteHeroChain(visit x, build boat, visit enemy town). When such composition is decomposed it can turn into either a pair of herochains or into another abstract composition if path to shipyard is also blocked with something.
Sometimes such decomposition may form a loop of abstract goals and will be discarded in such case. Generally the current architecture attempts to avoid decomposition as quite a heavy operation.

Composition - a goal which can be both elementar (a set of tasks) or abstract (contains unresolved abstract goal at the end). Compositions express a chain of tasks in order to achieve some reward. They consist of sequences. Each sequence is a vector of goals. Only last sequence is actually executed or decomposed. All the rest adds value to reward evaluator.

Marker - a goal used to just add value (reward) into some composition. We want to capture some shipyard not just because but in order to capture a town (or something else) later. Thus when we are capturing a shipyard we should know that later we will unlock town so we contribute towards town reward as well.
