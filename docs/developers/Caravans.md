# Caravan implementation

The town Caravan button opens Dwellings, Towns and In Transit. The window reads
player-scoped state and route estimates through `CCallback` and submits explicit
requests. The authoritative game handler validates each request and advances
caravans once when their owner's turn begins. A caravan exists only in game state.

The town button uses the original 38 × 19 wagon glyph from the Caravan
implementation handoff. The client draws it in code over the shared New
Horizons button surface. The glyph has no separate asset file.

## Code map

| Responsibility | Entry point |
| --- | --- |
| Town button, native wagon glyph and screen | [CaravanTownButton.cpp](../../client/windows/CaravanTownButton.cpp), [CaravanWindow.cpp](../../client/windows/CaravanWindow.cpp), [CaravanWindowPages.cpp](../../client/windows/CaravanWindowPages.cpp) |
| Commands from the player interface | [CaravanCallback.cpp](../../lib/callback/CaravanCallback.cpp), [CaravanPacks.h](../../lib/networkPacks/CaravanPacks.h) |
| Authoritative origin, destination, stock, price and route admission | [CaravanDispatch.cpp](../../server/CaravanDispatch.cpp), [NetPacksServer.cpp](../../server/NetPacksServer.cpp) |
| Cargo ownership and atomic state application | [Caravan.h](../../lib/caravan/Caravan.h), [CaravanPacks.cpp](../../lib/gameState/CaravanPacks.cpp) |
| Ground routing and arrival estimates | [CaravanRouting.cpp](../../lib/pathfinder/CaravanRouting.cpp), [CPathfinder.cpp](../../lib/pathfinder/CPathfinder.cpp) |
| Turn-bound progress, arrival and redirection | [CaravanMovement.cpp](../../server/CaravanMovement.cpp), [TurnOrderProcessor.cpp](../../server/processors/TurnOrderProcessor.cpp) |
| Saves, replay and destination invalidation | [CGameState.h](../../lib/gameState/CGameState.h), [CaravanState.cpp](../../lib/gameState/CaravanState.cpp), [GameStatePackVisitor.cpp](../../lib/gameState/GameStatePackVisitor.cpp) |

## Dispatch and delivery

The command visitor checks connection ownership and active turn. The game
handler validates the entire basket against current stock, resources and
routes before sending one `CaravanUpdate`. Each accepted dwelling gets one
new journey. The handler checks the next caravan ID included in the dispatch
request so retransmitting an accepted basket cannot purchase it twice.

Dwelling purchases use `townRecruitmentOffers::query` and the dwelling's normal
recruitment price without a hero buyer. Species alternatives on a stock row
share one quantity. A town transfer uses the town object's physical garrison
slots. The transaction prepares whole-stack transfers and partial splits before
committing. Partial splits follow the ordinary army split rules. The transferred stack retains experience and
portable training data. Recruiter-specific training follows the normal rule
for crossing an army boundary. There is no transportation fee.

The origin must belong to the sender. The destination may belong to the sender
or an ally. The destination's owner at authorization is part of the journey.
Capture suspends delivery immediately, and the player must select a friendly
destination even if the original town is recaptured. A town-origin caravan can
be recalled to its origin while that town is friendly. Redirection and recall
leave the current tile and accrued movement intact.

Delivery plans space for the whole cargo before changing the destination. The
planner uses the existing army placement rules. Incoming stacks carrying equipment or
independent local bonuses need an empty slot. Field Instructor bonuses derived
from training receipts can be rebuilt after a merge. If the whole cargo does not fit, it waits intact. A garrison engaged
in battle is unavailable for transfers and deliveries.

| Status | Transition |
| --- | --- |
| Travelling | The next owner turn recalculates the route and consumes the daily allowance. |
| Blocked | Leave the position and cargo in place, then retry on a later owner turn. |
| Awaiting redirection | Hold until the owner chooses a friendly destination. |
| Awaiting garrison space | Keep the complete cargo at the town and try delivery on the next owner turn. |

## Configuration

Set `settings.caravans.rules` in [gameConfig.json](../../config/gameConfig.json)
or in a mod's settings. Map initialization code can override the rules with
`CMap::overrideGameSetting`. The `enabled` flag controls access to dispatch and
the town button. A disabled world uses the original Split Army button.
`dailyMovement` defaults to 1,500 and accepts a positive 32-bit integer. The
game captures both values when it creates the world. The NH Options
**Caravans** request (`ExtraOptionsInfo::caravans`, `--caravans on|off` for
`--testmap` starts) can only turn the captured flag off; on keeps the installed
rule. `IGameInfoCallback::areCaravansEnabled()` reports the captured flag.
Without caravans, dispatch and redirection are refused and the AI plans none. Changing installed settings
affects new games. A saved game keeps its own captured values.

## Travel and persistence

The land profile runs through the adventure pathfinder's frontier and
uses map visit directions, tile occupancy and creature guarding. New Horizons
terrain and road costs are scaled to classic map points so an ordinary step
costs 100 points. Each turn consumes whole steps and recalculates the route
from the current tile. Newly dispatched caravans first move on the following
turn. With no route, cargo waits until a later turn can find one.

