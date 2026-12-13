# Release regression lessons

The maintained safeguards are in [NH_REGRESSION_GUARDS.md](NH_REGRESSION_GUARDS.md), the [performance/restart contract](NH_PERFORMANCE_EXPERIMENT.md) and [Windows acceptance](NH_WINDOWS_ACCEPTANCE.md). Per-attempt compiler logs, candidate identities, process receipts and discarded fixtures belong in private storage, not an append-only public diary.

For a recurring defect, retain the confirmed cause, smallest reproducer, prior repair, protected invariant, focused test, target-platform verification and remaining scope. A failed fixture is not a production defect, but never waive gameplay, serialization, privacy or ownership invariants to make it pass.

Important retained lessons: direct owning headers for serializer graphs; cross-platform designated-initializer/type rules; legal action/perk fixtures; BonusList lifetime and snapshot identity; captured-policy/version admission before mutation/broadcast; complete dependency source/notice and PE closure; binary privacy beyond debug stripping; and separate rendered acceptance from source/container/compile evidence.

## Saved games must be loaded, not only round-tripped

Betas 19 to 21 refused every save written before format 1195 with "Stale or forged resolved Leadership metadata". The resolved Leadership tables hold one row per creature of the writer's library, and the loader required them to equal a table computed from the current library. Adding the Faerie therefore made every earlier save stale. No test caught it, because historical fixtures are built from the current library and so always contain the new creature.

- **Protected invariant:** a table derived from installed content is recomputed on load (`refreshResolvedCapabilityRules`), and only a stored row that disagrees with the current derivation is refused. A new creature needs no save migration. A change to an existing creature's Leadership requirement or upgrade line still refuses older saves and needs a deliberate migration.
- **Coverage:** `LeadershipEfficiencyRules.LoadRefreshRestoresTheRowsOfACreatureAddedAfterTheSaveWasWritten` and `CapturedRulePool.ResolvedCapabilityWrittenBeforeACreatureExistedLoadsWithItsRows`.
- **Release rule:** before each release, load one real save at the minimum supported format and one written by the previous beta in the release candidate, and play each for several days without errors. Synthetic fixtures do not replace this check.
