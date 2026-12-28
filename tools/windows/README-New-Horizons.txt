HEROES III: NEW HORIZONS - WINDOWS PREVIEW
=======================================

PLAY (no installer, administrator access or build tools)
------------------------------------------------------
1. Download the New Horizons Windows ZIP from this project's GitHub release
   or Actions artifact. Choose the Windows package, not GitHub's source ZIP.
   Extract ALL files into an ordinary local folder you can access. Do not run
   inside the ZIP or merge this package into an existing Heroes III/VCMI install.
2. Double-click new-horizons.exe to open the launcher. Choose Play to start or
   Check for updates to look for a newer release. Install update applies an
   available verified release in the launcher and updates the version shown.
3. On first Play, select your installed Heroes III Complete folder
   containing Data, Maps and Mp3, or its Data subfolder. Selecting Data uses its
   parent; Maps and Mp3 must still be present beside Data. Setup copies only
   those three folders into a private New Horizons profile, then starts the game.
4. Next time, use the same root new-horizons.exe. A completed import is checked
   and reused; the original installation need not remain at its previous path.

Version track chooses Stable or Beta. Beta installs newer GitHub prereleases
for trying experimental changes. It keeps its own settings, cache, logs and
imported game files below %LOCALAPPDATA%\NewHorizons-Beta\ and its own save
folder, so stable saves are never touched. On its first Play, Beta copies the stable imported game
files; use Original game files while Beta is selected to choose another folder.
The first time that folder is created, Beta also starts with a copy of your
stable saves (betas read older saves); the stable saves stay where they are.
Installing a beta never changes the stable version. Beta offers only betas
and release candidates (0.94.0-beta.3 shows as 0.94.0 Beta 3, 0.94.0-rc.1 as
0.94.0 Release Candidate 1): a stable release, even one promoted from a beta,
appears on the Stable track only, and a beta player waits for the next beta.
Launchers of 0.93.x and older cannot see suffixed versions; download
0.94.0-beta.1 once by hand to move to them.

A beta download (a GitHub prerelease) opens on the Beta track and checks for
newer betas. Its Stable track starts empty and offers the latest stable
release, even when that is older than the beta; installing it leaves the beta
unchanged. Setup.exe of a beta download chooses the beta's game files.

The launcher remembers the track you last pressed Play on and opens on it
next time, if that track is installed; merely selecting a track is not
remembered. The choice is kept in %LOCALAPPDATA%\NH\launcher-track.json;
delete that file to open on the download's own track again.

What's new shows the release notes of the installed version on the selected
track and of the update on offer, as plain text. It reuses the update check;
offline it shows the notes in CHANGELOG-New-Horizons.md beside the game.

To select or reselect assets, use Original game files in the launcher or open
Setup.exe beside new-horizons.exe. Setup opens the folder picker and returns
when preparation finishes. It accepts Data or the Complete parent folder as
above. Cancel leaves existing imported content and saves unchanged. Use
new-horizons.exe afterwards when you want to play. Setup.exe does not install
or uninstall the program, register it with Windows or create shortcuts.

The root contains new-horizons.exe, Setup.exe and the runtime folder. Keep them
together. DLLs, configuration, launcher scripts, licenses and build/source
notices are inside runtime. The root program opens the player launcher. Keep
the layout intact.
runtime/SHA256SUMS.txt lists paths relative to the extracted package root.

This is a Windows 10/11 preview. Match the package architecture in its release
notes. Compilation/package checks do NOT establish successful native Windows
play, audio, save/reload or every language/path combination. Consult the release
acceptance notes for what was actually tested. No Windows 7 support is promised.

You supply the original game assets. They are not included in this download and
setup does not download them, run the original executable, modify the original
installation, or import its root Mods, settings or saves. Use an intact,
unmodified Complete installation; archive checks cannot certify authenticity
or ownership. Heroes III HD Edition (the separate HD re-release) is unsupported.
GOG .exe/.bin installers must already be installed; this helper does not extract
installers. Do not select an installer or a compressed archive. Selecting Data
still requires Maps and Mp3 in its parent folder.
No Qt launcher, recommended mods, server/host/address setup or separate server
process is needed for the normal New Horizons single-player route.

AUTO-RESOLVED COMBAT AI
----------------------
Fast is the default for your Quick Combat and AI-versus-AI auto-resolved battles.
To change it, open the in-game settings, select Battle options, then choose
Fast (default) or Full under Quick combat AI. No settings-file editing
or Qt launcher is required.