The ground profile supports explored land and paired Subterranean Gates. Routes
exclude boats, adventure spells, ordinary monoliths and visits that require
a hero to pay a toll, complete a quest or trigger combat. A hostile hero on a
tile or a guard controlling a passage can force a detour. Allied heroes can
share a tile with a caravan.

Provisional format 1181 stores the rules, active journeys and detached cargo.
Earlier supported worlds load with caravans disabled and an empty list. The
final format number is assigned when the feature lands. Each journey visit,
redirection or suspension advances its revision. An update must match the
previous journey and its revision, so an outdated command cannot overwrite a
newer destination. The game handler and its client replica apply the same
update packet. Replay uses those packets and the normal world snapshot. Live
peers need compatible software. See
[Serialization](Serialization.md#current-save-boundary).

The in-memory revision is an unsigned 64-bit integer. Its wire encoding appends
two unsigned 32-bit values through the standard integer codec. The low word
precedes the high word. Loading
widenes the high word before shifting it left by 32 bits and combines the low
word. The pre-caravan world gate omits the whole caravan state in historical
formats. Replay packets use the same Journey codec as world snapshots.

## AI integration

Nullkiller considers caravan orders in its existing recruitment and town
defense planning. Its recruitment pass looks for a safe owned town with a
main hero present and an arrival in at most two turns. Its defense pass
considers the earliest uncovered threat and counts timely cargo already on its
way. It proposes an order when one additional shipment can bring projected
defense above the existing safety threshold by the deadline. If a garrisoned
hero would defend with their own army, the planner leaves that defense to the
existing hero goals.

Dwelling purchases use the resources available after other AI goals have
reserved funds. The planner leaves at least half of each transferred stack at
its origin and skips towns with a known threat as donors. It keeps one active
shipment per origin and accounts for its own incoming cargo when checking the
destination garrison. It can redirect a stranded shipment after capture to a
reachable, safe owned town with room for the cargo.

[CaravanReinforcement.cpp](../../AI/Nullkiller2/Behaviors/CaravanReinforcement.cpp)
selects candidates. [DispatchCaravan.cpp](../../AI/Nullkiller2/Goals/DispatchCaravan.cpp)
rechecks the chosen goal and submits one ordinary command. The
[shared delivery planner](../../lib/caravan/CaravanDelivery.cpp) supplies the
garrison fit rules for both the AI forecast and authoritative delivery.

## Verification

| Test fixture | Coverage |
| --- | --- |
| [CaravanTest](../../test/game/CaravanTest.cpp) | Batched dwelling recruitment, cost and stock, duplicate dispatch, town transfer, blockades, alternate routes, capture, redirection and recall, full garrison and turn resumption |
| [CaravanRoutingTest](../../test/pathfinder/CaravanRoutingTest.cpp) | Terrain and roads, explored tiles, guards, hostile occupation and whole-step travel estimates |
| [CaravanArmyTest](../../test/game/CaravanArmyTest.cpp) | Splits, experience, training, local traits, projected morale and mana, and atomic delivery refusal |
| [CaravanPublicationTest](../../test/network/CaravanPublicationTest.cpp) | Accepted update delivery, replay recording, and rejection before world state changes |
| [CaravanStateTest](../../test/serializer/CaravanStateTest.cpp) | Replay packet application, duplicate update rejection, settings, cargo and status round-trip, and compatibility with pre-Caravan saves |
| [CaravanReinforcementTest](../../test/nullkiller2/CaravanReinforcementTest.cpp) | Nullkiller recruitment and defense planning, budget and timing gates, garrison capacity, donor protection and accepted dispatch and redirection commands |

Configure the existing Linux native tests and use their isolated TEST resource
view with Heroes III Complete `Data` and `Mp3`. A test filter still loads the
TEST resources. See [Building for Linux](Building_Linux.md#new-horizons-focused-state-checks).

The resource view contains `config`, `Mods`, `test/testdata`, `Data` and `Mp3`.
On Linux, expose it as the `vcmi` directory under a dedicated `XDG_DATA_DIRS`
root. Use disposable `XDG_DATA_HOME`, `XDG_CONFIG_HOME` and `XDG_CACHE_HOME`
directories for the test process.

```sh
git submodule update --init test/googletest
cmake --preset new-horizons-linux-test -DPython3_EXECUTABLE="$NH_PYTHON" -DENABLE_NULLKILLER2_AI=ON
cmake --build build/new-horizons-linux-test --target nhCaravanTest nhCaravanAITest --parallel 10
test_bin_dir=/absolute/path/to/build/new-horizons-linux-test/bin
cd /absolute/path/to/isolated-test-resource-view
"$test_bin_dir/nhCaravanTest" --gtest_filter='Caravan*'
"$test_bin_dir/nhCaravanAITest"
```

In the town UI, verify all three tabs at native resolution, including quantity
selection, rejected orders, route changes, and an arrival after loading a saved
journey. Use this sequence for visual and gameplay acceptance.
