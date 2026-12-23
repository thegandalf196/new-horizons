# Desktop launcher and updates

The portable Windows and desktop Linux packages open a New Horizons launcher
with the installed version, **Play**, **Check for updates** and **Original
game files**. When an update is available, **Install update** prepares it in
the launcher. The player can start the new version as soon as installation
finishes. The **Discord** link opens the project's fixed invitation address in
the default browser.

The launchers check the public GitHub latest-release endpoint for
`thegandalf196/new-horizons`. Stable product versions and uploaded player
archives for the current platform determine update eligibility. Update
preparation verifies the archive size and SHA-256 against current GitHub
metadata, then verifies every installed file against the package manifest.
The selected version changes only after the checked client passes its version
probe. Failed downloads, verification or probes leave the installed version
available. Original game files, settings and saves use the existing profile.

The first updater-capable release is installed by extracting its complete
package. Windows uses the root `new-horizons.exe`. Linux uses
`new-horizons-setup` and the GTK 4 desktop libraries from Ubuntu. Direct CLI
arguments keep their setup and automation behavior.

After **Play**, the launcher shows startup status while the game checks or
prepares the NHART cache. The game process owns the artwork work and uses the
same checked cache during play. See the [artwork cache contract](NHART_DELIVERY.md#installed-artwork-preparation).

The launcher's update requests use HTTPS and send no player profile, save,
account token or workstation path. GitHub receives normal connection data such
as the source IP address. Set `general.updateChecks` to `false` in the existing
profile settings to disable the automatic check. **Check for updates** remains
available in the launcher. The standalone engine retains its older browser
notification for direct starts.

## Launcher hand-over

The launcher that the player starts may be older than the updates it installed.
Before it opens a window it looks at the selected update of both tracks and
hands over to the launcher inside the newest one:

- Only a strictly newer version takes over. Versions follow the release order:
  0.94.3 is above 0.94.0 Beta 26, and 0.95.0 Beta 1 is above 0.94.3.
- The update must be the verified selection of its track in this installation's
  own store, without links, and its launcher must pass a self-test.
- A candidate that fails any check is passed over for the next newest. If none
  is left, the running launcher stays. `launcher.log` names each decision.

The new launcher still manages the original installation: it opens on the track
last played and shows each track's own installed version. It also applies the
rule again to its own version, because an older original only knows its own
track. Each step is strictly newer, so the chain ends.

On Windows the receiving launcher checks independently that it is a selected
update of the installation it was given. Launchers up to 0.94.3 and 0.94.0
Beta 26 accept only their own track there, so a hand-over to the other track
uses a separate self-test (`OtherTrackSelfTest`) that they do not know and
therefore fail. An original launcher up to those versions hands over within its
own track only; it follows the new rule once that track has a newer update with
this behaviour.

## Launcher artwork

The launcher window opens with release artwork. When an update is installed, the
open window changes to that release's artwork together with the version line, as
long as it is newer than the launcher itself. This is done by the running
launcher, so an update installed from 0.95.0, 0.95.0 Beta 1 or an older launcher
still shows its artwork only when the launcher is opened again. Each package carries
`launcher-banner.jpg` from `tools/launcher-art/`, the release banner without its
title. It may carry a short release tagline below the launcher's title, kept
clear of the title and status text. The launcher draws the title and status over
its dark left side. The window works without it and shows a dark backdrop. Its
text uses the packaged Noto Serif from `Mods/vcmi/Content/Data/`, loaded for the
launcher process only. The fonts' SIL Open Font License text is `Noto-OFL.txt` there.

When a Linux update check offers a newer release, the launcher can also show
that release's artwork. It reads the release asset
`new-horizons-<version>-launcher-banner.png`. The asset must be uploaded and at
most 4 MiB. Its URL must be the release's own download URL. Its GitHub SHA-256
digest is required, with the same trust as the package. The launcher checks the
size and digest after download. It accepts only an 8-bit RGB or RGBA PNG of
640 to 4096 by 320 to 2048 pixels, two times wider than high within 25%. The
image is cached per version and digest in `~/.cache/new-horizons/launcher-banners/`,
or `$XDG_CACHE_HOME/new-horizons/launcher-banners/`, and checked again on every
use. Art of an installed version is removed. The download runs in the
background. A failure leaves the package's artwork. The Windows launcher does
not download artwork; it shows its package's and, after an installation, the
update's.

### Publishing a release's artwork

Each release with a banner also does the following:

1. Before tagging, replace `tools/launcher-art/launcher-banner.jpg` with the
   release banner without its title. It is a 1280x640 baseline JPEG under
   256 KiB, with the left third dark and free of detail apart from an optional
   tagline. A picture with a tagline must be replaced for the next release, or
   its launcher keeps the old tagline.
2. Upload `new-horizons-<version>-launcher-banner.png` to the release, next to
   the normal banner. It is the same artwork as a 1280x640 PNG.
   Linux players on an older version see it as soon as their launcher finds
   the update.

## Publishing a release's debug symbols

A crash report names where the game failed as a module and an offset. Only the
debug symbols written when that Windows build was linked turn the offset into a
function, so each release keeps them as an asset of its own,
`New-Horizons-Windows-x64-<revision>-symbols.zip`. It is for developers. It is
not part of the player archive, and no launcher downloads or installs it.

1. Download the artifact `New-Horizons-Windows-x64-symbols-<commit>` of the
   Windows package run that built the release's player archive. The run summary
   says whether the symbols were retained; a release whose run did not retain
   them is built again before it is published.
2. Pack it beside the other staged assets:

   ```sh
   "$NH_PYTHON" -B tools/ci/package_windows_symbols.py --symbols-dir <artifact> \
     --player-archive <staging>/New-Horizons-Windows-x64-<revision>.zip --output-dir <staging>
   ```

   The tool refuses an artifact that is incomplete or changed, one whose
   modules differ from those inside the player archive, and any symbol file
   that names a home or profile folder other than the hosted build account's.
   It prints the asset's line for `SHA256SUMS.txt`.
3. Add that line to `SHA256SUMS.txt` and upload the asset with the others.
   Leave it out of `update-manifest.json`, which lists only the two player
   archives.

Symbol files contain the build machine's source and dependency paths. On the
hosted runner these are the workspace and the runner's service account, which
name no person. A build made on a personal machine is never published this way.

The launchers take as the update only the one asset named exactly
`New-Horizons-Windows-x64-<12 hex digits>.zip` or
`New-Horizons-Linux-x64-<12 hex digits>.tar.gz`; a release with two such assets
is refused. The symbols asset and the source archives do not match, which
`tools/tests/test_release_symbols_asset.py` checks against both launchers.

## Launcher log

Each launcher window writes one plain-text session log, `launcher.log`, and
keeps the previous session as `launcher.previous.log`. A session stops logging
at 1 MiB. Windows writes it to
`%LOCALAPPDATA%\HeroesIII-NewHorizons\logs\`, beside the stable game logs, for
both tracks. Linux writes it to `~/.local/state/new-horizons/`, or
`$XDG_STATE_HOME/new-horizons/`, because the game profile is created by setup.
A failed update check or start names the log in the launcher status line.

Lines carry the local time in milliseconds, the seconds since that process
opened the log and the writing role: `launcher`, `check` or `install`. The log
records launcher version, OS and runtime versions, launcher hand-over
self-tests, each update-check phase, and each GitHub request. Request lines
contain host, path, status, length, duration, whether a proxy carries the
request, and network or TLS errors. The log also records deadlines and the
phase they stopped, exception types with their causes, child exit codes, and
the game exit code. The home or profile folder appears as `~` or
`%USERPROFILE%`. URL queries, tokens, proxy addresses and the environment are
never written.

The update check has a 45-second deadline. Each GitHub request has its own
20-second bound. **Play** remains available during a check; selecting it stops
the check and starts the game.
