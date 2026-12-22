# AI

There are two types of AI: adventure and battle.

**Adventure AIs** are responsible for moving heroes across the map and developing towns  
**Battle AIs** are responsible for fighting, i.e. moving stacks on the battlefield  

## Independent New Horizons controllers

Every game uses `HorizonsAI` for adventure and `HorizonsBattleAI` for combat. Both controllers are C++ implementations. They require game data and use the engine's rules, pathfinder and validated commands. There are no model weights or training step.

The adventure controller scores visible goals and compares short sequences of objectives. It revisits a decision when the server acknowledges movement, a battle or a town action. Each hero remembers directed edges actually crossed during its turn. It can turn back from a dead end, but cannot spend the rest of that turn repeating the same edge. Town recruitment uses the saved Leadership rules. Governor appointments preserve a field commander. Project scores use cost, completion time and quoted income or growth. The score weights are implementation assumptions.

The combat controller selects a legal action for each active stack. Enemy damage, expected retaliation, reachable attack positions and future contact contribute to its scores. Hero actions compete for casting mana and command opportunities through the game's spell and Order rules. The implementation and its supported action types live under `AI/HorizonsBattleAI`.

### Refused requests

The server validates every request and can refuse one. Neither controller may repeat a refused request without a bound.

`HorizonsAI` reads `PackageApplied::result` for each request it sent:

- A refused query answer is sent again with a safe legal answer (0, or the first legal level-up reply), at most three sends for one query. Mastery and Command enhancement queries use their dedicated reply packs and always receive an answer, the first choice when the scorer fails.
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
- **Treasury reserve.** While the next step towards a hall only lacks gold and everything the hall still needs is at most `goals.hallDays` days of income away, `treasuryReserve` keeps the step's price back. A threatened town ignores the reserve. While a goal is short of power, recruitment ignores all but `goals.shortHallShare` of it. Recruitment, other structures, support machines and a third or later hero spend only the gold above it. Without the reserve, daily recruitment emptied the treasury and the Town Hall was never built.
- **Patience.** A goal needs the power to beat the largest guard its visible number allows. Refused for `goals.patienceDays` days, it needs only `goals.expectedMargin` times the expected guard, because an army at the limit of its hero's command stops growing. A loaded game starts counting again.
- **Heroes.** `hireWorth` prices a hire: the troops the hero brings, a share of a day's walking that shrinks with the heroes already there, and a governor's seat if a town has none. The player hires while that is worth the gold and the target count for the day and the number of towns is not reached (`heroes` in the settings). Among the tavern's offers a hero who may command more than the best one at hand ranks higher.
- **Stakes.** `conquestReward` adds 60% of the defending army's strength to the value of an enemy hero or town, so a large army accepts a costly fight it wins. `enemyHeroFactor` scales an enemy hero's visible army by its level (`fights.heroFactor`, `heroLevelFactor`, `heroFactorLimit`); the level stands in for skills and spells the controller cannot see.

