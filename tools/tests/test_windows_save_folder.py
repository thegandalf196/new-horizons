"""Windows saves live in Documents, apart for each track; Setup-Smoke.ps1 runs the move on Windows."""
# SPDX-License-Identifier: GPL-2.0-or-later
import json
from pathlib import Path
import re
import unittest

ROOT = Path(__file__).resolve().parents[2]
WINDOWS = ROOT / 'tools/windows'


class WindowsSaveFolderSourceTest(unittest.TestCase):
    def setUp(self):
        self.source = (WINDOWS / 'Track-Data.ps1').read_text(encoding='ascii')
        starts = [(match.group(1), match.start()) for match in re.finditer(r'^function ([\w-]+)', self.source, re.M)]
        ends = [start for _, start in starts[1:]] + [len(self.source)]
        self.functions = {name: self.source[start:end] for (name, start), end in zip(starts, ends)}

    def test_each_track_has_its_own_folder_below_the_documents_folder_windows_names(self):
        resolve = self.functions['Resolve-NHSaveFolder']
        self.assertIn("{ 'Saves-Beta' } else { 'Saves' }", resolve)
        self.assertIn("Join-Path $documents (Join-Path 'My Games\\nh' $name)", resolve)
        documents = self.functions['Get-NHDocumentsFolder']
        self.assertIn("[Environment]::GetFolderPath('MyDocuments')", documents)
        # Private profiles of tests never reach the real Documents folder.
        self.assertIn("-ine $local) { return '' }", documents)
        self.assertNotRegex(self.source, r'(?i)C:\\|USERPROFILE|USERNAME')

    def test_saves_are_copied_before_the_folder_is_recorded_and_the_old_ones_stay(self):
        resolve = self.functions['Resolve-NHSaveFolder']
        steps = ['Assert-NHWritableFolder $folder', 'if ($current -ine $folder)', 'Copy-NHPlainSaveTree $current $folder',
                 'Write-NHSaveFolderRecord $LocalData $folder', 'return $folder', "$message = 'Your saves stay in '", 'return $current']
        positions = [resolve.index(step) for step in steps[:-1]] + [resolve.rindex(steps[-1])]
        self.assertEqual(positions, sorted(positions))
        self.assertNotIn('Delete', resolve)
        copy = self.functions['Copy-NHPlainSaveTree']
        self.assertIn('if ([IO.File]::Exists($target)) { continue }', copy)
        self.assertLess(copy.index('.Length -ne $entry.Length'), copy.index('[IO.File]::Move($part, $target)'))
        # Files of a cloud-synced folder are reparse points, but not links.
        self.assertIn("LinkType -in @('SymbolicLink', 'Junction')", self.functions['Test-NHLinkedEntry'])

    def test_the_game_reads_the_record_the_launcher_writes(self):
        native = (ROOT / 'lib/VCMIDirs.cpp').read_text(encoding='utf-8')
        self.assertIn("$script:NHSaveFolderRecord = 'new-horizons\\save-folder.json'", self.source)
        self.assertIn('.parent_path() / "save-folder.json"', native)
        saves = json.loads((WINDOWS / 'dirs.json').read_text())['userSavePath']
        self.assertEqual(saves, '%LOCALAPPDATA%\\new-horizons\\Saves')
        self.assertIn('(ConvertTo-NHSaveFolderRecord $Folder), (New-Object Text.UTF8Encoding $false)', self.functions['Write-NHSaveFolderRecord'])
        self.assertIn('record["path"].String()', native)
        # Both ignore a recorded folder that is not there, such as an unplugged drive.
        self.assertIn('!bfs::is_directory(folder, error)', native)
        self.assertIn('-not [IO.Directory]::Exists($record.path)', self.functions['Read-NHSaveFolderRecord'])
        self.assertIn('if(placedRoot.empty() && !recordedSavePath.empty())', native)
        self.assertIn('RtlSetProcessPlaceholderCompatibilityMode', native)

    def test_the_record_has_only_escapes_the_game_knows(self):
        # Windows PowerShell 5.1's ConvertTo-Json writes ' and & as \u0027 and \u0026.
        self.assertNotIn('ConvertTo-Json', re.sub(r'(?m)^\s*#.*$', '', self.source))
        written = re.search(r"return '(.*)' \+ \$Folder((?:\.Replace\('[^']+', '[^']+'\))+) \+ '(.*)'\n",
                            self.functions['ConvertTo-NHSaveFolderRecord'])
        replacements = re.findall(r"\.Replace\('([^']+)', '([^']+)'\)", written.group(2))
        reader = (ROOT / 'lib/json/JsonTokenReader.h').read_text(encoding='utf-8')
        known = set(re.findall(r"case '\\?(.)':\n\t\t\tstr \+=", reader))
        self.assertIn('\\', known)
        for folder in ("C:\\Users\\O'Brien\\Documents", 'D:\\OneDrive - Smith & Sons\\Documents',
                       'C:\\Users\\S\u00f6hne\\u0027', 'C:\\\u0418\u0432\u0430\u043d\\\u5c71\u7530'):
            text = folder
            for old, new in replacements:
                text = text.replace(old, new)
            record = written.group(1) + text + written.group(3)
            self.assertEqual(json.loads(record), {'format': 1, 'path': folder})
            self.assertLessEqual(set(re.findall(r'\\(.)', record)), known)
            for part in folder.split('\\'):
                self.assertIn(part.encode('utf-8'), record.encode('utf-8'))

    def test_a_record_the_game_could_not_read_is_renewed(self):
        self.assertIn('if (-not $current -or (Test-NHEscapedSaveFolderRecord $LocalData)) { $current = $Default }',
                      self.functions['Resolve-NHSaveFolder'])
        escape = re.compile(re.search(r"-cmatch '(.*)'", self.functions['Test-NHEscapedSaveFolderRecord']).group(1))
        self.assertTrue(escape.search(r'{"path":"C:\\Users\\O\u0027Brien"}'))
        self.assertTrue(escape.search(r'{"path":"C:\\\u0026 Sons"}'))
        self.assertFalse(escape.search(r'{"path":"C:\\u0027\\udead"}'))


if __name__ == '__main__':
    unittest.main()