Fast uses reduced search and can choose differently or change casualties.
Full uses the reference search and may take longer. This choice does not change
combat rules or the ordinary AI used in visible auto-fight or manual battles.

DISK SPACE, SAFETY AND PRIVATE FILES
----------------------------------
A first import needs free space for a full additional copy of Data, Maps and
Mp3, plus room for saves/cache. Reselection needs another full copy while the
existing content remains available. Large installations can require several
GiB. Copying and SHA-256 verification can take several minutes. Double-click
setup keeps a progress window visible until the verified copy is activated.
The folder picker can be cancelled; copying is allowed to finish safely.

Original assets, settings, cache and logs remain isolated below:
  %LOCALAPPDATA%\HeroesIII-NewHorizons\

Paste that line into File Explorer's address bar to find:
  content\Data, content\Maps, content\Mp3   private copies of your assets
  config\                                  New Horizons settings
  cache\                                   generated/extracted resources
  logs\                                    diagnostics, including launcher.log

Before the game window opens, the root launcher displays "Preparing game
artwork and starting New Horizons" while the engine checks NewHorizons.nhart.
On the first launch it prepares the artwork in a versioned cache directory.
This needs roughly the size of the shipped pack plus filesystem overhead.
Later launches verify and reuse the cache. Keep the shipped NHART package.
If preparation fails, check free space and cache permissions. Keep your
saves and original game files when repairing the artwork cache.

Saves are in your Documents folder, wherever Windows keeps it:
  Documents\My Games\nh\Saves        Stable
  Documents\My Games\nh\Saves-Beta   Beta

Before 0.97.0-beta.4 they were in %LOCALAPPDATA%\new-horizons\Saves, and for
Beta in %LOCALAPPDATA%\NewHorizons-Beta\new-horizons\Saves. The first start
copies them to the new folder once. The earlier files stay where they are, and
an older version still reads and writes only those. If Documents is missing or
not writable, the game keeps using the earlier folder and tries again at the
next start; logs\save-folder.log says why. The folder in use is recorded in
save-folder.json beside the earlier Saves folder. Do not delete that file.

Older %LOCALAPPDATA%\HeroesIII-NewHorizons\Saves files are not moved or
deleted.

SAVE COMPATIBILITY - 0.91.1 Early Access
Start a new game, including when upgrading from 0.89 or 0.89.1. The current and
minimum accepted save format is 1159. Earlier saves are rejected before payload
loading, not converted, rewritten or deleted. Keep your old save files and backups;
use the matching older version to continue those games. Copying an old save into
the new directory does not make it compatible.

The package's runtime\config\dirs.json supplies ALL five path overrides. Do not remove
it or point userDataPath at your original installation: the engine can write
random maps into its data root. No shared Documents\My Games\vcmi profile is
used by this configured package. No symlinks/junctions or related privileges
are required; the helper rejects linked source/profile paths for safety.

Imports use a separate .import-... staging folder. All files must copy and
verify before a completion record is written and the new content is activated.
Cancel, invalid selection or copy failure does not replace live content or
Saves. Subsequent launches check required archives, the completion record and
all recorded file sizes, not merely whether a directory exists. They do not
rehash the full installation every time or certify archives are uncorrupted.
If game startup reports archive corruption, reimport from a known-good source.

Reselection retains the old content as content.previous-... in the profile.
Saves/config are not moved or reset. After successful play you may manually
remove obsolete content.previous-... copies to reclaim space. Do not delete
Saves. A crash/power loss can leave staging/previous folders; while the game is
closed, preserve your previous content and restore it to content if activation
was interrupted. Never merge a partial staging folder into active content.

The helper holds a profile lock during import and play. Do not start a second
session or bypass the root launcher while another helper/game is running. Separate
extractions of this release intentionally share this NH profile, not upstream
VCMI's profile. Moving the extracted program folder does not move your saves.

RESELECT ASSETS / SETUP WITHOUT PLAY
----------------------------------
Close the game and double-click Setup.exe to select assets without play.

For command-line setup, open Windows PowerShell in the extracted package folder
(File Explorer: type powershell in its address bar). Run:
  powershell.exe -NoProfile -STA -ExecutionPolicy Bypass -File ".\runtime\Start-New-Horizons.ps1" -SelectAssets

For setup only, add -SetupOnly to that command. For a non-dialog import the
script also accepts -AssetsPath with one literal folder argument; it never
executes that selected path as a shell command. The normal root EXE needs no command
typing. It forwards game arguments as data, including paths containing spaces; --help and --version skip asset setup.

