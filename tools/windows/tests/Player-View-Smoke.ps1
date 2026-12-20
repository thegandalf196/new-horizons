# SPDX-License-Identifier: GPL-2.0-or-later
# Windows PowerShell 5.1 smoke: build the real player launcher window (never shown)
# for both tracks and check its controls. Catches errors that only appear when the
# window is constructed, such as a control replaced by a string. Also opens the
# window on a remembered track and checks the memory file is read defensively.
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Windows.Forms
Add-Type -AssemblyName System.Drawing
$sourceDir = Split-Path -Parent $PSScriptRoot
. (Join-Path $sourceDir 'Player-Launcher.ps1')
# Start-New-Horizons.ps1 defines this for the real launcher.
function Assert-PlainPath([string]$Path) {
    if ((Test-Path -LiteralPath $Path) -and ((Get-Item -LiteralPath $Path -Force).Attributes -band [IO.FileAttributes]::ReparsePoint)) {
        throw 'Linked test path.'
    }
}

$failures = 0
function Assert-ViewCheck([bool]$Condition, [string]$Message) {
    if ($Condition) { Write-Output ('PASS: ' + $Message) }
    else { Write-Output ('FAIL: ' + $Message); $script:failures++ }
}

$codeRoot = Join-Path ([IO.Path]::GetTempPath()) ('NH-player-view-' + [guid]::NewGuid().ToString('N'))
$null = [IO.Directory]::CreateDirectory($codeRoot)
try {
    foreach ($own in @('stable', 'beta')) {
        $view = New-NHPlayerView @{} $codeRoot $own
        try {
            Assert-ViewCheck ($view.Track -is [Windows.Forms.ComboBox]) ($own + ': the version track is a drop-down list')
            Assert-ViewCheck ($view.Track.Items.Count -eq 2) ($own + ': the track list offers Stable and Beta')
            Assert-ViewCheck ($view.Track.SelectedIndex -eq [int]($own -ceq 'beta')) ($own + ': the track list selects its own track')
            Assert-ViewCheck ($view.Track.DropDownStyle -eq 'DropDownList') ($own + ': the track list cannot be typed into')
            foreach ($name in @('Play', 'Check', 'Install', 'Assets', 'Notes')) {
                Assert-ViewCheck ($view.$name -is [Windows.Forms.Button]) ($own + ': ' + $name + ' is a button')
            }
            Assert-ViewCheck ($view.Version.Text.Length -gt 0) ($own + ': the version line has text')
        } finally {
            $view.Form.Dispose()
        }
    }
    $savedLocal = $env:LOCALAPPDATA
    $env:LOCALAPPDATA = Join-Path $codeRoot 'local'
    try {
        $memory = Get-NHTrackMemoryPath
        Assert-ViewCheck ($memory -ceq (Join-Path $env:LOCALAPPDATA 'NH\launcher-track.json')) 'the track memory is beside the update stores'
        Assert-ViewCheck ((Get-NHRememberedTrack) -ceq '') 'no track is remembered before the first game'
        $both = @{stable=$codeRoot; beta=$codeRoot}
        Assert-ViewCheck ((Get-NHOpeningTrack 'stable' $both) -ceq 'stable') 'without a memory the window opens on its own track'
        Save-NHRememberedTrack 'beta'
        Assert-ViewCheck ([IO.File]::ReadAllText($memory) -ceq '{"format":1,"track":"beta"}') 'playing beta writes the memory'
        Assert-ViewCheck ((Get-NHRememberedTrack) -ceq 'beta') 'the beta track is remembered'
        $opening = Get-NHOpeningTrack 'stable' $both
        Assert-ViewCheck ($opening -ceq 'beta') 'a stable package opens on the remembered beta track'
        Assert-ViewCheck ((Get-NHOpeningTrack 'stable' @{stable=$codeRoot; beta=$null}) -ceq 'stable') 'a remembered track not installed here is not opened'
        $view = New-NHPlayerView @{} $codeRoot 'stable' $opening
        try {
            Assert-ViewCheck ($view.Track.SelectedIndex -eq 1) 'remembered beta: the track list selects Beta'
            Assert-ViewCheck ($view.State.Track -ceq 'beta' -and $view.State.Own -ceq 'stable') 'remembered beta: the view plays beta and keeps its own track'
            Assert-ViewCheck ($view.Version.Text -ceq 'No beta installed yet. Check for updates to find one.') 'remembered beta: the version line names the beta'
            Assert-ViewCheck ($view.Version.ForeColor.ToArgb() -eq (Get-NHLookColor 'Beta').ToArgb()) 'remembered beta: the version line is blue'
        } finally {
            $view.Form.Dispose()
        }
        foreach ($text in @('beta', '"beta"', 'null', '{"format":1,"track":"Beta"}', '{"format":1,"Track":"beta"}',
                            '{"format":"1","track":"beta"}', '{"format":1,"track":"beta","x":0}',
                            ('{"format":1,"track":"beta"' + (' ' * 300) + '}'))) {
            [IO.File]::WriteAllText($memory, $text)
            Assert-ViewCheck ((Get-NHRememberedTrack) -ceq '') ('an invalid memory is ignored: ' + $text.Trim())
        }
        [IO.File]::Delete($memory)
        $null = [IO.Directory]::CreateDirectory($memory)
        Save-NHRememberedTrack 'stable'
        Assert-ViewCheck ((Get-NHRememberedTrack) -ceq '') 'an unwritable memory is skipped without an error'
    } finally {
        $env:LOCALAPPDATA = $savedLocal
    }
} catch {
    Write-Output ('FAIL: building the launcher window threw: ' + $_.Exception.Message)
    $failures++
} finally {
    Remove-Item -LiteralPath $codeRoot -Recurse -Force -ErrorAction SilentlyContinue
}
if ($failures -ne 0) { exit 1 }
exit 0
