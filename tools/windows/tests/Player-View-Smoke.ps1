# SPDX-License-Identifier: GPL-2.0-or-later
# Windows PowerShell 5.1 smoke: build the real player launcher window (off screen)
# for both tracks and check its controls. Catches errors that only appear when the
# window is constructed, such as a control replaced by a string. Also opens the
# window on a remembered track and checks the memory file is read defensively.
# Draws the window with release artwork in each state; with NH_LAUNCHER_CAPTURE set
# to a folder it saves those drawings as PNG files (the workflow keeps them).
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Windows.Forms
Add-Type -AssemblyName System.Drawing
$sourceDir = Split-Path -Parent $PSScriptRoot
. (Join-Path $sourceDir 'Player-Launcher.ps1')
# The installed-version line reads package metadata through the update scripts.
. (Join-Path $sourceDir 'Portable-Release-Launcher.ps1')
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

function Save-ViewDrawing($View, [string]$Name) {
    # Draws the window the way it paints on screen and checks no drawing step failed.
    # A window that was never shown draws only its frame, so it is opened once far
    # off the screen, without a taskbar entry and without taking the focus.
    $script:NHLook['Fault'] = $null
    if (-not $View.Form.Visible) {
        $View.Form.StartPosition = 'Manual'
        $View.Form.Location = New-Object Drawing.Point(-30000, -30000)
        $View.Form.ShowInTaskbar = $false
        $View.Form.Show()
    }
    $View.Form.PerformLayout()
    $View.Form.Refresh()
    [Windows.Forms.Application]::DoEvents()
    $image = New-Object Drawing.Bitmap($View.Form.Width, $View.Form.Height)
    try {
        $View.Form.DrawToBitmap($image, (New-Object Drawing.Rectangle(0, 0, $View.Form.Width, $View.Form.Height)))
        Assert-ViewCheck ($null -eq $script:NHLook['Fault']) ($Name + ': the window draws without a fault ' + [string]$script:NHLook['Fault'])
        if ($env:NH_LAUNCHER_CAPTURE) {
            $null = [IO.Directory]::CreateDirectory($env:NH_LAUNCHER_CAPTURE)
            $image.Save((Join-Path $env:NH_LAUNCHER_CAPTURE ('launcher-' + $Name + '.png')), [Drawing.Imaging.ImageFormat]::Png)
        }
    } finally { $image.Dispose() }
}

function Get-BannerSeamFault($Banner) {
    # The left shade ends at 66% of the artwork. '' unless one column around that edge is
    # much darker than the columns two pixels to each side (the fault measured 104 to 162).
    $image = New-Object Drawing.Bitmap($Banner.Width, $Banner.Height)
    try {
        $Banner.DrawToBitmap($image, (New-Object Drawing.Rectangle(0, 0, $Banner.Width, $Banner.Height)))
        $edge = [int][Math]::Floor($Banner.ClientSize.Width * 0.66)
        $means = @{}
        for ($x = $edge - 6; $x -le $edge + 6; $x++) {
            $sum = 0
            for ($y = 0; $y -lt $image.Height; $y++) {
                $pixel = $image.GetPixel($x, $y)
                $sum += [int]$pixel.R + [int]$pixel.G + [int]$pixel.B
            }
            $means[$x] = $sum / $image.Height
        }
        $brightest = ($means.Values | Measure-Object -Maximum).Maximum
        if ($brightest -lt 30) { return 'the artwork was not drawn' }
        for ($x = $edge - 4; $x -le $edge + 4; $x++) {
            if ($means[$x] -lt 0.8 * [Math]::Min($means[$x - 2], $means[$x + 2])) {
                return ('column ' + $x + ' is ' + [int]$means[$x] + ' between ' + [int]$means[$x - 2] + ' and ' + [int]$means[$x + 2])
            }
        }
        return ''
    } finally { $image.Dispose() }
}

