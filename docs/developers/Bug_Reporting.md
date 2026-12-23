# Bug reporting implementation

This guide describes the development implementation. It does not establish
availability in New Horizons 0.87.1 or the currently validated playable build.
Packaging, rendered acceptance and platform verification are separate gates.

## Manual and retained-session reports

The Adventure Map and Settings callbacks open the same SDL `BugReportWindow`.
The manual form runs in the existing client and does not submit gameplay commands.
The additional Adventure Map row is size-gated; Settings provides access at the
minimum supported viewport. Both the form and diagnostic editor are 620×556.
**Details** in the form opens a notice with the game context the report adds
and the local files worth attaching; it is disabled when there is neither.

The launcher can start a separate client process with
`--nointro --report-bug SESSION_DIRECTORY` after an eligible unexpected exit.
`--report-bug pending` selects the newest eligible retained session for a fallback
review. The report-only entry path runs before ordinary game initialization:
`BugReportBootstrap::runReporter` initializes filesystem/settings and native SDL
interface resources, without constructing `GameInstance`, starting simulation,
or initializing gameplay networking. It opens the same form as manual reporting.
It still needs a working renderer and the matching installed interface resources.

Linux launcher supervision recognizes a bounded set of signal-derived statuses.
For a cancellation it forwards to its own game process, the Linux launcher
records that cancellation against the assigned session. This also covers an
interrupted startup where the supervisor cannot finish recording the exit.
The pending-session fallback excludes that cancellation while retaining its logs.
An independently recorded fault or a reaped unexpected exit takes precedence.
Debugger launches do not trigger immediate exit classification.
Windows `Test-ReportableGameExit` recognizes selected exception statuses and CRT
abort/terminate code 3. A reaped Windows child with `STATUS_CONTROL_C_EXIT` can
be classified as a cancellation. Code 3 offers a report about an unclean exit
with an unconfirmed cause. Other unexpected endings can remain available
through retained-session fallback on a later launcher start.
The reporter is not recursively supervised as another crashing game session.

## Capture, identity and retention

`CrashReportSession` creates a private `crash-reports/run-TOKEN` directory under
the configured client log root. The launcher assigns an exact session path to
its child through `NH_CRASH_SESSION_DIR`; immediate reporting uses that same path
rather than guessing which run ended. Direct client launches can allocate their
own session. Capture failure leaves ordinary logging and client startup available.

`CrashReportLogTarget` retains `client.log` and `client.previous.log`, each capped
at 1 MiB, independently of the ordinary client log. It flushes retained records
and rotates the two segments. Individual oversized records are truncated.
Retention keeps the newest five sessions, counting the current capture; starting
a new capture prunes older inactive sessions to make room. Creation timestamps
and a deterministic path tie-break select the newest eligible report.

Store, active-session and review locks protect retention and review. A second
active capture or a report currently under review prevents conflicting capture
cleanup. Active or already reviewed-in-another-process sessions are not eligible
for fallback selection. This is bounded diagnostic retention, not save recovery;
nothing here tries to recover gameplay state after a fault.

`report.json` captures engine version, source identity, OS and product version.
The product version is recorded when its runtime configuration becomes readable.
An older retained session keeps its captured product/build identity even when a
newer reporter opens it. Missing previous-version metadata is labeled unknown;
the reporter's current product version is shown separately and must not silently
replace the version of the affected session.

## Review and publication

Diagnostic inclusion starts unchecked. Checking **Include a sanitized log**
immediately opens the editable review. The user inspects or edits the excerpt,
chooses **Use log**, then **Add log to issue description**. Reviewing alone does
not add it. **Review log** reopens the editor; accepting an edited excerpt requires
adding it again. Unchecking inclusion removes the reviewed log and any remembered
clipboard body. With inclusion checked, **Continue** requires a nonempty added
log. The editor can be canceled independently.

The initial excerpt is chosen from the whole session: both captured segments, or
the final 4 MiB of the ordinary log for a manual report. `selectLog`
(`client/bugreport/BugReportLogSelection.cpp`) fills a 48 KiB budget in this
order: the last 150 records as written; every ERROR and WARN of the session (a
message that repeats is kept three times); INFO, start-up first; then older
DEBUG and TRACE whose message does not repeat through the session. The first
line states how many lines the session had, how many were kept and how many of
each level were left out, and every gap carries its own count by level. GitHub
refuses an issue body over 65,536 characters; 48 KiB leaves room for the five
fields, the context section and the wrapping.

Sanitization (`client/bugreport/BugReportSanitizer.cpp`) redacts the private
fragment and keeps the rest of the record:

