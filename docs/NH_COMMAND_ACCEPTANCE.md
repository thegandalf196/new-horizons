# Orders acceptance contract

Canonical behavior is in the [private game-design canon](https://github.com/thegandalf196/new-horizons-docs/blob/main/canon/game-design.md).
A hero has four stances and four Orders. Their numbers are data:
`config/newHorizonsCombat.json`, checked by
`config/schemas/newHorizonsCombatV5.json`.

| Stance (whole army) | Order (one stack, one round) |
| --- | --- |
| Hold the Line, Press the Attack, Spread Out, Volley | Second Wind, Focus Fire, Feint, Stand Ready |

Charge, Riposte, Brace, Vanguard, Protect and Flank are retired. Their numbers in
`HeroCommand` and their `heroCommands::key` names stay reserved, and no rules can
offer them.

## Required checks

- Human and BattleAI use authoritative target/action validation and the same
  shared Hero Action budget as spellcasting. No fixed default Order substitutes
  for legal comparative AI decisions.
- Bookless or mana-empty heroes retain legal Orders. Spells and Orders have
  separate controls; neither grants an extra action. Persistent army Command
  is retired; no finite Order payment or exhaustion pool is restored.
- Rejected/cancelled commands preserve state and allowances atomically. Verify
  ownership, controller, phase, action-spent and legacy-rule contexts.
- A stance has no target and an Order always has one. Both are validated by
  `battleGetHeroOrderTargetRejection`.
- A side has exactly one stance or none. It stays in force until another is chosen,
  also while an Order is given. Choosing the stance in force is refused.
- `BattleInfo::nextRound` drops the stance's record for the round and makes a new
  one. Hold the Line and Volley therefore count the hex where each stack stands when
  the round begins.
- The army enters battle in the stance stored on its hero, at no Hero Action. The
  server chooses it for computer heroes.
- A strength is `base + attack x A + defense x D` in attribute points, limited by the
  command's `cap`. Perks, Warcasting and doublings cannot exceed the cap; only
  Shield Master lifts the one of Hold the Line. A stance's price is a multiplier of
  its own, outside the shared damage bonus and the Resistance cap.
- Second Wind cannot be given to the same stack in two rounds running.
- Live, preview and AI values come from the same functions
  (`heroCommands::finalPercent`, `battleHeroCommandPercent`).
- Forecasts preserve live state and deterministic RNG. Validate copy-on-write
  branches, target status, expiry, initiative and downstream damage.
- Save/load keeps the stance, its record, the Orders and the opening stance.
- Show availability, disabled reasons, targeting, effect values/durations and
  meaningful causal logs. Cancellation, modal return and battle shutdown work.
- Numerical combat logs use the authoritative resolved calculation, with defined
  rounding and modifier order; never derive prevented damage from a tooltip.
  Emit gameplay outcomes for resolved actions, not hypothetical AI evaluations.
  Name the actor, action, actual effect and responsible mechanic across Orders,
  spells, perks and their interactions; example mechanics do not limit coverage.

## Source and evidence

Principal source surfaces are `lib/battle/`, `server/battles/`,
`AI/HorizonsBattleAI/`, `client/battle/` and `client/battle/BattleHeroActionWindow.cpp`.
Focused fixtures include `test/server/battles/NewHorizonsCommandTest.cpp`,
`HeroCommandTest.cpp`, `StancesAndOrdersTest.cpp` and
`test/battle/NewHorizonsOrderBadgeHelpTest.cpp`.
Choose additional Order-specific fixtures for the behavior actually changed.

Source/native checks do not establish rendered targeting, animation, readability
or ordinary control routing. Use the bounded isolated graphical route described
in [delivery](NH_DELIVERY_PIPELINE.md). Protect known
[regression invariants](NH_REGRESSION_GUARDS.md) and record unresolved interactions
in [integration gaps](NH_INTEGRATION_GAPS.md).