function Get-WindowProperty([IntPtr]$Window, [int]$Id) {
    # Reads one System.AppUserModel.* text back from the window; '' when it is not set.
    $marshal = [Runtime.InteropServices.Marshal]
    $type = Get-NHPropertyStoreType
    [Guid]$iid = $type.GUID
    [IntPtr]$pointer = [IntPtr]::Zero
    $marshal::ThrowExceptionForHR((Get-NHNativeLook)::SHGetPropertyStoreForWindow($Window, [ref]$iid, [ref]$pointer))
    $key = $marshal::AllocCoTaskMem(20)
    $value = $marshal::AllocCoTaskMem(24)
    try {
        $marshal::Copy(([Guid]'9F4C2855-9F79-4B39-A8D0-E1D42DE1D5F3').ToByteArray(), 0, $key, 16)
        $marshal::WriteInt32($key, 16, $Id)
        $marshal::Copy((New-Object 'byte[]' 24), 0, $value, 24)
        $store = $marshal::GetObjectForIUnknown($pointer)
        $null = $type.GetMethod('GetValue').Invoke($store, [object[]]@($key, $value))
        if ($marshal::ReadInt16($value, 0) -ne 31) { return '' }
        $text = $marshal::ReadIntPtr($value, 8)
        try { return $marshal::PtrToStringUni($text) } finally { $marshal::FreeCoTaskMem($text) }
    } finally {
        $marshal::FreeCoTaskMem($value)
        $marshal::FreeCoTaskMem($key)
        $null = $marshal::Release($pointer)
    }
}

function Test-TaskbarIdentity([string]$Folder) {
    # The windows carry the game's or Setup's identity, not PowerShell's.
    $package = Join-Path $Folder 'entry'
    $null = [IO.Directory]::CreateDirectory($package)
    $game = Join-Path $package 'new-horizons.exe'
    $setup = Join-Path $package 'Setup.exe'
    foreach ($exe in @($game, $setup)) { [IO.File]::WriteAllText($exe, 'stand-in') }
    $savedEntry = $env:NH_LAUNCHER_ENTRY
    try {
        $env:NH_LAUNCHER_ENTRY = $game
        foreach ($case in @(@{File=$null; Exe=$game; Id='NewHorizons.Game.Launcher'; Name='New Horizons'},
                            @{File=$setup; Exe=$setup; Id='NewHorizons.Game.Setup'; Name='New Horizons Setup'})) {
            $script:NHLook['IconFile'] = $case.File
            $script:NHLook['Fault'] = $null
            $owner = New-NHDialogOwner 'New Horizons setup'
            try {
                Assert-ViewCheck ($null -ne $owner -and $null -eq $script:NHLook['Fault']) ($case.Id + ': set without a fault ' + [string]$script:NHLook['Fault'])
                Assert-ViewCheck ((Get-WindowProperty $owner.Handle 5) -ceq $case.Id) ($case.Id + ': the window has its own taskbar identity')
                Assert-ViewCheck ((Get-WindowProperty $owner.Handle 2) -ceq ('"' + $case.Exe + '"')) ($case.Id + ': pinning starts the right program')
                Assert-ViewCheck ((Get-WindowProperty $owner.Handle 3) -ceq ($case.Exe + ',0')) ($case.Id + ': the taskbar icon comes from that program')
                Assert-ViewCheck ((Get-WindowProperty $owner.Handle 4) -ceq $case.Name) ($case.Id + ': the taskbar name is right')
                Clear-NHTaskbarIdentity $owner
                Assert-ViewCheck ((Get-WindowProperty $owner.Handle 5) -ceq '') ($case.Id + ': the identity is removed again')
            } finally { if ($null -ne $owner) { $owner.Dispose() } }
            Assert-ViewCheck ($null -eq $script:NHLook['Fault']) ($case.Id + ': closing leaves no fault ' + [string]$script:NHLook['Fault'])
        }
    } finally {
        $script:NHLook['IconFile'] = $null
        $script:NHLook['Icon'] = $null # The stand-in programs gave no real icon.
        $env:NH_LAUNCHER_ENTRY = $savedEntry
    }
}

