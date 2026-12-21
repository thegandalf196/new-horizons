"""A release's debug-symbol asset must never be taken for the player's update."""
# SPDX-License-Identifier: GPL-2.0-or-later

import re
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / 'tools/linux'))
sys.path.insert(0, str(ROOT / 'tools/ci'))

import PortableReleaseLauncher as launcher
import package_windows_symbols as symbols
from PortableReleaseUpdate import ASSET_NAME

REVISION = 'abcdef123456' + '0' * 28
DOWNLOADS = 'https://github.com/thegandalf196/new-horizons/releases/'


class ReleaseSymbolsAssetTest(unittest.TestCase):
    def release(self, version, names):
        return {'draft': False, 'prerelease': False, 'tag_name': 'v' + version, 'html_url': DOWNLOADS + 'tag/v' + version,
                'published_at': '2026-12-21T12:00:00Z',
                'assets': [{'name': name, 'state': 'uploaded', 'size': 1000 + index, 'digest': 'sha256:' + format(index, '064x'),
                            'browser_download_url': DOWNLOADS + 'download/v' + version + '/' + name}
                           for index, name in enumerate(names)]}

    def test_linux_update_check_still_offers_only_the_player_archive(self):
        player = 'New-Horizons-Linux-x64-abcdef123456.tar.gz'
        extras = [symbols.asset_name(REVISION), 'New-Horizons-Windows-x64-abcdef123456.zip',
                  'New-Horizons-Linux-x64-abcdef123456-symbols.tar.gz', 'SHA256SUMS.txt', 'update-manifest.json']
        for names in (extras + [player], [player] + extras):
            offer = launcher.release_offer(None, self.release('0.94.4', names), 'stable')
            self.assertEqual(offer['name'], player)
            self.assertEqual(offer['bytes'], 1000 + names.index(player))
        for name in extras:
            self.assertIsNone(ASSET_NAME.fullmatch(name))

    def test_every_windows_launcher_pattern_rejects_the_symbols_archive(self):
        # The Windows launchers choose the update with these patterns (-cmatch, case-sensitive).
        # Each must take the player archive and nothing that merely starts like it.
        player = 'New-Horizons-Windows-x64-abcdef123456.zip'
        patterns = []
        for script in sorted((ROOT / 'tools/windows').glob('*.ps1')):
            patterns += [(script.name, text) for text in
                         re.findall(r"'(\^New-Horizons-Windows-x64-[^']*)'", script.read_text(encoding='utf-8-sig'))]
        self.assertGreaterEqual(len(patterns), 3)
        self.assertIn('Release-Metadata.ps1', {name for name, _ in patterns})
        self.assertIn('Player-Launcher-Operation.ps1', {name for name, _ in patterns})
        for script, text in patterns:
            with self.subTest(script=script, pattern=text):
                # .NET's $ also accepts a final line feed; an asset name has none.
                pattern = re.compile(text)
                self.assertTrue(text.endswith('$'))
                self.assertIsNotNone(pattern.match(player))
                for other in (symbols.asset_name(REVISION), 'New-Horizons-Windows-x64-abcdef123456-source.tar.gz',
                              'New-Horizons-Windows-x64-symbols-abcdef123456.zip', 'new-horizons-windows-x64-abcdef123456.zip'):
                    self.assertIsNone(pattern.match(other))
        # No launcher script looks for a Windows archive in any looser way.
        for script in sorted((ROOT / 'tools/windows').glob('*.ps1')):
            text = script.read_text(encoding='utf-8-sig')
            self.assertIsNone(re.search(r"-(?:c|i)?like\s+'[^']*New-Horizons-Windows[^']*'|EndsWith\('\.zip'\)", text), script.name)

    def test_packaging_tool_and_launchers_agree_on_the_player_archive(self):
        self.assertIsNotNone(symbols.PLAYER_ARCHIVE.match('New-Horizons-Windows-x64-abcdef123456.zip'))
        self.assertEqual(symbols.asset_name(REVISION), 'New-Horizons-Windows-x64-abcdef123456-symbols.zip')


if __name__ == '__main__':
    unittest.main()
