"""Focused desktop branding contracts; not a build or rendered acceptance gate."""

from pathlib import Path
import hashlib
import json
import re
import unittest

from PIL import Image

ROOT = Path(__file__).resolve().parents[2]


class NewHorizonsBrandingTest(unittest.TestCase):
    def test_desktop_name_exec_and_new_horizons_icon(self):
        text = (ROOT / "clientapp/icons/vcmiclient.desktop").read_text()
        fields = dict(line.split("=", 1) for line in text.splitlines() if "=" in line)
        self.assertEqual(fields["Name"], "New Horizons")
        self.assertEqual(fields["Exec"], "new-horizons")
        self.assertEqual(fields["Icon"], "new-horizons")
        self.assertIn("VCMI", fields["Comment"])
        self.assertEqual(fields["Name[cs]"], "New Horizons")
        self.assertEqual(fields["Name[de]"], "New Horizons")


    def assert_transparent_outside_the_object(self, image):
        # Fully clear and fully solid pixels both occur: a cut-out, not a filled square.
        self.assertEqual(image.mode, "RGBA")
        self.assertEqual(image.getchannel("A").getextrema(), (0, 255))

    def test_platform_icon_outputs_match_provenance_and_native_sizes(self):
        record = json.loads((ROOT / "assets/new-horizons/platform-icon-provenance.json").read_text())
        expected = {f"clientapp/icons/new-horizons.{size}x{size}.png"
                    for size in record["conversion"]["pngSizes"]}
        expected |= {"clientapp/icons/new-horizons.ico", "clientapp/icons/new-horizons-setup.ico"}
        self.assertEqual(set(record["outputs"]), expected)
        for relative, digest in record["outputs"].items():
            with self.subTest(path=relative):
                path = ROOT / relative
                self.assertEqual(hashlib.sha256(path.read_bytes()).hexdigest(), digest)
                with Image.open(path) as image:
                    if path.suffix == ".png":
                        size = int(path.stem.split(".")[-1].split("x")[0])
                        self.assertEqual(image.size, (size, size))
                        self.assertFalse(image.info)
                        self.assert_transparent_outside_the_object(image)
                    else:
                        sizes = {(size, size) for size in record["conversion"]["icoSizes"]}
                        self.assertEqual(image.ico.sizes(), sizes)
                        for size in sizes:
                            frame = image.ico.getimage(size)
                            self.assertEqual(frame.size, size)
                            self.assert_transparent_outside_the_object(frame)

    def test_game_and_setup_programs_embed_their_own_icons(self):
        entries = (ROOT / "win/bootstrap/CMakeLists.txt").read_text()
        self.assertIn("function(nh_windows_entry target output description icon)", entries)
        self.assertIn("/clientapp/icons/${icon}", entries)
        icons = dict(re.findall(r'^nh_windows_entry\((\w+) .*" ([\w.-]+)\)$', entries, re.M))
        self.assertEqual(icons, {"nhWindowsBootstrap": "new-horizons.ico",
                                 "nhWindowsSetup": "new-horizons-setup.ico"})
        self.assertIn("/icons/new-horizons.ico", (ROOT / "clientapp/CMakeLists.txt").read_text())
        packaging = (ROOT / "tools/ci/package_windows_manual_setup.py").read_text()
        for icon in icons.values():
            self.assertTrue((ROOT / "clientapp/icons" / icon).is_file())
            self.assertIn(f"'clientapp/icons/{icon}'", packaging)
        self.assertNotEqual(*((ROOT / "clientapp/icons" / icon).read_bytes() for icon in icons.values()))

    def test_setup_windows_use_the_setup_icon_with_the_game_icon_as_fallback(self):
        look = (ROOT / "tools/windows/Setup-Progress.ps1").read_text()
        start = (ROOT / "tools/windows/Start-New-Horizons.ps1").read_text()
        source = "if ($SetupOnly) { $script:NHLook['IconFile'] = Join-Path (Split-Path -Parent $PSScriptRoot) 'Setup.exe' }"
        self.assertIn(source, start)
        self.assertLess(start.index("'Setup-Progress.ps1')"), start.index(source))
        self.assertIn("if (-not $exe -or -not [IO.File]::Exists($exe)) "
                      "{ $exe = Join-Path $script:NHLook.Root 'new-horizons.exe' }", look)

    def test_platform_icon_masters_stay_private(self):
        record = json.loads((ROOT / "assets/new-horizons/platform-icon-provenance.json").read_text())
        masters = record["authoringMasters"]
        self.assertEqual({name: master["sha256"] for name, master in masters.items()}, {
            "game": "61f131a00a0a8f9d9bb053f744e00413cb8a45f48e18be6d5c9ea83c854b3d0b",
            "setup": "a5d823bde535672f2b0d171493e0657d7d2018c51cf8d14d873847b5209190c7"})
        for master in masters.values():
            self.assertEqual((master["width"], master["height"]), (1254, 1254))
            self.assertIn("not committed", master["storage"])
        self.assertTrue(record["conversion"]["backgroundRemoval"])
        self.assertFalse(record["conversion"]["upscaling"])
        self.assertNotRegex(json.dumps(record), r"/home/|/Users/|[A-Z]:\\\\")
        self.assertFalse((ROOT / "clientapp/icons/new-horizons.1254x1254.png").exists())
        self.assertIn("outside NewHorizons.nhart", record["distribution"]["loosePlatformException"])


if __name__ == "__main__":
    unittest.main()