$codeRoot = Join-Path ([IO.Path]::GetTempPath()) ('NH-player-view-' + [guid]::NewGuid().ToString('N'))
$null = [IO.Directory]::CreateDirectory($codeRoot)
try {
    # A package with a version, the game's serif and a stand-in for the release artwork.
    $null = [IO.Directory]::CreateDirectory((Join-Path $codeRoot 'config'))
    [IO.File]::WriteAllText((Join-Path $codeRoot 'config\newHorizonsVersion.json'), '{"version":"0.94.2"}')
    $fonts = Join-Path $sourceDir '..\..\Mods\vcmi\Content\Data'
    $packageFonts = Join-Path $codeRoot 'Mods\vcmi\Content\Data'
    $null = [IO.Directory]::CreateDirectory($packageFonts)
    foreach ($name in @('NotoSerif-Medium.ttf', 'NotoSerif-Bold.ttf')) {
        if ([IO.File]::Exists((Join-Path $fonts $name))) { [IO.File]::Copy((Join-Path $fonts $name), (Join-Path $packageFonts $name)) }
    }
    $script:NHLook['Root'] = $codeRoot
    $art = Join-Path $sourceDir '..\launcher-art\launcher-banner.jpg'
    if ([IO.File]::Exists($art)) { [IO.File]::Copy($art, (Join-Path $codeRoot 'launcher-banner.jpg')) }
    else {
        $stand = New-Object Drawing.Bitmap(1280, 640)
        try { $stand.Save((Join-Path $codeRoot 'launcher-banner.jpg'), [Drawing.Imaging.ImageFormat]::Jpeg) } finally { $stand.Dispose() }
    }
    Test-TaskbarIdentity $codeRoot
    $installed = @{stable=$codeRoot; beta=$codeRoot}
    $view = New-NHPlayerView $installed $codeRoot 'stable'
    try {
        Assert-ViewCheck ($view.Banner.Tag -is [Drawing.Bitmap] -and $view.Banner.Tag.Width -eq 1280) 'the package artwork is shown'
        Assert-ViewCheck ($null -ne (Get-NHLookSerifFamily $true)) 'the packaged serif is loaded privately'
        Assert-ViewCheck ($view.Play.Text -ceq 'Play' -and $view.Play.TabIndex -eq 0) 'Play keeps its name and comes first'
        Assert-ViewCheck ($view.Track.AccessibleName -ceq 'Version track') 'the track list is named for screen readers'
        Assert-ViewCheck ($view.Discord.Text -ceq 'Discord' -and $view.Discord.TabIndex -eq 3) 'Discord is a named link after the other two'
        Assert-ViewCheck ($view.Notes.Right -le $view.Assets.Left -and $view.Assets.Right -le $view.Discord.Left -and
            $view.Discord.Right -le $view.Check.Left - 20) 'the three links fit under Play without overlapping'
        $fits = $true
        $probe = [Drawing.Graphics]::FromImage((New-Object Drawing.Bitmap(1, 1)))
        foreach ($link in @($view.Notes, $view.Assets, $view.Discord)) {
            if ($probe.MeasureString($link.Text, $link.Font).Width -gt $link.Width) { $fits = $false }
        }
        $probe.Dispose()
        Assert-ViewCheck $fits 'each link is wide enough for its text on one line'
        Assert-ViewCheck ($script:NHDiscordInvite -ceq 'https://discord.gg/SqYw5DEvsf') 'the Discord invite is the fixed https address'
        Assert-ViewCheck ($view.Dot.Tag -ceq 'ready') 'the status dot starts ready'
        Assert-ViewCheck ($view.Version.Text -ceq 'Installed version: 0.94.2') 'the version line shows the installed version'
        Save-ViewDrawing $view 'ready'
        if ([IO.File]::Exists($art)) {
            $seam = Get-BannerSeamFault $view.Banner
            Assert-ViewCheck ($seam -ceq '') ('no dark line where the shade over the artwork ends ' + $seam)
        }
        Complete-NHPlayerCheck $view ([PSCustomObject]@{version='0.94.3'})
        Set-NHPlayerBusy $view $false
        Assert-ViewCheck ($view.Dot.Tag -ceq 'offer' -and $view.Install.Enabled) 'an offer enables Install update'
        Save-ViewDrawing $view 'update-available'
        Set-NHPlayerBusy $view $true
        $view.Status.Text = 'Downloading and verifying accepted update...'
        Assert-ViewCheck ($view.Dot.Tag -ceq 'busy' -and $view.State.Busy -and $view.Bar.Visible -and -not $view.Notes.Enabled) 'busy shows progress and dims the links'
        Save-ViewDrawing $view 'downloading'
        try { throw 'Could not reach the release server' } catch { Show-NHPlayerUpdateFailure $view 'Check' $_ }
        Set-NHPlayerBusy $view $false
        Assert-ViewCheck ($view.Dot.Tag -ceq 'error' -and $view.Status.Text.StartsWith('Update unavailable')) 'a failure is shown in red'
        Save-ViewDrawing $view 'error'
        $view.Track.SelectedIndex = 1
        Set-NHPlayerTrack $view $codeRoot 1
        Assert-ViewCheck ($view.Dot.Tag -ceq 'ready' -and $view.Version.ForeColor.ToArgb() -eq (Get-NHLookColor 'Beta').ToArgb()) 'the beta track is ready and blue'
        Save-ViewDrawing $view 'beta'
        # An installed update changes the picture and the version line of the open window.
        $updated = Join-Path $codeRoot 'updated'
        $null = [IO.Directory]::CreateDirectory((Join-Path $updated 'config'))
        [IO.File]::WriteAllText((Join-Path $updated 'config\newHorizonsVersion.json'), '{"version":"0.94.3"}')
        $stand = New-Object Drawing.Bitmap(1000, 500)
        try {
            $paint = [Drawing.Graphics]::FromImage($stand)
            try { $paint.Clear([Drawing.Color]::FromArgb(40, 90, 160)) } finally { $paint.Dispose() }
            $stand.Save((Join-Path $updated 'launcher-banner.jpg'), [Drawing.Imaging.ImageFormat]::Jpeg)
        } finally { $stand.Dispose() }
        $view.Track.SelectedIndex = 0
        Set-NHPlayerTrack $view $codeRoot 0
        $view.State.Runtimes['stable'] = $updated
        $view.State.Runtime = $updated
        Update-NHPlayerVersion $view
        Update-NHPlayerBanner $view
        Assert-ViewCheck ($view.Banner.Tag.Width -eq 1000) 'the artwork of an installed update replaces the picture'
        Assert-ViewCheck ($view.Version.Text -ceq 'Installed version: 0.94.3') 'the version line shows the installed update'
        Save-ViewDrawing $view 'update-installed'
        $pixel = New-Object Drawing.Bitmap($view.Banner.Width, $view.Banner.Height)
        try {
            $view.Banner.DrawToBitmap($pixel, (New-Object Drawing.Rectangle(0, 0, $pixel.Width, $pixel.Height)))
            Assert-ViewCheck ($pixel.GetPixel(($pixel.Width - 40), 60).B -gt 120) 'the new artwork is painted'
        } finally { $pixel.Dispose() }
    } finally {
        $view.Form.Dispose()
    }
    [IO.File]::WriteAllBytes((Join-Path $codeRoot 'launcher-banner.jpg'), [Text.Encoding]::ASCII.GetBytes('not an image'))
    $view = New-NHPlayerView $installed $codeRoot 'stable'
    try {
        Assert-ViewCheck ($null -eq $view.Banner.Tag) 'a damaged artwork file leaves the plain backdrop'
        Save-ViewDrawing $view 'no-artwork'
    } finally {
        $view.Form.Dispose()
    }
    [IO.File]::Delete((Join-Path $codeRoot 'launcher-banner.jpg'))
    [IO.File]::Delete((Join-Path $codeRoot 'config\newHorizonsVersion.json'))
    foreach ($own in @('stable', 'beta')) {
        $view = New-NHPlayerView @{} $codeRoot $own
        try {
            Assert-ViewCheck ($view.Track -is [Windows.Forms.ComboBox]) ($own + ': the version track is a drop-down list')
            Assert-ViewCheck ($view.Track.Items.Count -eq 2) ($own + ': the track list offers Stable and Beta')
            Assert-ViewCheck ($view.Track.SelectedIndex -eq [int]($own -ceq 'beta')) ($own + ': the track list selects its own track')
            Assert-ViewCheck ($view.Track.DropDownStyle -eq 'DropDownList') ($own + ': the track list cannot be typed into')
            foreach ($name in @('Play', 'Check', 'Install', 'Assets', 'Notes', 'Discord')) {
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
