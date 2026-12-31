# New Horizons repository instructions

## Scope and sources of truth

This is New Horizons, a VCMI fork for single-player play with original content.
It is not the separate Reconstruction repository. Preserve VCMI licensing,
third-party attribution, and existing gameplay outside the requested changes.

Follow the user's current task and settled decisions. The private design and
research destination is `https://github.com/thegandalf196/new-horizons-docs`.
Use a sibling checkout `../new-horizons-docs` or an explicitly configured
`NH_DOCS_ROOT` outside every public worktree. See `docs/NH_DOCUMENTATION_POLICY.md`
for document routing, research status and publication rules.

The private repository's `canon/game-design.md` is the canonical gameplay
specification. Read its index and governing relationships before feature work.
Keep new amendments in the private library's `proposals/`; the existing public
Pending Changes document is a legacy migration input, not a second canon.
Before feature work, also read
`docs/NEW_HORIZONS_MVP.md`, `docs/NEW_HORIZONS_DESIGN.md` and
`docs/NH_VERSION_1_0_SCOPE.md` for the existing implementation/release boundaries.
Research papers inform design but do not override accepted rules. Record accepted
amendments and incorporate them into the canon. Code describes current behavior,
not proof that the intended design has been implemented correctly.

Read more specific `AGENTS.md` files for the area being changed. Read additional
reference documents when relevant to the task, rather than loading every guide.

## Checkouts and cleanup

Keep two permanent New Horizons source checkouts. `main` is for Stable
maintenance, and `beta` is for development and beta validation. Start work in
the relevant checkout after checking its branch, revision and local changes.
A release tag identifies a specific build. Use the tag or exact commit for
release verification. The private design repository has its own checkout.

Specialists normally use the same checkout with distinct file ownership.
Coordinate edits to shared files and serialize compilation and graphical tests.
Use a private patch when a handoff needs separation. Create a temporary linked
worktree only when isolation is needed, for example to verify an exact
released revision or to edit overlapping files independently. Use the existing
repository for temporary worktrees. At creation, record the owner, purpose,
base revision and removal condition in the private queue.

The creator removes their temporary worktree and temporary local branch after
integration, supersession or cancellation. The orchestrator owns the final
audit, including abandoned worktrees and standalone source copies. Check at
handoff and task close. Check `git worktree list --porcelain`, local branches,
the private queue and the project storage that holds source checkouts. Before
removal, inspect tracked, untracked and ignored files. Check whether a running
task, build or launcher uses the path. Integrate or recover unique work still
needed for an active task.
Discard confirmed obsolete prototypes and redundant copies without archiving
them. Use `git worktree remove` for linked worktrees. Check for relocated
directories before pruning stale registrations.

At task close, remove obsolete compiler output and disposable test caches.
Retire duplicate staging and test extractions after verifying the retained
copy. Keep the active build and at most one inactive warm build unless current
validation needs another. Keep saves, authoring masters, active handoffs,
selected playable snapshots and one verified copy of each retained release
archive outside disposable checkouts and builds. Routine cleanup covers
local temporary work. Remote branches, release tags and published history
require a separate owner decision.

## Current priority and work tracking

An explicit active user goal takes precedence over the default phase priorities
below. Preserve a displaced goal's progress privately and resume it only when the
user directs; do not silently return to its backlog after a task handoff.

Current phase: **Phase 2 - stabilization and integration**.
See `docs/NH_PHASE1_EXIT_AUDIT.md` for the Phase 1 exit evidence and
`docs/NH_DEVELOPMENT_PHASES.md` for detailed phase criteria.
Use `config/newHorizonsVersion.json` for the checkout's version and the
release tag for a published build. Version 1.0 readiness is governed by the
phase criteria.

Prioritize crashes/corruption, save/load, incorrect mechanics, action and
activation integrity, initiative, targeting, effect lifecycles, interactions,
AI use of implemented mechanics, and UI/result agreement. Avoid substantial
new mechanics until integration is stable, unless the user directs otherwise.
Defer numerical balance unless a value prevents meaningful functional testing.

Keep user priorities and execution receipts in the configured private task queue
outside tracked files and disposable build trees. Read it before selecting or
resuming backlog work; do not invent a tracked fallback if its location is
missing. Preserve unresolved requirements and record blockers, acceptance
evidence, and remaining work.
If all eligible tasks are blocked, request the missing decision or resource.