| Found | Becomes |
| --- | --- |
| Home or profile directory at the start of a path (this machine's, or any per-user folder of Linux, macOS or Windows) | `~` or `%USERPROFILE%`, the rest of the path kept |
| Any other absolute path | `<path>` followed by the part from the first game folder (`Mods`, `config`, `Data`, `Saves`...), or only the file name |
| Network share | `<network-path>` |
| URL, e-mail address, IPv4 or IPv6 address | `<url>`, `<email>`, `<ip>` |
| UUID, or 32 and more hexadecimal digits | `<id>` |
| A quoted value after `name=`, and the name after `Client N player:` | `<name>` |
| Host name or `host:port` in a record about a connection | `<host>` |
| This machine's account name, computer name and configured player name, as whole words | `<user>` |

A path outside quotes runs to the end of the line or to the next path, because
account and folder names may contain spaces. Relative resource paths
(`Sprites/x.def`, `./config/x.json`) and type names (`struct PlayerEndsTurn`)
are not private and stay.

A whole record, with its continuation lines, is still removed when it carries a
credential or account key followed by a value (`token`, `password`, `secret`,
`authorization`, `cookie`, `api key`, `private key`, `username`, `login`,
`e-mail`, `hostname`), a bearer or GitHub token, an environment value
(`USERPROFILE=`, `PATH=`, `*_PROXY=`, or `=` on a line that mentions the
environment), a settings dump, proxy, global lobby or chat text, or when it is
longer than 4,096 bytes or too complex to judge. Consecutive removals are
written as one counted mark.

Player-entered names are handled by where they can appear. The configured
player name is replaced wherever it stands, and so is any quoted `name=` value.
Hero names and save names are kept: a save is named after its map and date by
the game, and a report about a hero or a failed load cannot be read without
them. A player who renamed a hero or typed a private save name sees it in the
review and can remove it there.

Filtering cannot guarantee that arbitrary log text is safe to publish. The
editable review is therefore part of the contract, not a substitute for review
by the person sharing the report.

The added log appears in a collapsible **Reviewed diagnostic log** section of the
issue body. Its code-block delimiter is longer than every backtick sequence in
the log. **Continue** opens a draft for `thegandalf196/new-horizons`; the game does
not submit an issue or upload an attachment. The user reviews and submits on
GitHub. There is no local-save step in this form.

## Game context, title and attachments

The game writes a few INFO records for a later report (`client/bugreport/BugReportTrail.h`):
`Report context: Key: value` for the map (or random-map template) and its size,
players, the rules in force (Leadership mode, Town Development, March, Caravans,
neutral army size, recruitment growth) under the names the NH Options tab
shows, read from the same text IDs, screen size and date, and
`Report action: phrase` for a game opening or loading, quickload and quicksave, turn
start and end, and battle start and end. They are ordinary log records, so a
retained session carries them through a crash without any other state.

`readSessionFacts` (`client/bugreport/BugReportContext.cpp`) reads them back,
with the renderer and the crash record, and sanitizes every value. The report
gains a **Game context** section with the latest value of each key, whether a
battle was open, the crash stack and the last eight actions. For a retained
session the title is proposed from the same facts, for example
`Crash: access violation in new-horizons.exe+0x1a2b3c after quickload`, or
`Unexpected session exit after turn start` when no crash was recorded.

`findAttachments` looks for a crash dump (`*_crashinfo.dmp` in the logs folder,
written after the session started) and the save the session last loaded. The
form only shows their paths, in **Details**, with how to attach them: GitHub
accepts a dragged `.dmp`, and a save inside a ZIP. A path under the home
directory is written from `~` or `%USERPROFILE%`. Nothing is read or uploaded.
The report body mentions only the dump's file name.

## Crash location and symbols

The crash handlers in `lib/CConsoleHandler.cpp` (release builds) write, before
the process ends:

```text
Crash: EXCEPTION_ACCESS_VIOLATION (0xC0000005)
Attempt to read from 0x0000000000000000
Crash location: new-horizons.exe+0x1a2b3c
Crash stack: new-horizons.exe+0x1a2b3c VCMI_lib.dll+0x55e21 KERNEL32.DLL+0x17374
```

Each frame is the module's file name and the offset from its load address
(`lib/CrashLocation.h`), so it is the same on every machine and needs no symbols
at run time. On Windows the stack is walked from the exception's register
context with the system unwinder (x64). On Linux a handler for SIGSEGV, SIGBUS,
SIGILL, SIGFPE and SIGABRT writes the same records from `backtrace`, then lets
the signal end the process as before; if writing cannot finish within three
seconds the process ends with the original signal anyway. Frames after the
first are return addresses: the call is the instruction before them.

The Windows package workflow keeps the linker's PDBs for the shipped modules as
the artifact `New-Horizons-Windows-x64-symbols-COMMIT`, with `SYMBOLS.json`
naming each module's SHA-256 and symbol identity. It is separate from the
player package and kept for 90 days, the longest GitHub allows for an artifact.
Each release also carries them for as long as it exists, as the asset
`New-Horizons-Windows-x64-REVISION-symbols.zip`; see
[Publishing a release's debug symbols](../NH_RELEASE_UPDATES.md#publishing-a-releases-debug-symbols).
To resolve a frame, take that asset from the release whose revision the
report's `Source:` line names (or the artifact of that commit) and run, with
the PDB beside the module from that release:

```sh
llvm-symbolizer --relative-address --obj=new-horizons.exe 0x1a2b3c
```

The game is `runtime/new-horizons.exe`; the small `new-horizons.exe` above it only
starts the launcher. Both were linked with a `new-horizons.pdb`, so the starter's
is stored as `bootstrap-new-horizons.pdb`. Rename a stored file to its `linkedAs`
name in `SYMBOLS.json` before use.

WinDbg does the same with `ln new-horizons+0x1a2b3c` after loading the module
or the dump with the PDB on its symbol path. For a Linux frame, use the binary
of that build: `addr2line -Cfie libvcmi.so 0x55e21`.

When the encoded URL is at most 7,000 bytes, the complete body, including any
added log, is prefilled through the browser URL. Longer reports require **Copy
full report**, a successful clipboard write, then **Continue**. This opens a
title-only draft where the user pastes the complete copied body. The handoff
requires the remembered copied body to equal the current body; editing the report
after copying requires another copy. A failed copy or stale body cannot enable
the title-only handoff. The browser handoff does not silently truncate content.

Title and description are required. Limits are 120 bytes for the title, 1,200
bytes per description field, 64 KiB for the reviewed log, and 64 KiB for the
complete wrapped issue body (GitHub's own limit is 65,536 characters). The complete-body bound applies to both handoff
routes. User-edited log text still requires the user's privacy review.

Canceling the report closes the form. For a retained report, dismissal marks the
session dismissed so fallback does not repeatedly offer it; it does not claim
that an issue was submitted. Clean game teardown removes its capture directory
after closing log targets. An unclean exit leaves evidence pending. If the
reporter cannot initialize, retained evidence remains available. Log-read,
clipboard-copy and browser-open failures are reported in the form without
discarding the report text. The launcher preserves the game exit status through
the reporter's exit.

## Contributor checks

Use the platform's documented CMake/Conan setup first. In an existing configured
development build, explicitly enable the client, unit tests and bug-report
regressions; preserve its other configuration and toolchain options:

```sh
cmake -S . -B build -DENABLE_CLIENT=ON -DENABLE_TEST=ON -DENABLE_NH_BUG_REPORT_REGRESSION=ON
cmake --build build --target vcmiclient nhCrashReportCaptureTest nhBugReportDraftTest nhBugReportDataTest --parallel 10
ctest --test-dir build --output-on-failure -R '^(nhCrashReportCaptureTest|nhBugReportDraftTest|nhBugReportDataTest)$'
```

CTest registration lives in `test/CMakeLists.txt`; the capture executable is
declared in `clientapp/CMakeLists.txt`. Do not rely on the test-directory option's
default to enable an earlier clientapp target; pass the option explicitly.
Run only one compilation invocation at a time across a shared workspace.

The CPU capture regression starts owned synthetic children that exit uncleanly,
then checks active/review locking, segment rotation, bounded retention, newest
selection and clean-session removal. Draft/data regressions check issue encoding,
validation, version distinction, inline log fencing, URL/complete-body bounds,
exact copied-body freshness, each sanitization rule, log selection and its
omission counts, session facts and titles, crash-location text, attachment
lookup and the retained local-export helper.
The local-export helper is not a form control. These tests do not launch the
actual graphical client into a crash, establish
correct SDL transitions, or prove Windows process/renderer behavior.

Before playable delivery, verify manual entry, editor input, opt-in reset,
normal/pressed/disabled/highlighted controls, minimum-resolution fit, short-body
browser handoff, complete clipboard readback and title-only handoff, stale-copy
refusal, browser failure, cancellation, retained-session selection and reporter
cleanup in the actual renderer. Use the isolated graphical workflow and audio requirements in
[AGENTS.md](../../AGENTS.md). Native Windows launcher classification and a matching
Windows package require their own verification; Linux CPU tests are insufficient.
See [Linux playable snapshots](../../tools/ci/LINUX_PLAYABLE_SNAPSHOT.md) for the
validation and promotion boundary. Build success alone does not promote a build.
