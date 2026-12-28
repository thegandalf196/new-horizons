"""The Windows launcher and setup windows share one modern, DPI-aware look (no native UI here)."""
# SPDX-License-Identifier: GPL-2.0-or-later
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[2]
WINDOWS = ROOT / 'tools/windows'
PS = os.environ.get('NH_TEST_POWERSHELL') or shutil.which('powershell') or shutil.which('pwsh')
# Every script that shows a WinForms window, dialog or message box.
WINDOW_SCRIPTS = ('Setup-Progress.ps1', 'Player-Launcher.ps1', 'Player-Launcher-Notes.ps1', 'Start-New-Horizons.ps1')
WINDOW_MARKERS = ('New-Object Windows.Forms.Form', 'FolderBrowserDialog', 'Windows.Forms.MessageBox]::Show')


def functions(source):
    """Top-level PowerShell function bodies by name (these files keep `function` at column 0)."""
    starts = [(match.group(1), match.start()) for match in re.finditer(r'^function ([\w-]+)', source, re.M)]
    ends = [start for _, start in starts[1:]] + [len(source)]
    return {name: source[start:end] for (name, start), end in zip(starts, ends)}


class WindowsLauncherLookSourceTest(unittest.TestCase):
    def setUp(self):
        self.progress = (WINDOWS / 'Setup-Progress.ps1').read_text(encoding='ascii')
        self.look = functions(self.progress)

    def test_dpi_awareness_then_visual_styles_before_any_window(self):
        body = self.look['Initialize-NHWindowsLook']
        order = ['::SetProcessDPIAware()', 'Add-Type -AssemblyName System.Windows.Forms',
                 '[Windows.Forms.Application]::EnableVisualStyles()',
                 '[Windows.Forms.Application]::SetCompatibleTextRenderingDefault($false)']
        positions = [body.index(step) for step in order]
        self.assertEqual(positions, sorted(positions))
        self.assertIn('if ($script:NHLook.Ready) { return }', body)

    def test_every_window_entry_initializes_the_look_first(self):
        for name in WINDOW_SCRIPTS:
            source = (WINDOWS / name).read_text()
            # Only the shared initializer loads WinForms; a window can never precede it.
            self.assertEqual(source.count('Add-Type -AssemblyName System.Windows.Forms'),
                             1 if name == 'Setup-Progress.ps1' else 0, name)
            blocks = list(functions(source).values())
            if '\ntry {' in source:
                blocks.append(source[source.rindex('\ntry {'):])
            for block in blocks:
                for marker in WINDOW_MARKERS:
                    if marker in block:
                        with self.subTest(script=name, marker=marker):
                            self.assertIn('Initialize-NHWindowsLook', block[:block.index(marker)])

    def test_windows_scale_from_96_dpi_with_segoe_ui(self):
        start = self.look['Start-NHFormLook']
        for required in ('Initialize-NHWindowsLook', '$Form.SuspendLayout()',
                         '$Form.AutoScaleDimensions = New-Object Drawing.SizeF(96, 96)', "$Form.AutoScaleMode = 'Dpi'",
                         "$Form.Font = New-NHLookFont 'Segoe UI' 9", 'Set-NHDarkTitleBar'):
            self.assertIn(required, start)
        self.assertLess(start.index('SuspendLayout'), start.index('AutoScaleDimensions'))
        self.assertIn('$Form.ResumeLayout($false)', self.look['Complete-NHFormLook'])
        self.assertIn('[Drawing.SystemFonts]::MessageBoxFont', self.look['New-NHLookFont'])
        windows = {'Setup-Progress.ps1': 'Show-AssetImportProgress', 'Player-Launcher.ps1': 'New-NHPlayerView',
                   'Player-Launcher-Notes.ps1': 'Show-NHReleaseNotesWindow'}
        for name, function in windows.items():
            with self.subTest(window=function):
                body = functions((WINDOWS / name).read_text())[function]
                self.assertLess(body.index('Start-NHFormLook $form'), body.index('Complete-NHFormLook $form'))
                self.assertNotIn('ClientSize', body)

    def test_no_compiler_on_the_window_path(self):
        # Add-Type C# would start csc.exe on every launch; Reflection.Emit defines the two calls.
        for name in WINDOW_SCRIPTS:
            source = (WINDOWS / name).read_text()
            self.assertNotRegex(source, r'Add-Type\s+-(TypeDefinition|MemberDefinition)', name)
        self.assertIn('DefinePInvokeMethod', self.look['Add-NHNativeMethod'])

    def test_taskbar_shows_the_game_or_setup_instead_of_powershell(self):
        start = self.look['Start-NHFormLook']
        self.assertIn('Set-NHTaskbarIdentity $sender })', start)
        self.assertIn('add_HandleDestroyed({ param($sender, $e) Clear-NHTaskbarIdentity $sender })', start)
        # Every form goes through Start-NHFormLook, so each one gets the identity.
        for name in WINDOW_SCRIPTS:
            for function, body in functions((WINDOWS / name).read_text()).items():
                if 'New-Object Windows.Forms.Form\n' in body:
                    self.assertIn('Start-NHFormLook $form', body, function)
        identity = self.look['Get-NHTaskbarIdentity']
        ids = re.findall(r"Id='([^']+)'", identity)
        self.assertEqual(ids, ['NewHorizons.Game.Setup', 'NewHorizons.Game.Launcher'])
        for value in ids:
            self.assertRegex(value, r'^[A-Za-z.]{1,128}$')
        # Command and name work only together; the ID comes last because it refreshes the taskbar.
        apply = self.look['Set-NHTaskbarIdentity']
        self.assertEqual(re.findall(r'@\{Id=(\d); Text=', apply), ['2', '4', '3', '5'])
        self.assertIn(r"""'"' + $identity.Exe + '"'""", apply)
        for name in ('Set-NHTaskbarIdentity', 'Clear-NHTaskbarIdentity'):
            self.assertIn('} catch { Write-NHLookFault $_ } # Presentation only', self.look[name])
        store = self.look['Get-NHPropertyStoreType']
        self.assertIn('886d8eeb-8cf2-4446-8d02-cdba1dbdcf99', store)
        self.assertEqual(re.findall(r"DefineMethod\('(\w+)'", store), ['GetCount', 'GetAt', 'GetValue', 'SetValue', 'Commit'])
        self.assertIn('9F4C2855-9F79-4B39-A8D0-E1D42DE1D5F3', self.look['Set-NHWindowProperties'])
        # Pinning names the installation the player opened, not an update's folder.
        launcher = functions((WINDOWS / 'Player-Launcher.ps1').read_text())['Show-NHPlayerLauncher']
        entry = "$env:NH_LAUNCHER_ENTRY = Join-Path (Split-Path -Parent $Original) 'new-horizons.exe'"
        self.assertLess(launcher.index(entry), launcher.index('New-NHPlayerView'))

    def test_system_dialogs_are_owned_by_a_window_with_the_identity(self):
        source = (WINDOWS / 'Start-New-Horizons.ps1').read_text()
        self.assertIn('$dialog.ShowDialog($owner)', source)
        self.assertIn('MessageBox]::Show([Windows.Forms.IWin32Window]$owner, ', source)
        self.assertEqual(source.count("$owner = New-NHDialogOwner 'New Horizons setup'"), 2)
        self.assertEqual(source.count('if ($null -ne $owner) { $owner.Dispose() }'), 2)
        self.assertIn('return $null', self.look['New-NHDialogOwner'])

    def test_launcher_mirrors_the_linux_window(self):
        linux = (ROOT / 'tools/linux/PortableLauncherWindow.py').read_text()
        palette = dict(re.findall(r"(\w+)='(#[0-9a-f]{6})'", self.progress))
        for name, css in (('Window', 'window { background: '), ('Text', '.status { color: '),
                          ('Version', '.version { color: '), ('Beta', '.beta { color: '),
                          ('Play', '.play { background: '), ('Frame', '.frame { border: 1px solid '),
                          ('Section', '.section { color: '), ('Ready', '.ready { color: '),
                          ('Busy', '.busy { color: '), ('Offer', '.offer { color: '), ('Error', '.error { color: ')):
            with self.subTest(color=name):
                self.assertIn(css + palette[name], linux)
        launcher = (WINDOWS / 'Player-Launcher.ps1').read_text()
        # Both draw the title over the package's untitled release artwork.
        for text in ("'NEW HORIZONS'", "'VERSION TRACK'", "'launcher-banner.jpg'", "'New Horizons release artwork'"):
            self.assertIn(text, launcher)
        self.assertIn("'launcher-banner.jpg'", (ROOT / 'tools/linux/PortableReleaseLauncher.py').read_text())
        self.assertIn("'NEW HORIZONS'", linux)
        self.assertIn("'VERSION TRACK'", linux)
        for label in ("'Play'", "'Check for updates'", "'Install update'", "'Original game files'", '"What\'s new"',
                      "'Discord'"):
            self.assertIn(label, launcher)
            self.assertIn(label.strip('\'"'), linux)

    def test_discord_opens_one_fixed_https_invite_without_a_command_line(self):
        invite = "'https://discord.gg/SqYw5DEvsf'"
        windows = (WINDOWS / 'Player-Launcher.ps1').read_text()
        linux = (ROOT / 'tools/linux/PortableLauncherWindow.py').read_text()
        self.assertIn('$script:NHDiscordInvite = ' + invite, windows)
        self.assertIn('DISCORD = ' + invite, linux)
        for source in (windows, linux):
            self.assertEqual(source.count('discord.gg'), 1)
        body = functions(windows)['Open-NHPlayerDiscord']
        for required in ('$info.FileName = $script:NHDiscordInvite', '$info.UseShellExecute = $true',
                         '[Diagnostics.Process]::Start($info)', "Write-NHLauncherLog 'Discord invite opened'"):
            self.assertIn(required, body)
        self.assertNotIn('Arguments', body)
        self.assertIn('$view.Discord.add_Click({ Open-NHPlayerDiscord $view })', windows)
        # Busy work never disables it: opening a browser does not touch the installation.
        self.assertNotIn('Discord', functions(windows)['Set-NHPlayerBusy'])

    def test_launcher_art_is_optional_and_never_blocks_the_window(self):
        # The serif and the artwork come from the package; either may be missing or bad.
        serif = self.look['Get-NHLookSerifFamily']
        self.assertIn("'Mods\\vcmi\\Content\\Data\\'", serif)
        self.assertIn('PrivateFontCollection', serif)
        self.assertIn("'Georgia'", self.look['New-NHLookSerif'])
        functions_ = functions((WINDOWS / 'Player-Launcher.ps1').read_text())
        banner = functions_['Read-NHPlayerBanner']
        for required in ('Assert-PlainPath $path', '-gt 4194304', '[Drawing.Image]::FromStream($stream, $false, $true)',
                         "Write-NHLauncherLog ('Banner not shown: '", 'return $null'):
            self.assertIn(required, banner)
        for name in ('Write-NHPlayerBanner', 'Write-NHPlayerFrame'):
            self.assertIn('} catch { Write-NHLookFault $_ } # Presentation only', functions_[name])
        for name in ('Write-NHPlayButton', 'Write-NHLinkButton', 'Write-NHStatusDot', 'Write-NHDisabledButton'):
            self.assertIn('} catch { Write-NHLookFault $_ } # Presentation only', self.look[name])
        # The packaged artwork stays a small baseline JPEG both toolkits decode.
        art = (ROOT / 'tools/launcher-art/launcher-banner.jpg').read_bytes()
        self.assertEqual(art[:3], b'\xff\xd8\xff')
        self.assertIn(b'\xff\xc0', art)
        self.assertLessEqual(len(art), 256 * 1024)
        # The launcher serif ships with its SIL OFL 1.1 text, named by both packages' notices.
        fonts = ROOT / 'Mods/vcmi/Content/Data'
        licence = (fonts / 'Noto-OFL.txt').read_text(encoding='ascii')
        self.assertTrue(licence.startswith('Copyright 2022 The Noto Project Authors'))
        self.assertIn('SIL OPEN FONT LICENSE Version 1.1 - 26 February 2007', licence)
        for name in ('NotoSerif-Medium.ttf', 'NotoSerif-Bold.ttf'):
            self.assertTrue((fonts / name).is_file())
        for notice in ('tools/linux/LEGAL-New-Horizons.txt', 'tools/windows/README-New-Horizons.txt',
                       'tools/ci/package_new_horizons_windows.py'):
            self.assertIn('Noto-OFL.txt', (ROOT / notice).read_text(encoding='utf-8'), notice)
        # Test doubles without a status dot still work.
        self.assertIn("if (-not $View.PSObject.Properties['Dot'] -or $null -eq $View.Dot) { return }",
                      functions_['Set-NHPlayerTone'])

    def test_every_gradient_mirrors_past_its_edge(self):
        # A plain gradient brush repeats its first color at the far edge: a dark line over the artwork.
        self.assertIn('$brush.WrapMode = [Drawing.Drawing2D.WrapMode]::TileFlipXY', self.look['New-NHGradient'])
        brushes = sum(path.read_text().count('Drawing2D.LinearGradientBrush(') for path in WINDOWS.glob('*.ps1'))
        self.assertEqual(brushes, 1, 'Create gradient brushes with New-NHGradient')

    def test_track_list_and_notes_scroll_bars_use_the_dark_theme(self):
        theme = self.look['Set-NHControlTheme']
        # A null class list keeps the control's class; an empty string would turn visual styles off.
        self.assertIn('::SetWindowTheme($Control.Handle, $Theme, [NullString]::Value)', theme)
        self.assertIn('} catch { }', theme)
        combo = self.look['Set-NHComboLook']
        for required in ("$Combo.DropDownStyle = 'DropDownList'", "$Combo.FlatStyle = 'Standard'",
                         "$Combo.DrawMode = 'OwnerDrawFixed'", 'Write-NHComboItem $sender $e',
                         "add_HandleCreated({ param($sender, $e) Set-NHControlTheme $sender 'DarkMode_CFD' })"):
            self.assertIn(required, combo)
        item = self.look['Write-NHComboItem']
        for face in ("'Field'", "'Button'", "'Hover'", "'ButtonText'", "'DisabledText'", 'ComboBoxEdit', 'DrawString'):
            self.assertIn(face, item)
        # GDI+ rows: the private font is drawn, and '&' in a name stays literal.
        self.assertNotIn('TextRenderer]::DrawText', item)
        self.assertNotIn('SystemColors', item)
        launcher = functions((WINDOWS / 'Player-Launcher.ps1').read_text())['New-NHPlayerTrack']
        self.assertIn('Set-NHComboLook $list', launcher)
        self.assertNotIn('FlatStyle', launcher)
        notes = functions((WINDOWS / 'Player-Launcher-Notes.ps1').read_text())['New-NHReleaseNotesBox']
        self.assertIn("add_HandleCreated({ param($sender, $e) Set-NHControlTheme $sender 'DarkMode_Explorer' })", notes)