ERRORS / RESTRICTIONS
--------------------
- Cancel: no game starts and the previous content/saves remain. Run again later.
- Wrong folder/missing Complete archives: select Data or the Complete parent
  folder containing Data, Maps and Mp3.
  Data must contain nonempty H3bitmap.lod, H3sprite.lod, H3ab_bmp.lod and
  H3ab_spr.lod. Maps must contain .h3m maps and Mp3 must contain .mp3 music.
  These preliminary checks are not a complete engine/content validation.
- Copy/access/disk error: read the error in the console, free disk space, close
  other sessions and check ordinary user access to your source/profile. Retry.
  Do not solve this by running as administrator. An incomplete staging copy
  that could not be cleaned is identified in the error; it is not active.
- Missing EXE/DLL/config: extract the entire matching package again. Do not
  download individual DLLs from unrelated sites. Report a still-missing runtime
  dependency to the release publisher; users should not install build tools.
- Windows PowerShell 5.1 and its Windows Forms folder picker are required for
  the helper. The CMD uses a process-only ExecutionPolicy setting; it does not
  change machine/user policy. Enterprise policy, antivirus or application
  control may still block it. Do not disable security controls; use the manual
  route below when permitted, or consult the device administrator. Unsigned
  preview downloads may show Windows reputation/security prompts.
- Use ordinary local paths shorter than 260 characters, including filenames
  and the temporary staging-folder suffix. Spaces and non-ASCII characters
  are passed as paths, not evaluated commands; their actual Windows execution
  coverage is listed separately in acceptance notes. Very long paths, network
  profiles and redirected/junction paths are not a supported helper contract.

MANUAL FALLBACK (NO POWERSHELL)
------------------------------
This uses File Explorer and the same shipped runtime\config\dirs.json. No script,
symlink, elevation, development environment or optional mod setup is needed.

1. Close every New Horizons session. Extract the whole Windows package. Keep
   its runtime\config\dirs.json unchanged beside the inner engine's
   directory. Confirm it specifies the five private paths described above.
2. In File Explorer, open %LOCALAPPDATA% and create HeroesIII-NewHorizons if it
   does not exist. Inside it create a NEW empty folder named content.new.
   If that name already exists from an interrupted copy, do not reuse/merge it:
   preserve or remove the incomplete copy and start with a new empty folder.
3. COPY (do not move) Data, Maps and Mp3 from your legitimate Complete folder
   into content.new. The resulting directories must be exactly:
     %LOCALAPPDATA%\HeroesIII-NewHorizons\content.new\Data
     %LOCALAPPDATA%\HeroesIII-NewHorizons\content.new\Maps
     %LOCALAPPDATA%\HeroesIII-NewHorizons\content.new\Mp3
   Do not copy the original executable, root Mods, config or Saves directories.
4. Wait for all three copies to finish without errors. Check the four required
   Data archives listed above, maps and music. Compare source/copy folder file
   counts and sizes using Explorer Properties. Never activate a failed copy.
5. With the game closed, rename any existing content folder to an unused
   content.previous-... name (keep it as backup), then rename content.new to
   content. If that rename fails, restore the previous content name. Leave
   config, cache, logs and especially Saves alone.
6. For this manual route only, double-click runtime\new-horizons.exe in the
   EXTRACTED NEW HORIZONS PACKAGE, not the original game EXE. The client sets its own working directory to that folder.
   It finds the private assets via config\dirs.json and creates private writable
   directories as needed. Use that direct EXE for subsequent manual-route play.

Explicitly retained frozen historical previews may still contain VCMI_client.exe.
Their BUILD-IDENTITY.json must declare that original filename and a matching
legacy_client_source_commit/source_commit. Use the included helper; do not rename
old executables or mix them with new client/library files.

The manual route does not create the helper's verified import record. Using
the root new-horizons.exe afterwards will request a fresh verified import; this is
intentional, not evidence that a manually copied directory was hash-verified.

LICENSE / SOURCE / ORIGINAL ASSETS
---------------------------------
New Horizons is a VCMI fork. Preserve the included VCMI/GPL license and copyright
notices and dependency licenses. These setup scripts are GPL-2.0-or-later.
The bundled Noto Sans and Noto Serif fonts are under the SIL Open Font License
1.1; its text is runtime\Mods\vcmi\Content\Data\Noto-OFL.txt.
Corresponding source for the exact published revision and dependency provenance
must accompany or be linked by the release; see the release's source/notice
files and GitHub source download. Do not redistribute a binary-only package
without satisfying those license obligations. The original Heroes III assets
remain separately copyrighted and are not covered by the engine's GPL. Do not
upload your imported content, saves or personal profile into release artifacts.