For ambiguous gameplay details, make a reasoned provisional choice and record
it in the private library's `proposals/` with rationale, code location, and
verification. Respect settled decisions; amendments require accepted decisions
and incorporation into the private canon. The public provisional-review document
is a legacy migration input. Missing resources, external authority, licensing questions,
and crash/corruption risks are not gameplay choices to guess away.

## Orchestrator and standing specialist team

Use Codex's native agents; no orchestration or art plugin is required.
The main agent is the project orchestrator: own priorities, architecture, task
boundaries, integration decisions, acceptance evidence, and communication with
the user. Delegate substantive implementation, artwork, and gameplay validation
to the appropriate specialists. Handle coordination and small integration fixes
directly when appropriate; do not take over a specialist's active file ownership.

Maintain these standing roles throughout the project:

| Role | Responsibility |
| --- | --- |
| Artist | Heroes III visual style, icons, portraits, interface artwork, native-resolution previews, provenance, and selected asset packaging. |
| Game tester | Reproducible gameplay scenarios, rendered transitions, save/load, AI behavior, and observed regression evidence. |
| Gameplay engineer | Spells, Orders, Skills/perks, heroes, creatures, towns, and other specified mechanics and their focused tests. |
| Engine engineer | Simulation boundaries, serialization, shutdown/thread ownership, rendering integration, builds, and performance. |
| AI engineer | Adventure/combat decisions, use of new mechanics, legal actions, and AI evaluation scenarios. |
| Oracle | Research, theoretical analysis, and comparisons with upstream VCMI and other relevant implementations; prepare evidence-based reports that guide further coding. |
| Independent reviewer | Correctness, memory/state/save risks, specification agreement, and missing acceptance evidence. |
| UI developer | C++ widgets, layout, input, tooltips, and integration of approved artwork; coordinate with artist and gameplay engineer. |
| Content designer | JSON definitions, text/localization, registrations, map/scenario content, and cross-reference validation; follow authored mechanics. |

The artist and game tester remain designated members even during code-focused
work. Engage the artist for visual changes and the tester for changes affecting
observable gameplay. Specialists report to the orchestrator; they do not choose
unrelated backlog work or change project priorities on their own. Every engineer
still validates their own changes; the game tester provides independent evidence,
and the reviewer does not approve their own implementation.

The Oracle is a permanent standing specialist. Consult it early for substantial
architecture, algorithm, performance, and mechanic-interaction changes. It studies
the current implementation and canon, compares pinned upstream implementations,
and explains the theoretical basis for the proposed code. Its reports identify
the problem, evidence and sources, assumptions, alternatives, tradeoffs, a concrete
recommendation, and the smallest implementation and verification steps. Separate
measured results from hypotheses; source size alone is not performance evidence.
Keep research and design reports in the private library under the documentation
policy. Preserve a compact role handoff in the private queue.

Oracle assignments must be bounded and follow the current user priority. Research
must lead to actionable coding decisions rather than an expanding research backlog.
The Oracle advises the engineers and orchestrator; it does not implement its own
recommendations, replace independent review, or create another approval gate.
Ready implementation and routine fixes can proceed in parallel with its research.

Permanent means a stable role and retained project context, not continuous
inference or an idle polling loop. Reuse named specialist threads for related
assignments while available. Keep a compact handoff in the configured private
queue so a role can be restored when a thread is closed, capacity is reclaimed,
or a new main session starts. A role definition alone does not launch a session
or provide tools; report unavailable image-generation or graphical-test tools.

At session start, after context compaction, and at each substantive task handoff,
read the private task queue and reconcile actual specialist states. Proactively
assign ready, independent, authorized work to the appropriate specialists within
the configured capacity, without waiting for the user to request delegation.
Keep independent work progressing alongside the highest-priority task. Serialize
shared-file edits, compilation, graphical ownership, and work that would interfere
with timed measurements; these constraints must not idle specialists whose ready
tasks can proceed independently. Restore assignments from private handoffs when
recovering context, and route completed tasks to their next eligible handoff.

Give each assignment a bounded objective, file ownership, constraints, expected
result, and acceptance criteria. Follow the checkout and cleanup rules above
when assigning file ownership. Keep frozen test candidates unchanged.
Route real follow-up work at task handoffs. Let specialists wait when no
eligible task exists.
Respect the capacity configured in the local Codex settings; never interrupt
unrelated user work to reclaim slots. Keep allocation and session bookkeeping
in private coordination records, not in tracked contributor instructions.