@unittest.skipUnless(PS, 'Set NH_TEST_POWERSHELL for offline launcher checks')
class WindowsLauncherLookPowerShellTest(unittest.TestCase):
    # A cold Windows PowerShell start on a busy release runner has taken over 30 s.
    def test_native_calls_are_defined_in_memory_once_and_survive_reloading(self):
        with tempfile.TemporaryDirectory() as temporary:
            harness = Path(temporary) / 'look.ps1'
            harness.write_text(r'''
Set-StrictMode -Version Latest
$ErrorActionPreference='Stop'
. (Join-Path $env:SOURCE 'tools/windows/Setup-Progress.ps1')
$first=Get-NHNativeLook
$script:NHLook.Ready=$true
. (Join-Path $env:SOURCE 'tools/windows/Setup-Progress.ps1')
$methods=@($first.GetMethods() | Where-Object { $_.DeclaringType -eq $first } | Sort-Object Name | ForEach-Object {
    $_.Name + ':' + $_.Attributes.HasFlag([Reflection.MethodAttributes]::PinvokeImpl) + ':' +
    $_.MethodImplementationFlags.HasFlag([Reflection.MethodImplAttributes]::PreserveSig) })
[PSCustomObject]@{methods=$methods;same=[Object]::ReferenceEquals($first,(Get-NHNativeLook));
    ready=$script:NHLook.Ready;dynamic=$first.Assembly.IsDynamic}|ConvertTo-Json -Compress
''', encoding='ascii')
            result = subprocess.run([PS, '-NoProfile', '-NonInteractive', '-File', str(harness)],
                                    env=dict(os.environ, SOURCE=str(ROOT)), text=True, capture_output=True,
                                    timeout=180, check=False)
        self.assertEqual(result.returncode, 0, result.stderr + result.stdout)
        self.assertEqual(json.loads(result.stdout), {
            'methods': ['DwmSetWindowAttribute:True:True', 'SetProcessDPIAware:True:True', 'SetWindowTheme:True:True',
                        'SHChangeNotify:True:True', 'SHGetPropertyStoreForWindow:True:True'],
            'same': True, 'ready': True, 'dynamic': True})


if __name__ == '__main__':
    unittest.main()
