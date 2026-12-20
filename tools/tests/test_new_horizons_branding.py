"""Focused desktop branding contracts; not a build or rendered acceptance gate."""

from pathlib import Path
import hashlib
import json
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


    def test_platform_icon_outputs_match_provenance_and_native_sizes(self):
        record = json.loads((ROOT / "assets/new-horizons/platform-icon-provenance.json").read_text())
        expected = {f"clientapp/icons/new-horizons.{size}x{size}.png"
                    for size in record["conversion"]["pngSizes"]}
        expected.add("clientapp/icons/new-horizons.ico")
        self.assertEqual(set(record["outputs"]), expected)
        for relative, digest in record["outputs"].items():
            with self.subTest(path=relative):
                path = ROOT / relative
                self.assertEqual(hashlib.sha256(path.read_bytes()).hexdigest(), digest)
                with Image.open(path) as image:
                    if path.suffix == ".png":
                        size = int(path.stem.split(".")[-1].split("x")[0])
                        self.assertEqual(image.size, (size, size))
                        self.assertEqual(image.mode, "RGB")
                        self.assertFalse(image.info)
                    else:
                        sizes = {(size, size) for size in record["conversion"]["icoSizes"]}
                        self.assertEqual(image.ico.sizes(), sizes)
                        for size in sizes:
                            frame = image.ico.getimage(size).convert("RGBA")
                            self.assertEqual(frame.size, size)
                            self.assertEqual(frame.getchannel("A").getextrema(), (255, 255))

    def test_platform_icon_master_stays_private_and_no_creative_transform(self):
        record = json.loads((ROOT / "assets/new-horizons/platform-icon-provenance.json").read_text())
        self.assertEqual(record["authoringMaster"]["sha256"],
                         "93e8d0ebe18e60d88db214fe81b400ed7a2d1e85ac3ae27850e7e5079435d89d")
        self.assertEqual(record["authoringMaster"]["width"], 1254)
        for key in ("cropping", "redesign", "backgroundRemoval", "upscaling"):
            self.assertFalse(record["conversion"][key])
        self.assertFalse((ROOT / "clientapp/icons/new-horizons.1254x1254.png").exists())
        self.assertIn("outside NewHorizons.nhart", record["distribution"]["loosePlatformException"])


if __name__ == "__main__":
    unittest.main()