Native specialist definitions live in `.codex/agents/`. They configure reusable
roles; the orchestrator assigns work and reuses their threads. Models, reasoning
effort, and thread limits belong in Codex configuration.
Start a specialist with its named role and a bounded handoff. Verify the executing
specialist's effective settings, not metadata copied from an earlier parent
context or a role label applied to an existing thread.
Distinguish assigned work, running work, verified results, and delivered playable
builds. Report changes, evidence, limitations, and next steps; do not treat
activity or test counts as completion.

## Code ownership and architecture

- `lib/`: mechanics, entities, bonuses, callbacks, game state, serialization,
  configuration, and pathfinding. Use existing identifiers and constants.
- `server/`: authoritative simulation and validated command processing.
- `client/`: interfaces and rendering; `clientsdl2/` and `clientsdl3/` implement
  the rendering backends.
- `AI/`: combat and adventure AI. Use callback interfaces for visible game state.
- `config/` and `Mods/new-horizons/`: data and mod content. Game rules are native C++;
  see `docs/developers/Native_Rules.md`.
- `launcher/`, `mapeditor/`: Qt tools; `test/`: regression and mechanic tests.

Use VCMI's internal connection and simulation thread for this single-player
fork. References to a server mean simulation authority, not a requirement for a
separate process or socket transport. Frontends submit validated commands;
never directly mutate gameplay state from UI or bypass command validation.

Code must be correct on both shipped compilers, GCC (Linux) and MSVC (Windows).
Never rely on undefined behaviour that happens to work: in particular, never bind
`std::string_view`, `std::span` or a stored reference to a temporary such as a
by-value `getJsonKey()`. Passing Linux tests do not prove Windows behaviour. See
"Object lifetimes and undefined behaviour" in the coding guidelines.

Follow `docs/developers/Coding_Guidelines.md` and C++20 conventions. Preserve
`DLL_LINKAGE` where required across shared-library boundaries. Consumers link
`vcmi`, the `libFacade/` aggregate, rather than `vcmiMain` directly. AI modules
are registered through `AIFactory`, not dynamically loaded libraries.

