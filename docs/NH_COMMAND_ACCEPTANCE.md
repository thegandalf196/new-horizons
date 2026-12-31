# Orders acceptance contract

Canonical behavior is in the [private game-design canon](https://github.com/thegandalf196/new-horizons-docs/blob/main/canon/game-design.md).
Orders are of two kinds: a hero has four stances and four Commands. The code and
the data call both kinds commands (`HeroCommand`) and the second kind `order`.
Their numbers are data:
`config/newHorizonsCombat.json`, checked by
`config/schemas/newHorizonsCombatV5.json`.

| Stance (whole army) | Command (one stack, one round) |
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
- A stance has no target and a Command always has one. Both are validated by
  `battleGetHeroOrderTargetRejection`.
- A side has exactly one stance or none. It stays in force until another is chosen,
  also while a Command is given. Choosing the stance in force is refused.
- `BattleInfo::nextRound` drops the stance's record for the round and makes a new
  one. Hold the Line and Volley therefore count the hex where each stack stands when
  the round begins.
- The army enters battle in the stance stored on its hero, at no Hero Action. The
  server chooses it for computer heroes.
- A strength is `base + attack x A + defense x D` in attribute points, limited by the
  command's `cap`. Points that a perk or an item adds (`heroCommands::addedPercent`:
  Shield Master, Spearhead, Combined Arms, `ORDER_DAMAGE`) lift the cap by the same
  amount. Warcasting, doublings and Countercharge stay within that lifted cap
  (`heroCommands::finalCap`), and the interface shows it. A stance's price is a multiplier of
  its own, outside the shared damage bonus and the Resistance cap.
- A stance chosen in the middle of a round leaves out the stacks that have already
  changed hexes in it, if it is one for stacks that keep their place.
- Perks and Divine Mandate riders that ask for a Command count for the four Commands
  only. A stance neither receives nor spends the bonuses of the first Command.
- A carried Feint or Stand Ready lasts for the whole next round with all its parts;
  a carried Focus Fire ends for each stack with its next activation.
- A stack that cannot act or may not retaliate does not strike first.
- Every damage of a hero's spell meets the stance of its target, also when it comes
  later or from an obstacle (`CI/check_damage_producers.py`).
- Second Wind cannot be given to the same stack in two rounds running.
- Live, preview and AI values come from the same functions
  (`heroCommands::finalPercent`, `battleHeroCommandPercent`).
- Forecasts preserve live state and deterministic RNG. Validate copy-on-write
  branches, target status, expiry, initiative and downstream damage.
- Save/load keeps the stance, its record, the Commands and the opening stance.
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
