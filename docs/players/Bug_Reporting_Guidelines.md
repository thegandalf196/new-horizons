# Reporting New Horizons bugs

Report crashes, hangs, incorrect mechanics, graphical glitches and substantial
performance problems in the [New Horizons issue tracker](https://github.com/thegandalf196/new-horizons/issues).
A GitHub account is required to submit an issue.

## In-game report

Use the beetle button on the Adventure Map or **Report a bug** in settings.
Describe what happened, how to reproduce it, what you expected and what occurred.
Include the game version, map and relevant hero or creature names.

The optional **Include a sanitized log** checkbox opens an editable preview.
Automatic sanitization can miss private information: read the preview and remove
anything you do not want to publish. Choose **Use log**, then **Add log to issue
description**. Only that reviewed text enters the report. Unchecking log inclusion
removes it from the draft.

**Continue** opens a GitHub issue draft; it does not submit the issue. Short
reports, including the reviewed log, are filled in automatically. If the complete
report exceeds the browser-link limit, choose **Copy full report**, then
**Continue**, and paste it into GitHub's issue description. The game does not
silently shorten the report. Review the public draft before submitting it.

An unexpected-exit report uses the same review and consent steps. An unexpected
exit alone does not establish the cause of a crash.

## Detailed log

The game leaves its most detailed log lines out, because writing them slows the
computer players' turns. If you are asked to reproduce a bug with a detailed
log, close the game, add this to `settings.json` in the configuration folder,
and play until the bug happens:

```json
"logging" : { "loggers" : [
	{ "domain" : "global", "level" : "trace" },
	{ "domain" : "ai", "level" : "trace" }
] }
```

The `global` line brings back the record of every command the game carries out,
the `ai` line every step the computer players take. Remove the block afterwards.

## Useful evidence

A small map or save with precise reproduction steps is especially helpful.
For example, identify the map, player, hero, enemy stack and action immediately
before the problem. Mention whether it also happens after loading the save.
For a performance report, identify the battle or turn and approximately how long
it took. Screenshots can help explain visual problems.

Preserve the original client log before another run replaces it; its location is
printed during startup. Attach saves, screenshots or additional files yourself
on GitHub after checking them for private information. Do not upload your
original game archives, credentials or unrelated personal files.
