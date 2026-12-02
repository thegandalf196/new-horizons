# New Horizons regression safeguards

Keep one maintained invariant and reproducer per recurring defect; retain raw failing attempts privately. Do not erase a failure by narrowing a filter, changing admission or treating a green successor as proof of the original platform.

## Scene and ownership lifecycle

See the [combat restart guardrail](NH_PERFORMANCE_EXPERIMENT.md#combat-restart-guardrail) for exact ownership/repaint ordering and Linux acceptance limits. Run `nhWindowSceneRedrawTest` and `client/tests/check-battle-restart-teardown.py`, then an ordinary human combat→Settings→Restart→new adventure and menu→new scenario witness. Source checks do not certify pixels.

Pre-teleport transition snapshots must render on the GUI thread before the
received teleport changes game state. The receiver releases the interface mutex
while waiting, then checks cancellation again after reacquiring it. Scene
teardown cancels pending captures before network join; late callbacks must not
retain or paint a retired scene. Failed dispatch or capture requests orderly
application shutdown, not silent termination of only the receive thread.
`nhMapTransitionSnapshotTest` and `client/tests/check-teleport-snapshot-thread.py`
cover the rendezvous, queue publication/rollback and shutdown wiring. Retain
visible surface/underground traversal and restart witnesses separately; pure
checks do not establish GPU or platform acceptance.

Before delivering a battle result, retain the admitted primary and additional
receivers for both sides and any admitted spectator. A human interface may
unregister its auto-resolve AI during its own callback; that must not destroy the
AI or omit its terminal callback. Deliver each admitted identity once in stable
order on the calling thread, before `battleFinished`; newly registered receivers
must not receive the old result. `nhBattleEndDispatchTest` covers these ownership
and ordering rules. A bounded Linux SDL3 ordinary-game witness also covered
instant-finish confirmation, the result and captured-garrison dialogs, return to
the adventure map and normal Quit; both sides emitted one terminal AI summary.
That authored fixture had loader diagnostics and did not reproduce the reported
slow fight. Windows, restart and broader interaction acceptance remain separate.

A battle callback lists the game state's raw `BattleInfo`, which is freed when
`BattleEnded` is applied. `CClient::battleStarted` records every callback it
registers a battle on, including the spectator interface's own adventure
callback, in `BattleCallbackRegistry`; `battleFinished` ends exactly that record.
An all-AI GUI game once left the battle on the spectator callback, and the
defeated monster's fade-out then read the freed battle in
`attackedMonsterDirection` (exit 139). A callback still listing a finished battle
is logged as "still listed" and ended. `nhBattleCallbackRegistryTest` covers the
registry. The GUI witnesses are an all-AI `--testmap` fight against neutrals and
a human game watching an AI fight neutrals in sight: no crash and no "still
listed" line.

A repaint that `CIntObject::redraw()` defers from the network thread is drawn at
the next frame only while its widget is still active (`takeDrawable`). Retiring a
battle without a result window (spectator, replay) pops its window, which stays
parked in `disposed` until the frame ends, and releases the `BattleInterface` at
once. An all-AI `--testmap` fight in view once crashed the next frame (exit 139)
painting the queue's `StackBox`, which read the released interface in
`getHoveredStacksUnitIds`. `nhWindowSceneRedrawTest` covers the parked repaint.
The GUI witness is an all-AI `--testmap` hero battle on screen ending without a
crash and the adventure map continuing.

Generated user Maps must remain refreshable after initialization and resolve through the core resource origin before map/header loading, without losing user-map override precedence. Retain `GeneratedMapCreatedAfterInitializationIsRefreshable` and `LateGeneratedUserMapHasCoreOriginAndLoadsHeader`; these filesystem fixtures do not establish rendered Battle Only Begin acceptance.

## Gameplay and forecast integrity

- Value health gains against the healed projected unit, including restored
  creatures and their Leadership Efficiency. Health losses retain the original
  victim's identity and damage basis. Capping restoration against a survivor's
  pre-heal health can discard most of a revival's value. Keep the restoration,
  partial-wound, no-change and damage controls in `HeroActionUtilityTest`, plus
  `MiracleWorkerActualAIChoosesPaidRestorationWithOrdersCompeting` for the actual
  paid spell route with Orders still available.
- Detached death-source and Rebirth forecasts must use visibility-guarded Hero
  queries. Internal full-rule Hero access must not turn an opposing player's
  hidden policy into a known perk rank or a predicted spawn. Preserve own-side
  and spectator knowledge, unknown neutral/opposing policies, source/branch
  state and RNG isolation in `ElementalRebirthVisibilityAITest`. Nullable army
  context uses the same canonical knowledge check; explicit forbidden queries
  must still be rejected. `EnemyBattleFormArmyBoundaryTest` covers known, hidden,
  spectator, invalid and detached contexts without importing private army data.
- Creature upgrade requests must name an actually available upgrade before
  Leadership checks or cost lookup. Having some upgrade does not admit a
  self-upgrade or unrelated creature ID. Retain
  `UnofferedUpgradeRequestsRejectAtomicallyBeforeCostLookup` under current and
  historical captured rules: rejected requests change neither army nor resources,
  stock or spending statistics, and a subsequent valid upgrade still succeeds.
- Automatic town siege assembly in format 1159 uses all seven ordinary slots
  without Leadership count caps or creature-tier placement restrictions. Use
  canonical admission for transfers, alternate slots and whole legal swaps;
  conserve creature counts across both armies. Numerical per-slot limits belong
  only to explicitly historical captured profiles. Under those profiles, a
  blocked strongest source must not be retried unchanged or starve legal
  lower-priority sources. Keep `NewHorizonsTownSiegeLeadershipTest` with current
  unrestricted admission, historical limits and upgrade parity controls.
  Assembly conservation does not change the existing conquest callback that
  clears the defeated town's remaining garrison.
- A range-for over a dereferenced temporary shared BonusList owner can dangle. Retain the owning list through iteration. Keep distinct equal bonus identities, ordered/raw aliases, child ADD/removal/UPDATE and branch aging isolation controls.
- Use authoritative action/activation/controller APIs and legally earned perk/Metamagic allowances in fixtures. Do not forge state to bypass admission. Damage must be meaningful and survivable where later assertions require a living stack.
- Protect redirects the primary victim, not the original melee contact geometry.
  Derive collateral from the Ward's contacted hex. A nonadjacent Protector can
  retaliate against the attacker without adjacent counter collateral; do not ask
  adjacency-only helpers to invent a direction for that remote counter. Keep
  `ProtectAttackPreviewTest` coverage for native/forecast damage, retaliation,
  Order consumption, continuation search and live/parent/sibling isolation.
- A Skirmisher's firing destination must survive selected-attack replay for both
  owned and direct legal previews; ordinary shots and stray shooting `from`
  fields must not move the actor. Retain
  `SelectedSkirmisherReplayKeepsTheFiringHexForOwnedAndDirectPreviews` and
  `ShootingPositionRestoreRejectsStrayFieldsAndForeignQueryOwners`, including
  source/parent/sibling, preview and both-RNG checks. Endpoint restoration alone
  does not establish movement-reaction or Counterfire correctness. A legal shot
  need not outrank Wait: retain the complete normal/waited exchange comparison
  and actual validated Wait-to-moved-shot sequence in `NewHorizonsArcheryAITest`.
- Owned Skirmisher candidates must supply the firing position before movement
  reactions are projected. Keep the nonlethal and lethal
  `OwnedSkirmisherOverwatchMatchesDirectPreviewAndNativeMoveThenShot` and
  `LethalOwnedSkirmisherOverwatchPreventsOutgoingShotInPreviewAndNative` cases:
  a real Wait arms Overwatch, a stationary shot does not trigger it, and a lethal
  entry reaction prevents the outgoing shot. Compare owned/direct forecasts
  with authoritative execution, including health, ammunition and round receipts;
  preserve source/sibling state and both RNG streams while forecasting.
- Exercise unselected, cancelled and valid Gating reserve choices; an unset creature
  identity must not be dereferenced. Check localization separately. Cover field
  and siege battles with heroes and war machines when validating fortification
  target indexes. Preserve the exact reproducer when assigning a cause or proving
  a repair; do not attribute a failure to a unit without evidence.
- Finalize Plague at actual completion, not WAIT/free cast; hostile Spell Lock pauses countdown, Time Stop uses its distinct clock and Frozen retains its same-round receipt.
- Applied attacks retain pre-hit/after-attack snapshots needed for native Rebirth, Elemental Memory, Hex and Cleave. Skip only data mathematically unused by probes; compare exact scores/actions/state/RNG.
- Deep Flank uses pre-hit contact geometry for the primary shot, but friendly Magog splash casualties must disappear from the next live and freshly detached contact/damage query. `AcceptedMagogSplashDeathRemovesCurrentContactPremium` requires a real accepted shot and both recorded collateral deaths; do not replace these with injected casualty packets or retroactively strip the first shot's premium.
- Persist source-owned control, caster provenance and casualty cohorts. A packet reconstruction is not ordinary world mid-battle save support.
- Read saved policies from the captured context. Missing historical blocks retain documented compatibility; malformed present data is not absence. Reject contradictory current retired Gambler flags before reader installation, visitor mutation and server broadcast.
- Hero spell receipts must not require the optional Light-school identifier when
  the captured shared Hero Action budget is disabled. Keep strict school lookup
  and allowance validation when it is enabled. Run `LegacyForgetfulnessDamageTest`
  with and without New Horizons loaded; retain current Divine Mandate and
  Metamagic cast controls rather than substituting test-only spell bonuses.

## Adventure movement

A same-turn Water Walk route may spend its last Movement Point landing on legal
land. Check the destination's turn limit for that final step while retaining the
source's day-rollover restriction and the preceding reserve and barrier checks.
`NewHorizonsProtectedMobilityTest.PaidWaterWalkAutoRouteCanLandOnItsLastMovementPoint`
covers a paid cast, 29/30/31-point routes, ordinary land endpoints and authoritative
water/land movement. Empty-water endpoints retain their existing behavior.
Native coverage does not establish rendered save/load or next-day expiry.

## Build and test evidence

Include concrete definitions needed by serializer instantiation; avoid broad headers or API casts to conceal a fixture error. C++20 designated initializers follow declaration order; mixed numeric `min/max` calls need a common type on every platform. Static native tests must not falsely claim the copied facade was mapped.

Case-collision/early-refusal fixtures must model impossible-on-this-host inputs explicitly and assert later parsing is not reached. Keep native target-platform tests separate from mocked or host-only checks.

## Packages, privacy and dependencies

Use [Windows acceptance](NH_WINDOWS_ACCEPTANCE.md) and [NHART delivery](NHART_DELIVERY.md). Verify the complete actual archive and resolved dependency graph, including static/header-only source and notices. PE import closure is not dynamic-load proof. Missing source patches or notices must be recovered from the exact producer, not concealed by upgrades or blanket allowlists.

Scan binary ASCII/UTF-16 strings as well as text; successful compilation and stripping debug sections do not establish privacy. Preserve compatible CRT/provider provenance. Supported shell and path/case semantics need real target-platform checks.

## Rendering diagnostics

Leadership portrait badges must paint after animation children in both ordinary
and full redraws. Opaque logical-pixel drawing alone does not prevent the next
creature-picture background repaint from erasing an overlay. Verify a stable
portrait after dismissing its tooltip, rather than only the full-redraw frame
behind the popup. Keep `LeadershipEfficiencyBadgeTest` and rendered checks for
crisp miniature badges, a battle badge smaller than and below its creature-count
counter, and inspection details available with battlefield badges disabled.

Pixel equivalence, CPU draw return, image availability, GPU present and visible acceptance are different observations. Keep strict masks and alpha validation; repair decoder semantics rather than assets/log suppression. First-phase deferral is finite and shares sprite effective elapsed time with movement; per-hex residual and no-render advancement must remain intact.

Use existing bounded diagnostic gates and counters. A cap or invalid capture makes scope incomplete, never an inferred engine failure or successful presentation.
