# Launcher artwork

`launcher-banner.jpg` is the artwork both desktop launchers open with. It is a
1280x640 baseline JPEG under 256 KiB. It is the current release banner
without its title. It may carry a short release tagline below the launcher's
title, kept clear of the title and status text. The launcher draws the
**NEW HORIZONS** title and the status over the dark left side. Packaging copies
it beside the launcher scripts. The launcher runs without it.

The current picture is the 0.95.0 artwork without its tagline, so a release
without a banner of its own can keep it. A picture with a tagline must be
replaced for the next release, or its launcher keeps the old tagline.

Runtime artwork normally lives in `Mods/new-horizons/NewHorizons.nhart`. This
file is an accepted exception. The launchers run before the game and without
it: the Windows launcher is a PowerShell script and cannot read the pack, and
neither launcher should depend on the game's art cache. A plain JPEG is the one
format both GTK and WinForms decode natively.

Replace it with each release's banner without its title, and upload the same
artwork as
`new-horizons-<version>-launcher-banner.png` to the release. See
[Launcher artwork](../../docs/NH_RELEASE_UPDATES.md#launcher-artwork). Keep the
left third dark and free of detail apart from the tagline, use original New
Horizons art only, and keep the size and format.