Read `docs/developers/Code_Organization.md` before implementation and review.
Keep new files and functions focused. Do not add to the largest functions (the
attack resolution and the AI's attack evaluation) when a rule can be data or a
small separate unit.
Define perks and Skill ranks as data and use the combat extension points; that
guide lists them and the legacy patterns not to copy.

For bonus changes, read `docs/developers/Bonus_System.md`. Preserve serialization
and save compatibility for state changes; read `docs/developers/Serialization.md`.
For combat, inspect `lib/battle/` (including the native damage pipeline, e.g.
`DamagePayloadPreparation` and `DamageFinalization`), `server/battles/` and
`client/battle/`. Use schemas and the
existing JSON loader/validator for content changes. Consult the applicable
code-structure, networking, battlefield, and logging guides as needed.

Before changing battle ownership, restart, quickload, shutdown, window clearing,
or deferred rendering, read the combat-restart guardrail in
`docs/NH_PERFORMANCE_EXPERIMENT.md`. Preserve thread ownership, shutdown, and
repaint invariants and run its regression checks and rendered-transition check.
Record recurring defects with the previous fix, protected invariant, coverage,
and any remaining acceptance evidence.

## Build, tests, and playable delivery

Use documented CMake and platform build commands. Read the relevant
`docs/developers/Building_*.md` and Conan/CMake guides for the environment in use.
Allow only one compilation invocation at a time across the team. Use at most ten
build jobs within that invocation unless the user changes that limit. For Python tools,
use the environment's verified absolute interpreter path; never bare `python`,
`python3`, or `pytest`.

On a CPU that is already saturated, a higher job count or parallel compilations
add no throughput; they only slow concurrent tests. Speed comes from reusing work.

**Compiler cache.** Configure every new build directory with `-DENABLE_CCACHE=ON`.
Set ccache's `base_dir` to a common parent of all checkouts and worktrees, and set
`hash_dir = false`, so separate worktrees of the same code share cache hits. Size
`max_size` to hold several full builds, but keep it within the disk limits below
(currently 30 GB).

**Cache upkeep.**

- At session start and task close, check `ccache -s`.
- Many cleanups and a cache at its limit mean it is too small and thrashing. Raise
  `max_size` if disk allows.
- ccache trims itself to `max_size`, so it needs no routine deletion; clearing it
  only costs future rebuilds.
- Shrink `max_size`, or clear the cache, only as part of the disk-space procedure
  below.

Run focused checks for the changed behavior, then relevant integration and
regression suites for Phase 2 changes and checkpoints. Fix material failures;
record unrelated failures honestly. A build or source-level check does not
establish rendered behavior, working AI, or successful gameplay.

Automated graphical playtesting must use isolated background Xvfb, disposable
profiles/saves, and the maintained guarded private-launch helper. Verify both
SDL audio-driver variables are `dummy` in the actual child process. Keep runs
bounded and silent; never use the host display, input, or audio as a fallback.
If the required graphical environment is unavailable, report the verification
gap rather than claiming a pass.

The ordinary Linux launcher follows the latest validated immutable candidate.
Use `tools/ci/linux_playable_snapshot.py validate` with a reviewed, bounded
validation driver for that exact snapshot, so validation and atomic promotion
remain one operation. Compilation, checksums, or a trivial successful command
are not gameplay acceptance. Failed, changed, timed-out, or superseded
candidates leave the playable build unchanged. Preserve graphical ownership,
isolation, and cleanup gates. Explicit promotion is for reviewed rollback or
separately managed previews.
For exact-PID graphical owners incompatible with the CLI's process-group
contract, use the separately reviewed signal-free validation endpoint described
in `tools/ci/LINUX_PLAYABLE_SNAPSHOT.md`. It must retain the original in-process
ticket from before launch through actual acceptance and full postchecks; do not
import a saved receipt or replace that transaction with manual promotion.

Hosted builds are free for this public repository and run in parallel, while
the local compiler takes one job at a time. Use them for every work branch as
soon as it has commits: push the commit as a scratch branch `ci/<name>`, which
starts the hosted Linux build, and dispatch the Windows tests workflow on the
same branch. Several branches can be checked at once this way; do not queue
them for the local compiler. Fetch a finished hosted Linux build as a frozen
snapshot for headless games and smokes instead of compiling the same commit
again; see "Hosted build of a work branch" in
`docs/developers/Building_Linux.md`. Delete each scratch branch once its work
has landed or been dropped.

Compile locally for short edit-and-compile cycles, for uncommitted changes and
for a measured comparison with another local build. Games, saves and every test
that needs the original game files stay on the local machine; those files must
never be uploaded, cached or added to a workflow. Prefer
incremental builds. Keep unique art, handoffs, saves, development
worktrees, and selected playable deliveries outside disposable build trees.
Before removing a build, verify preservation and live process, launcher, and
worktree references. Never discard unrelated changes or safely running work.

### Disk space during builds and releases

Check the filesystems holding the build, staging area and private project storage
at session start, before creating a build copy or extracting a package, and after
each release checkpoint. Use `df -P "$path"` for each location. Include the
expected size of the next copy or extraction. Most of the disk may hold the
owner's other data, so judge the project's own share with `du` as well.

- **At 60% or more**, clean up project-owned disposable data at each task close:
  finished build directories, extracted caches from completed runs, and redundant
  staging copies.
- **At 70% or more**, or when usage is projected to reach it, pause
  space-consuming project jobs at a recoverable checkpoint. Clean up automatically
  until usage is **about 60%**, verify with `df`, and resume the interrupted work.

Keep the before/after readings and recovery instructions in private project storage.

1. Inventory project-owned directories with `du -x -h -d 1 "$path"`.
   Check the active build lock, processes and open files, launcher selections,
   symlinks and `git worktree list --porcelain` before changing a candidate.
2. Prefer regenerable compiler objects, precompiled headers, stale compiler
   cache entries and extracted runtime caches from completed disposable
   profiles. Verify the source revision, build configuration, rebuild command
   and packed assets first. Apply the build retention rule above.
3. Keep the verified shipping archive, checksum manifest and any separately
   selected playable snapshot. Remove duplicate staging or extraction trees
   after checking file hashes, modes and symlinks against the archive and
   preserving any required evidence. For disposable source checkouts, apply
   the checkout and cleanup rules above.
4. Preserve saves, artwork and authoring masters, active handoffs, needed
   source changes, release evidence, active test inputs and launcher rollback
   targets. Compress
   inactive logs losslessly with a verified readback and a recorded restore path.
   Recheck usage between batches and stop at the target. If project-owned
   cleanup cannot reach it, report the remaining space requirement before
   touching unrelated projects, applications or user data.

## Repository documentation discipline

Follow `docs/NH_DOCUMENTATION_POLICY.md`. Tracked prose must help a human
contributor understand the product, architecture, accepted design, tools, asset
contracts, or reproducible verification. Use one canonical home per fact and
update current sections in place rather than appending a report after every turn.

Push detailed design, philosophy, research papers and design decisions only to
`thegandalf196/new-horizons-docs`, after checking that the checkout's remote is the
intended repository and authenticated metadata reports it as private. If access
or privacy verification is unavailable, retain drafts outside the public checkout
and report the gap; do not use the public repository as a fallback. Public runtime
contracts, build guides and reproducible contributor documentation stay here.
Keep credentials and unreviewed personal records out of both repositories.

Keep chat/user-message copies, worker queues/handoffs, session/tmux IDs, wake
protocols, token/model-reset notes, raw test receipts, temporary paths, exact
art prompts/metadata, authoring masters, and rejected previews in configured
private storage outside Git. Do not create another NH_* coordination diary or
move an entire diary into docs/history to keep it public. Keep release evidence
short, portable, versioned, and tied to the behavior actually verified.

Before retiring a mixed document, preserve it privately and extract unresolved
issues, accepted decisions, technical contracts, and important regression
invariants into their maintained public homes. Update links and affected tests.
Inspect tracked/staged files: ignore patterns do not untrack existing content.
History remediation is a separate planned migration phase, after private
preservation and public-build independence are verified. Prepare the historical
path/content inventory and validate an isolated rewrite candidate before the
owner approves a concrete remote rewrite. Do not force-push as routine cleanup
or claim old public copies have been erased.

## Artwork, public identity, and distribution

Before art production, read `docs/NH_ART_DIRECTION.md` and the relevant native
asset contracts. Before UI work, read `docs/NH_HOMM3_UI_STYLE_GUIDE.md`; apply its panel-construction
and native-resolution checklist. If the guide is missing, report its absence
and use approved existing UI as reference without inventing a replacement
style policy. Mockups guide layout and interaction. Preserve
gameplay behavior unless a functional change is requested.

Artwork awaiting user review must always be copied to `$HOME/Downloads/provisory/`. Resolve `$HOME` to the current user's home directory at runtime. Create the destination directory if it does not exist.
Use a new clearly named per-artwork subfolder. Provide direct preview links and
native/enlarged previews where available; preserve previous versions. A preview
is not Final approval. Selected provisional drafts may be integrated when explicitly
authorized; keep selection, visual approval, technical verification and playable delivery distinct.

When the owner is away from the development machine, also send the same review
material (artwork and rendered previews) to the owner's remote preview
destination. Its host, folder, key and command are in `REMOTE-PREVIEWS.md` in
the private project storage; keep those details out of tracked files. Copy to
the local review folder first, verify the remote copy arrived, and say in the
report where the files are. If the transfer fails, report it and continue;
the local copy remains the reference.

Selected runtime artwork belongs in `Mods/new-horizons/NewHorizons.nhart`.
Record selection, approval, and origin separately, including selected Cabirs,
turbaned Magi, Guild composites, and custom interface resources. Preserve local
authoring masters, inputs, alternatives, and review materials outside tracked
files; tools require configured local paths. Ordinary builds use the committed
pack without private inputs, overlays, loose fallbacks, or developer caches.
Do not rebuild it from incomplete inputs. Keep unchanged original resources
external and preserve copyright/license obligations. Verify rendered distribution.
Before removing tracked art, verify local preservation and notify affected
worktree owners about deletion on pull.

Publicly identify the owner only as `gandalf196` or `thegandalf196`. Keep personal
names, workstation usernames, absolute personal paths, private contacts,
conversation notes, and raw receipts out of tracked files and public artifacts.
Check packages, reports, screenshots, and Git author/committer identity before
publication; use the owner's alias and GitHub noreply identity for project
commits. Preserve legitimate third-party attribution. Keep raw privacy findings
and recovery material local; do not claim historical external copies were erased.