- **Losses.** A fight is refused when the expected guard exceeds `fights.acceptRatio` of the hero's power. Below that the projected loss is `lossShare` times the ratio to the power `lossExponent`, both fitted to logged fights. The `guard choice` lines are written only at trace level: there are hundreds a turn.
- **Safety.** The `safety` settings hold the reach an unseen movement is given, how long an enemy out of sight is remembered, when a hero flees a battle, and when a tavern is too close to an enemy for hiring. The `attacks` settings limit how far away an enemy town or hero is attacked and what it is worth. The `boats` settings limit how many heroes sail. The [controller's README](../../AI/HorizonsAI/README.md) explains the rules.

The numbers live in [`adventure.json`](../../config/ai/horizons/adventure.json), chosen with the benchmarks below.

### Strength benchmarks

Two headless benchmarks measure the controllers against the older ones. Record both before and after a scoring change, and keep the change only if neither gets worse.

- **Battles.** [`headless_duel.py`](../../tools/tests/headless_duel.py) plays one battle-only map with `--battle-ai` per side. A suite plays every position and seed twice with the controllers' sides exchanged. Most positions are decided by the armies, so compare the surviving-value margin and the positions lost from both sides, not only the win count.
- **Campaigns.** [`ai_campaign_match.py`](../../tools/tests/ai_campaign_match.py) plays an AI-only match on a real map with `--ai` and `--battle-ai` per colour, up to a fixed day. The server logs one `Standing` line per player and day (towns, heroes, army strength, best hero level, experience, income), and the driver sums the last standing per adventure controller. Play each map and seed twice with the seats exchanged. The headless client ends a test game when red wins or loses.

- **Scorecard.** [`adventure_ai_scorecard.py`](../../tools/tests/adventure_ai_scorecard.py) reads the client logs of headless games and prints, for a chosen day, towns, heroes, hero level, experience, army, income and explored share, the time each turn took with and without its battles, the battles by opponent (neutral guard, hero, town) every hero lost with the day and what beat it, and how many fled a battle and lost only their army. It reads only lines the engine writes for every seat: `Standing`, the turn hand-overs, and the headless `Battle N side ...` lines. So it scores `HorizonsAI`, another controller or a person the same way. For `HorizonsAI` seats it adds, from that controller's own log lines, mines, idle hero-turns with their reasons, days on which a seat moved nobody, gold left at the end of the turn by week, and projected against actual losses. With `--seats` it prints one line per player from the engine's lines alone, including mines, gold and movement used.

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
| `--battle-ai NAME` | Battle controllers in the same order | `HorizonsBattleAI`, `BattleAI`, `BattleAIQuick` |
| `--neutral-battle-ai NAME` | The neutral side | `HorizonsBattleAI`, `BattleAI`, `BattleAIQuick` |

These options work only together with `--headless`. Colors without an option use the New Horizons controllers. The client stores the request in the `session` settings node, which is rebuilt from the command line at every start and never written to disk. An unavailable name stops the client before the game starts. Check the per-battle `Battle N player COLOR uses NAME` log entry to verify a comparison.

A standalone build can set `ENABLE_NULLKILLER2_AI=OFF` and `ENABLE_BATTLE_AI=OFF`. A comparison build can include both legacy libraries. Tests construct legacy controllers directly through `AIFactory` or their own classes.

### Other battle implementations

`BattleAI` provides the legacy search profiles described below. `StupidAI` and `EmptyAI` are simpler optional or diagnostic opponents.

Each battle AI consist of a few classes, but the main class, kind of entry point usually has the same name as the package itself. In BattleAI it is the BattleAI class. It implements some battle specific interface, do not remember. Main method there is `activeStack(battle::Unit * stack)`. It is invoked by the system when it's time to move your stack. The thing you use to interact with the game and receive the gamestate is usually referenced in the code as `cb`. `CPlayerSpecificCallback` it should be. It has a lot of methods and can do anything. For instance it has battleGetUnitsIf(), which returns all units on the battlefield matching some lambda condition.
Each side in a battle is represented by an `CArmedInstance` object. `CHeroInstance` and `CGDwelling`, `CGMonster` and more are subclasses of `CArmedInstance`. `CArmedInstance` contains a set of stacks. When the battle starts, these stacks are converted to battle stacks. Usually Battle AIs reference them using the interface `battle::Unit *`.
Units have bonuses. Nearly everything aspect of a unit is configured in the form of bonuses. Attack, defense, health, retaliation, shooter or not, initial count of shots and so on.
When you call `unit->getAttack()` it summarizes all these bonuses and returns the resulting value.  

One important class is `HypotheticBattle`. It is used to evaluate the effects of an action without changing the actual gamestate. It is a wrapper around `CPlayerSpecificCallback` or another `HypotheticBattle` so it can provide you data, Internally it has a set of modified unit states and intercepts some calls to underlying callback and returns these internal states instead. These states in turn are wrappers around original units and contain modified bonuses (`CStackWithBonuses`). So if you need to emulate an attack you can call `hypotheticbattle.getforupdate()` and it will return the `CStackWithBonuses` which you can safely change.  

## BattleAI

### Search profiles

`AIFactory` registers these BattleAI profiles. They are reachable only through the
headless options in [Controller selection](#controller-selection) and through tests.

| Factory name | Candidate beam | Future-actor prefix |
| --- | --- | --- |
| `BattleAI` | Existing reference search | Uncapped |
| `BattleAIBeamOne` | One shortlisted candidate | Uncapped |
| `BattleAIQuick` | One shortlisted candidate | Two activation bodies |

Uncapped retains the existing configured round horizon. Beam and prefix limits apply to admitted canonical ordinary-creature
forecasts; unsupported contexts retain reference evaluation. These are search
approximations: choices and casualties may change, while gameplay rules, damage
formulas, resource costs and authoritative action validation remain unchanged.

The prefix counts living scheduled creature bodies, not individual strikes.
Only the chosen action's already-active body is exempt, at most once. Each
admitted body completes its ordered strikes, retaliations and lifecycle before
the next budget check. A no-action continuation has already spent its anchor
activation, so every future body counts, including that anchor in a later round.
A prefix may end before the chosen action is reached; it does not guarantee a
complete exchange forecast.

Each controller owns an immutable profile. `activeStack` installs it in a scoped
thread-local policy; nested scopes restore the preceding policy, and worker
threads must enter their own scope. Diagnostic collection does not select it.

See [factory registration](../../lib/callback/AIFactory.cpp) and
[profile policy](../../AI/BattleAI/BattleSearchPolicy.h).

### Responsibility boundaries

`BattleAI.cpp` owns callback/action orchestration. Its private `BattleAITiming`
implementation owns per-battle diagnostic state, locking, reporting and the
stack-owned callback timing scope. This is separate from the call-local Hero
Action timing machinery. A submission may destroy the AI owner: the timing
scope retains shared diagnostic state, never a pointer back to that owner.

`AttackPossibility` projects one candidate's ordered strikes;
`BattleExchangeVariant` applies and scores that candidate and subsequent actors
in a detached battle. Both use `BattleShroudStrike` for the same read-only
per-strike facts. Query those facts afresh at each hit's existing phase; do not
carry eligibility across intervening damage or marker changes. These forecasts
reuse authoritative rules but do not replace authoritative execution.

Precomputed spell expectations and terminal target heuristics borrow their
source values until action acceptance succeeds. Preserve selection precedence,
rejection gates and the final `baseline + forecast` operation order. Binding a
view must not eagerly evaluate the float or mutate live/parent/sibling state.

### Detached forecast integrity

Use current allegiance/controller and caster perspective where authority requires
them; original side is not a substitute for current hostility. Preserve exact
creature-target IDs through enumeration, validation and reacquisition. A missing
ID must not select another unit sharing its hex; neutral location targets retain
their separate contract.

Position, alive/ghost state, clone backlinks, visible obstacles and wall/gate
changes must invalidate corresponding projected geometry and caches. Reserve
inherited live/ghost unit identities without silently changing legacy allocation.
Keep live/parent/sibling branches isolated and capture branch-owned effect values
before an ancestor expires. Age only effects owned by the modeled clock; the
source-specific timed-arrival limits below still apply.

Obstacle knowledge belongs to the observing callback, not the army currently
being valued or moved in a forecast. Enemy-bypass reachability and obstacle-damage
caches must retain that observer perspective. An all-knowing callback may use the
requested side's knowledge; a player forecast must neither discard its own known
hazards nor discover hidden enemy obstacles by switching sides.
Returned reachability must own its destruction-cost snapshot: retaining, copying
or moving a result must not borrow a caller's temporary query parameters.

Merge pending effect updates before selector filtering. Preserve distinct equal
bonuses, source/identity/value-type distinctions and ordered add/refresh/remove
behavior. Copy actual affected shot/retaliation consumption while retaining each
resource cache's owner binding. Per-strike eligibility and later exchange loops
must agree with authority; a direct-helper test does not prove that the production
caller supplies the required sequence information. Temporary-unit healing/damage
scoring needs explicit Boolean predicates, not signed flags used as truth values.

Forecast scripted post-strike state through an explicit deterministic bridge for
the required mutation, not blanket dispatch of combat scripts that may cast,
damage, heal, animate or log. Apply marks after the resolved hit, never during a
read-only target probe. Retain the owning hypothetical battle for borrowed unit
and bonus state, and preserve the pre-effect damage baseline while invalidating
current marked-damage caches on removal or expiry.

Compare actual health, actions, resources and RNG; AI scores are not physical hit
counts. Retain the legal, meaningful AI/server controls and fixture boundaries
described below rather than forcing a chosen action through invented setup.

### Final Hero Action selection

`HeroActionSelection` selects from the evaluator's finalized candidate roster;
it does not generate legal actions or compute their utility. Preserve roster
order and strict floating-point comparison: the first exact maximum wins.
Approximate equality applies only to admission against the cached no-cast
baseline, not to choosing the maximum. Preserve utility grouping and the existing
ineffective-score fallback; do not add a raw Order prior or another baseline.

Mandatory Orders retain their admission. A nonmandatory typed Metamagic or Divine
Mandate follow-up below or approximately equal to baseline retains its allowance;
ordinary optional actions must be strictly and meaningfully above baseline.
Selection does not replace authoritative validation, payment or dispatch.

The optional call-local observer receives copied candidate identities and values,
then the selected ordinal, baseline and disposition. It must not mutate gameplay
or retain a branch/provider, and is neither serialized nor a submission receipt.
Keep full-roster ranking and state/RNG isolation tests separate from native Order
effect tests; a legal tied spell must not prevent testing an Order's mechanics.

### Equivalent Vengeful Vines forecasts

Final-value reuse is local to one Hero Action evaluation. It must retain every
legal candidate, its original geometry and roster order, ordinary spell projection
and accepted-action bookkeeping. Reuse the exact completed floating-point value,
not a reconstructed score or only its continuation component. The authoritative
cast still receives the selected candidate's own geometry; reflection can depend
on its first hex even when detached forecasts are equivalent.

An affected-unit set is not an equivalence proof. The mechanics receipt preserves
ordered normalized recipients separately for each prepared effect, including
empty lists, and effective target-derived mechanics such as Concentration. Death,
rebirth allocation and once-per-side reactions can depend on recipient order.
The AI additionally binds effective cast options and allowances to its unchanged
parent, caster and scoring context. Unsupported casts break the reuse sequence.

Effect capabilities attest the loaded native implementation, not effect names
or a configured flag. The standard timed-effect capability includes its exact
ordered Shield and Bind patch identities; those patches preserve Vines behavior.
Unknown implementations, patch chains or dependencies must fail closed to
ordinary evaluation. The damage calculator and reachable Focus Magic or Hex of
Pain reactions must also be certified before skipping continuation work.

Validate all candidate values, chosen actions, complete state and both RNG streams
with reuse enabled and disabled. Work counters may legitimately differ; timing
observations are separate from semantic equality and from Windows acceptance.

### Future-actor melee reactions

`BattleExchangeFutureAttack.cpp` routes ready Overwatch, accepted Brace and
standalone Battlecraft pre-emption through the shared attack preview and receipt
replay. Use the nearest currently reachable legal approach to the requested target
and its physical travel distance; Protect's resolved recipient determines Brace
readiness. Battlecraft checks both that recipient and the requested Ward, since
a later primary blow may reach the Ward. Its canonical readiness can admit the
current hex, without inventing movement. An affected unit's marker changing to
the current round confirms accepted Battlecraft use even when its hit is fully
absorbed; readiness or generic retaliation metadata alone is not a receipt.
Never manufacture distance from movement allowance or choose a longer route to
trigger a reaction. Target probes own detached children and reacquire their units
there.

Full attack replay already includes every ordinary strike. Its explicit completion
result stops the exchange caller's extra-hit loop; ordinary fallback retains
single-hit ownership. `allowRetaliation=false` is not a counterattack identity:
later-hit and direct single-hit calls retain their no-movement-prefix contract.
Pure-Charge future distance and unreachable-target damage remain historical
approximations outside this reaction path. These contracts do not establish
turn-time improvement.

### Current-rule spell fixtures

Current weighted-perk capture requires active hero development rules and their
class-weight table. Do not disable Commands while retaining that current capture:
expanded hero ratings also require Commands. To isolate spell valuation, keep the
current rule pair and neutralize command effects in the fixture. Historical tests
must explicitly preserve their matching captured context instead of weakening
production validation or silently converting all fixtures to legacy rules.

Retired hero spells need separate availability and historical-behavior fixtures.
For example, current Sacrifice has `heroAccess=false`; an inscribed spell must
still be rejected under that captured roster. A historical saved-v3 fixture may
explicitly omit that marker to exercise its older default-access behavior. Keep
the override local to the captured fixture, verify unrelated rows are unchanged,
and retain a current-roster rejection control. Do not reactivate canonical data
merely to preserve a positive AI test.

Metamagic continuation tests must establish a typed spell allowance before AI
evaluation. Legacy pending counters alone do not grant it in a Commands battle.
Prefer accepted paid triggering casts and assert the resulting grant's source,
legality and payment. Check that preview preserves the live allowance ledger,
mana, serialized unit state and RNG; validate submitted follow-ups through the
authoritative action path. Perk setup must retain Basic/Advanced prerequisites.
These fixture grants do not prove ordinary class-weighted perk acquisition.

Choose damage witnesses for their actual current semantics. Implosion uses a
percentage of current aggregate Health with a final floor, so a one-HP target
cannot establish positive damage credit. A generic flat-damage valuation test
should use a current flat-damage spell, retaining meaningful victim, summon,
partial-damage and read-only assertions rather than changing expected results.

### New Horizons timed arrival snapshots

`HypotheticBattle` branches must retain the timer state present when they are
constructed, even if the underlying battle or another branch subsequently
advances. Infernal Beacon and Reserve Discipline attach unit-local
`HERO_SPECIAL` / `N_TURNS` bonuses when a gated creature arrives. These bonuses
belong to the forecast's captured effects and age on its existing round clock.
Inactive recipients must also be captured at branch construction; waiting until
their first query would import a later parent's expiry.

This classification is deliberately limited to those timed hero-special effects,
not every timed bonus. Inherited bonuses may have a different owning clock.
Future timed `HERO_SPECIAL` producers must be checked against that ownership
assumption. Permanent specialties, Spell Lock preservation and activation-clock
effects retain their existing paths. No save format or live battle rule changes
are required for this forecast correction.

The four real-arrival regressions in `NewHorizonsDemonicGatingTest` cover expiry,
parent/sibling isolation and first reads after parent or live advancement.

BattleAI's most important classes are the following:

- AttackPossibility - one particular way to attack on the battlefield. Each AttackPossibility instance has multiple ...DamageReduce attributes. These represent how much damage an enemy will lose after our attack. Effects can reduce this damage. We add them up and this value is used as attack score.

- PotentialTargets - a set of all AttackPossibility instances

- BattleExchangeVariant - it is an extension of AttackPossibility, a result of a set of units attacking each other for a fixed number of turns according to the turn order. It is kind of an oversimplified battle simulation. A set of units is restricted according to AttackPossibility which particular exchange extends. Exchanges can be waited (when stacks/units wait for a better time to attack) and non-waited (when stack acts right away). For non-waited exchanges the first attack score is taken from AttackPossibility (together with various effects like 2 hex breath, shooters blocking and so on). All the other attacks are simplified, only respect retaliations. At the end we have a final score.

- BattleExchangeEvaluator - calculates all possible BattleExchangeVariants and selects the best

- BattleEvaluator - is a top level logic layer which also adds spellcasts and movement to unreachable targets

BattleAI itself handles all the rest and issues actual commands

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
