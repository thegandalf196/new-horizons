# SPDX-License-Identifier: GPL-2.0-or-later
# Ordinary Windows EXE entry: presentation and exact owned child supervision.
# Setup, all CLI arguments and crash reporting retain Start-New-Horizons routes.
. (Join-Path $PSScriptRoot 'Setup-Progress.ps1')
. (Join-Path $PSScriptRoot 'Player-Launcher-Notes.ps1')
. (Join-Path $PSScriptRoot 'Player-Launcher-Log.ps1')
. (Join-Path $PSScriptRoot 'Track-Data.ps1')
# Covers a cold PowerShell start, antivirus scans and one GitHub request that has
# its own 20-second bound. Play never waits for it.
$script:NHCheckDeadlineSeconds = 45
# The track the player last started the game on. It sits beside the per-installation
# update stores: shared by both tracks, outside every profile and outside the package.
$script:NHTrackMemoryName = 'launcher-track.json'
# The project's permanent Discord invite; opened only as this fixed https address.
$script:NHDiscordInvite = 'https://discord.gg/SqYw5DEvsf'

function New-NHPlayerProcess([string]$Runtime, [string]$Script, [string[]]$Arguments = @(), [string]$LocalData = '') {
    $info = New-Object Diagnostics.ProcessStartInfo
    $info.FileName = Join-Path $PSHOME 'powershell.exe'
    $info.WorkingDirectory = $Runtime
    $info.UseShellExecute = $false
    $info.CreateNoWindow = $true
    $all = @('-NoLogo','-NoProfile','-NonInteractive','-ExecutionPolicy','Bypass','-File',$Script) + $Arguments
    $info.Arguments = (@($all | ForEach-Object { ConvertTo-NativeArgument $_ }) -join ' ')
    if ($info.Arguments.Length -ge 32000) { throw 'Launcher paths exceed the Windows command limit.' }
    # Per-child values do not leak to later setup or command-line invocations.
    $info.EnvironmentVariables['NH_WINDOWS_PORTABLE_UPDATE_CHILD'] = $Runtime
    $info.EnvironmentVariables['NH_WINDOWS_BOOTSTRAP_ARGUMENTS_V1'] = '{"version":1,"arguments":[]}'
    $info.EnvironmentVariables['NH_LAUNCHER_MANAGES_UPDATES'] = '1'
    $info.EnvironmentVariables.Remove('NH_PORTABLE_UPDATE_REQUEST')
    $info.EnvironmentVariables.Remove('NH_LAUNCHER_READY_EVENT')
    $info.EnvironmentVariables.Remove('NH_LAUNCHER_LOG_SESSION')
    # dirs.json expands %LOCALAPPDATA%; a track root moves the whole profile and saves.
    if ($LocalData) { $info.EnvironmentVariables['LOCALAPPDATA'] = $LocalData }
    return [Diagnostics.Process]::Start($info)
}

function Get-NHTrackMemoryPath {
    $local = [Environment]::GetEnvironmentVariable('LOCALAPPDATA', 'Process')
    if ([string]::IsNullOrWhiteSpace($local) -or -not [IO.Path]::IsPathRooted($local)) { return '' }
    return Join-Path (Join-Path ([IO.Path]::GetFullPath($local)) 'NH') $script:NHTrackMemoryName
}

function Get-NHRememberedTrack {
    # 'stable', 'beta' or '' for nothing usable. The file's contents are never trusted.
    try {
        $path = Get-NHTrackMemoryPath
        if (-not $path -or -not [IO.File]::Exists($path)) { return '' }
        Assert-PlainPath $path
        if ((New-Object IO.FileInfo($path)).Length -gt 256) { return '' }
        $value = [IO.File]::ReadAllText($path, [Text.Encoding]::UTF8) | ConvertFrom-Json
        if ($null -eq $value) { return '' }
        # Property names are case-insensitive in PowerShell: compare them exactly.
        $names = @($value.PSObject.Properties | ForEach-Object { [string]$_.Name } | Sort-Object)
        if ($names.Count -ne 2 -or $names[0] -cne 'format' -or $names[1] -cne 'track') { return '' }
        $format = $value.PSObject.Properties['format'].Value
        $remembered = $value.PSObject.Properties['track'].Value
        if (($format -isnot [int] -and $format -isnot [long]) -or $format -ne 1 -or $remembered -isnot [string]) { return '' }
        if ($remembered -ceq 'stable' -or $remembered -ceq 'beta') { return $remembered }
    } catch { } # An unreadable memory opens on the package's own track.
    return ''
}

function Save-NHRememberedTrack([string]$Name) {
    # Called once the game has started; a failure only loses the memory.
    $temporary = ''
    try {
        if ($Name -cne 'stable' -and $Name -cne 'beta') { throw 'Unknown release track.' }
        $path = Get-NHTrackMemoryPath
        if (-not $path) { throw 'LOCALAPPDATA is unavailable.' }
        $directory = [IO.Path]::GetDirectoryName($path)
        Assert-PlainPath $path
        $null = [IO.Directory]::CreateDirectory($directory)
        $temporary = Join-Path $directory ('.launcher-track-' + [Guid]::NewGuid().ToString('N'))
        $stream = [IO.File]::Open($temporary, [IO.FileMode]::CreateNew)
        try {
            $bytes = [Text.Encoding]::ASCII.GetBytes('{"format":1,"track":"' + $Name + '"}')
            $stream.Write($bytes, 0, $bytes.Length)
            $stream.Flush($true)
        } finally { $stream.Dispose() }
        if ([IO.File]::Exists($path)) { [IO.File]::Replace($temporary, $path, [NullString]::Value) }
        else { [IO.File]::Move($temporary, $path) }
    } catch {
        Write-NHLauncherLog ('Could not remember the ' + $Name + ' track: ' + (Format-NHLogError $_))
    } finally {
        try { if ($temporary -and [IO.File]::Exists($temporary)) { [IO.File]::Delete($temporary) } } catch { }
    }
}

function Get-NHOpeningTrack([string]$Own, $Runtimes) {
    # The track last played when this installation has it, else the package's own track.
    $remembered = Get-NHRememberedTrack
    if (-not $remembered -or $remembered -ceq $Own) { return $Own }
    if ($null -eq $Runtimes[$remembered]) {
        Write-NHLauncherLog ('The remembered ' + $remembered + ' track is not installed here; opening on ' + $Own)
        return $Own
    }
    Write-NHLauncherLog ('Opening on the remembered ' + $remembered + ' track')
    return $remembered
}

function Update-NHPlayerStatus($View, [string]$StatusPath, [string]$Phase) {
    # Shows the child's progress; returns the update-check phase it last reported.
    if (-not $StatusPath -or -not [IO.File]::Exists($StatusPath)) { return $Phase }
    try {
        if ((New-Object IO.FileInfo($StatusPath)).Length -gt 1024) { return $Phase }
        $text = [IO.File]::ReadAllText($StatusPath)
        if ($text.StartsWith('phase:')) {
            $Phase = $text.Substring(6)
            $text = Get-NHCheckPhaseText $Phase 0
        }
        if ($text) { $View.Status.Text = $text }
    } catch { } # A progress write can race a read; completion is authoritative.
    return $Phase
}

function Stop-NHPlayerChild($Process) {
    try { if (-not $Process.HasExited) { $Process.Kill() } }
    catch { if (-not $Process.HasExited) { throw } }
}

function Wait-NHPlayerProcess($Process, $View, [string]$StatusPath, [int]$TimeoutSeconds = 0) {
    $clock = [Diagnostics.Stopwatch]::StartNew()
    $phase = 'launch'
    try {
        while (-not $Process.WaitForExit(100)) {
            $phase = Update-NHPlayerStatus $View $StatusPath $phase
            # Only metadata-check children have a deadline, and Play or closing stops them.
            # Installation and the real game retain their complete owned wait lifecycle.
            if ($TimeoutSeconds -gt 0 -and ($View.State.PlayRequested -or $View.State.CloseRequested)) {
                Stop-NHPlayerChild $Process
                throw (New-Object OperationCanceledException 'The player stopped the update check.')
            }
            if ($TimeoutSeconds -gt 0 -and $clock.Elapsed.TotalSeconds -ge $TimeoutSeconds) {
                Stop-NHPlayerChild $Process
                Write-NHLauncherLog ('Check deadline of ' + $TimeoutSeconds + ' s reached after ' +
                    [int]$clock.Elapsed.TotalMilliseconds + ' ms; the child was in phase ' + $phase + ' and was stopped')
                throw (New-Object TimeoutException ('Update check timed out while ' + (Get-NHCheckPhaseText $phase 1) +
                    ' after ' + $TimeoutSeconds + ' s. You can still play the installed game.'))
            }
            [Windows.Forms.Application]::DoEvents()
        }
    } finally {
        # Presentation failure must not abandon an exact owned child or its lock.
        $Process.WaitForExit()
    }
    return [int]$Process.ExitCode
}

function Set-NHPlayerBusy($View, [bool]$Busy, [bool]$Checking = $false) {
    $View.State.Busy = $Busy
    $View.State.Checking = $Busy -and $Checking
    foreach ($control in @($View.Check,$View.Assets,$View.Track,$View.Notes)) { $control.Enabled = -not $Busy }
    # Play stays available during an update check; selecting it stops the check.
    $View.Play.Enabled = (-not $Busy -or $View.State.Checking) -and -not $View.State.PlayRequested -and
        $null -ne $View.State.Runtime
    $View.Install.Enabled = -not $Busy -and $null -ne $View.State.Offer
    $View.Bar.Visible = $Busy
    if ($Busy) { Set-NHPlayerTone $View 'busy' }
    elseif ($View.PSObject.Properties['Dot'] -and $null -ne $View.Dot -and $View.Dot.Tag -ceq 'busy') { Set-NHPlayerTone $View 'ready' }
}

function Update-NHPlayerVersion($View) {
    $runtime = $View.State.Runtime
    if ($null -eq $runtime) {
        $name = if ($View.State.Track -ceq 'beta') { 'beta' } else { 'stable version' }
        $View.Version.Text = 'No ' + $name + ' installed yet. Check for updates to find one.'
    } elseif ($View.State.Track -ceq 'stable') {
        $View.Version.Text = 'Installed version: ' + (Format-NHVersionLabel (Get-NHProductVersionText $runtime))
    } else {
        $View.Version.Text = (Get-NHBetaName (Get-NHProductVersionText $runtime)) + ' ' + [char]0x00B7 + ' separate saves'
    }
    # As on Linux, the beta track's version line is blue.
    if ($View.Version.PSObject.Properties['ForeColor']) {
        $View.Version.ForeColor = Get-NHLookColor $(if ($View.State.Track -ceq 'beta') { 'Beta' } else { 'Version' })
    }
}

function Get-NHTrackBaseline($View) {
    # Stable is offered when newer than the installed stable, or any stable when
    # none is installed (a beta package); a beta only when newer than both tracks.
    $baseline = [Version]'0.0.0'
    $tracks = @('stable')
    if ($View.State.Track -ceq 'beta') { $tracks += 'beta' }
    foreach ($track in $tracks) {
        $runtime = $View.State.Runtimes[$track]
        if ($null -eq $runtime) { continue }
        $version = Get-NHProductVersion $runtime
        if ($version -gt $baseline) { $baseline = $version }
    }
    return $baseline
}

function Set-NHPlayerTrack($View, [string]$Original, [int]$Index) {
    $track = 'stable'
    if ($Index -eq 1) { $track = 'beta' }
    if ($View.State.Busy) {
        if ($track -cne $View.State.Track) { $View.Track.SelectedIndex = [int]($View.State.Track -ceq 'beta') }
        return
    }
    if ($track -ceq $View.State.Track) { return }
    Write-NHLauncherLog ('Track changed to ' + $track)
    $View.State.Track = $track
    $View.State.Runtime = $View.State.Runtimes[$track]
    $View.State.Offer = $null
    Update-NHPlayerVersion $View
    Set-NHPlayerBusy $View $false
    if ($track -ceq 'beta') {
        $View.Status.Text = 'Beta builds try experimental changes and keep their own saves and settings.'
    } else {
        $View.Status.Text = 'Ready to play.'
    }
    Set-NHPlayerTone $View 'ready'
    # An empty track looks for its first release.
    if ($null -eq $View.State.Runtime) { Invoke-NHPlayerUpdate $View $Original $false }
}

function Complete-NHPlayerCheck($View, $Offer) {
    $beta = $View.State.Track -ceq 'beta'
    if ($null -ne $Offer -and (ConvertTo-NHReleaseVersion $Offer.version) -gt (Get-NHTrackBaseline $View)) {
        $View.State.Offer = $Offer
        Set-NHPlayerTone $View 'offer'
        if ($beta) {
            $View.Status.Text = (Get-NHBetaName $Offer.version) + ' is available.'
        } else {
            $View.Status.Text = 'Version ' + (Format-NHVersionLabel $Offer.version) + ' is available. Select Install update to accept.'
        }
    } elseif ($beta) {
        $View.Status.Text = 'No beta newer than your installed versions is available right now.'
    } elseif ($null -eq $View.State.Runtime) {
        $View.Status.Text = 'No stable release is available right now.'
    } else { $View.Status.Text = 'You have the latest stable release.' }
}

function Complete-NHPlayerInstall($View, [string]$Original) {
    # Re-read both selections; installing one track never changes the other.
    foreach ($track in @('stable','beta')) { $View.State.Runtimes[$track] = Get-NHTrackRuntime $Original $track }
    $View.State.Runtime = $View.State.Runtimes[$View.State.Track]
    Update-NHPlayerVersion $View
    Update-NHPlayerBanner $View
    $View.Status.Text = 'Update installed. Select Play to start.'
}

function Show-NHPlayerUpdateFailure($View, [string]$Operation, $Failure) {
    $exception = $Failure.Exception
    Write-NHLauncherLog ($Operation + ' failed: ' + (Format-NHLogError $Failure))
    # Play or closing the window stopped the check on purpose.
    if ($exception -is [OperationCanceledException]) { return }
    Set-NHPlayerTone $View 'error'
    $hint = Get-NHLauncherLogHint
    if ($exception -is [TimeoutException]) { $View.Status.Text = $exception.Message + $hint; return }
    $message = ([string]$exception.Message).Trim()
    if (-not $message.EndsWith('.')) { $message += '.' }
    $View.Status.Text = 'Update unavailable: ' + $message + ' Your installed game is unchanged.' + $hint
}

function Invoke-NHPlayerUpdate($View, [string]$Original, [bool]$Install) {
    if ($View.State.Busy) { return }
    if ($Install -and $null -eq $View.State.Offer) { return }
    $directory = Join-Path ([IO.Path]::GetTempPath()) ('nh-launcher-' + [Guid]::NewGuid().ToString('N'))
    $process = $null
    $operation = if ($Install) { 'Install' } else { 'Check' }
    $clock = [Diagnostics.Stopwatch]::StartNew()
    Set-NHPlayerBusy $View $true (-not $Install)
    try {
        Assert-PlainPath $directory
        $null = [IO.Directory]::CreateDirectory($directory)
        $output = Join-Path $directory 'result.json'
        $status = Join-Path $directory 'status.txt'
        $request = Join-Path $directory 'accepted.json'
        $notes = Join-Path $directory 'notes.json'
        $View.Status.Text = 'Checking for updates...'
        if ($Install) {
            $View.Status.Text = 'Downloading and verifying accepted update...'
        } elseif ($View.State.Track -ceq 'beta') {
            $View.Status.Text = 'Checking for a beta release...'
        }
        if ($Install) { [IO.File]::WriteAllText($request, ($View.State.Offer | ConvertTo-Json -Compress)) }
        $arguments = @('-Operation',$operation,'-Original',$Original,'-Output',$output,'-StatusPath',$status,
            '-LogPath',$script:NHLogPath)
        if ($Install) { $arguments += @('-Request',$request) }
        else { $arguments += @('-Channel',$View.State.Track) + (Get-NHPlayerNotesArguments $View $notes) }
        # A handed-over launcher runs its own background operations.
        $script = Join-Path $View.State.Code 'Player-Launcher-Operation.ps1'
        Assert-PlainPath $script
        $process = New-NHPlayerProcess $Original $script $arguments
        $timeout = if ($Install) { 0 } else { $script:NHCheckDeadlineSeconds }
        Write-NHLauncherLog ($operation + ' child pid ' + $process.Id + ' started for the ' + $View.State.Track +
            ' track; deadline ' + $(if ($timeout) { [string]$timeout + ' s' } else { 'none' }))
        $code = Wait-NHPlayerProcess $process $View $status $timeout
        Write-NHLauncherLog ($operation + ' child exited with code ' + $code + ' after ' + $clock.ElapsedMilliseconds + ' ms')
        if (-not [IO.File]::Exists($output)) { throw ('The update ' + $operation.ToLowerInvariant() + ' stopped without a result (exit code ' + $code + ').') }
        $result = Read-NHSmallUpdateJson $output
        if ($code -ne 0 -or -not $result.ok) { throw $result.error }
        $View.State.Offer = $null
        if ($Install) { Complete-NHPlayerInstall $View $Original } else {
            Complete-NHPlayerCheck $View $result.value
            $View.State.Notes[$View.State.Track] = Read-NHReleaseNotesFile $notes
        }
    } catch {
        Show-NHPlayerUpdateFailure $View $operation $_
    } finally {
        if ($null -ne $process) { $process.Dispose() }
        if ([IO.Directory]::Exists($directory)) { [IO.Directory]::Delete($directory, $true) }
        Set-NHPlayerBusy $View $false
    }
    if ($View.State.CloseRequested) { $View.Form.Close(); return }
    if ($View.State.PlayRequested) {
        $View.State.PlayRequested = $false
        Invoke-NHPlayerGame $View $false
    }
}

function Request-NHPlayerGame($View) {
    # Play never waits for an update check: it stops the check, then starts the game.
    if (-not $View.State.Busy) { Invoke-NHPlayerGame $View $false; return }
    if (-not $View.State.Checking -or $null -eq $View.State.Runtime) { return }
    Write-NHLauncherLog 'Play selected during the update check; stopping the check'
    $View.State.PlayRequested = $true
    $View.Play.Enabled = $false
    $View.Status.Text = 'Stopping the update check and starting New Horizons...'
}

function Open-NHPlayerDiscord($View) {
    # The default browser opens the fixed invite through the shell's https handler; no command line is built.
    try {
        $info = New-Object Diagnostics.ProcessStartInfo
        $info.FileName = $script:NHDiscordInvite
        $info.UseShellExecute = $true
        $process = [Diagnostics.Process]::Start($info)
        if ($null -ne $process) { $process.Dispose() }
        Write-NHLauncherLog 'Discord invite opened'
    } catch {
        Write-NHLauncherLog ('Could not open the Discord invite: ' + (Format-NHLogError $_))
        $View.Status.Text = 'Could not open your browser. The Discord invite is ' + $script:NHDiscordInvite
    }
}

function Request-NHPlayerClose($View, $Closing) {
    # A busy launcher stays open; closing during an update check stops it and then closes.
    if (-not $View.State.Busy) { return }
    $Closing.Cancel = $true
    if ($View.State.Checking -and -not $View.State.CloseRequested) {
        Write-NHLauncherLog 'Window closed during the update check; stopping the check'
        $View.State.CloseRequested = $true
    }
}

function Invoke-NHPlayerGame($View, [bool]$Setup) {
    if ($View.State.Busy) { return }
    $process = $null
    $clock = [Diagnostics.Stopwatch]::StartNew()
    $View.State.Launches++
    Set-NHPlayerBusy $View $true
    try {
        $View.Status.Text = if ($Setup) { 'Selecting original game files...' } else { 'Preparing game artwork and starting New Horizons...' }
        $arguments = @()
        if ($Setup) { $arguments = @('-SelectAssets','-SetupOnly') }
        $runtime = $View.State.Runtime
        # An empty track never plays the other track's release; it can still choose game files.
        if ($null -eq $runtime) {
            if (-not $Setup) { throw $(if ($View.State.Track -ceq 'beta') { 'No beta is installed.' } else { 'No stable version is installed.' }) }
            $runtime = $View.State.Runtimes[$View.State.Own]
        }
        $localData = Get-NHTrackLocalData $View.State.Track
        if ($localData -and -not $Setup) { $arguments = @(Get-NHBetaAssetArguments $localData) }
        $script = Join-Path $runtime 'Start-New-Horizons.ps1'
        Assert-PlainPath $script
        $process = New-NHPlayerProcess $runtime $script $arguments $localData
        $kind = if ($Setup) { 'Original game file selection' } else { 'Game' }
        Write-NHLauncherLog ($kind + ' pid ' + $process.Id + ' started: ' + $View.State.Track + ' track, ' + $runtime)
        # Only starting the game is remembered; choosing a track or game files is not.
        if (-not $Setup) { Save-NHRememberedTrack $View.State.Track }
        $View.Form.Hide()
        $code = Wait-NHPlayerProcess $process $View $null
        Write-NHLauncherLog ($kind + ' exited with code ' + $code + ' after ' + [int]$clock.Elapsed.TotalSeconds + ' s')
        $View.State.ExitCode = $code
        $View.Status.Text = if ($code -eq 0) { 'Ready to play.' } else { 'New Horizons exited with status ' + $code + '.' }
        Set-NHPlayerTone $View $(if ($code -eq 0) { 'ready' } else { 'error' })
    } catch {
        Write-NHLauncherLog ('Could not start: ' + (Format-NHLogError $_))
        $View.Status.Text = 'Could not start: ' + $_.Exception.Message + (Get-NHLauncherLogHint)
        Set-NHPlayerTone $View 'error'
        $View.State.ExitCode = 1
    } finally {
        if ($null -ne $process) { $process.Dispose() }
        $View.Form.Show()
        Set-NHPlayerBusy $View $false
    }
}

function New-NHPlayerButton($Form, [string]$Text, [int]$X, [int]$Y, [int]$Width, [int]$Height = 40) {
    $button = New-Object Windows.Forms.Button
    $button.Text = $Text
    $button.Location = New-Object Drawing.Point($X,$Y)
    $button.Size = New-Object Drawing.Size($Width,$Height)
    Set-NHButtonLook $button
    $Form.Controls.Add($button)
    return $button
}

function New-NHPlayerLink($Form, [string]$Text, [int]$X, [int]$Y, [int]$Width) {
    # A button drawn as an underlined text link: it keeps Tab, Enter and Space and its name.
    $button = New-NHPlayerButton $Form $Text $X $Y $Width 26
    Set-NHLinkButtonLook $button
    return $button
}

function Set-NHPlayerLinkRow($Links, $Separators, [int]$Left, [int]$Right) {
    # Sizes each link to its measured text and spreads the row between Left and Right,
    # so no label wraps whatever the font's real widths are on this system.
    try {
        $image = New-Object Drawing.Bitmap(1, 1)
        $graphics = [Drawing.Graphics]::FromImage($image)
        try {
            $graphics.TextRenderingHint = 'AntiAliasGridFit'
            $span = $Right - $Left
            $gap = 12 * $Separators.Count
            $size = [single]$Links[0].Font.SizeInPoints
            $widths = @()
            while ($true) {
                $widths = @()
                foreach ($link in $Links) {
                    $font = New-Object Drawing.Font($link.Font.FontFamily, $size, [Drawing.FontStyle]::Underline)
                    $widths += [int][Math]::Ceiling($graphics.MeasureString($link.Text, $font).Width) + 4
                    $link.Font = $font
                }
                $total = ($widths | Measure-Object -Sum).Sum
                if ($total + $gap -le $span -or $size -le 7) { break }
                $size = [single]($size - 0.5)
            }
            $spare = [Math]::Max(0, $span - $total - $gap)
            $between = 12 + [int][Math]::Floor($spare / [Math]::Max(1, $Separators.Count))
            $x = $Left
            for ($i = 0; $i -lt $Links.Count; $i++) {
                $Links[$i].Left = $x
                $Links[$i].Width = $widths[$i]
                $x += $widths[$i]
                if ($i -lt $Separators.Count) {
                    $Separators[$i].Left = $x + [int](($between - $Separators[$i].Width) / 2)
                    $x += $between
                }
            }
        } finally { $graphics.Dispose(); $image.Dispose() }
    } catch { Write-NHLookFault $_ } # Presentation only.
}

function New-NHPlayerLabel($Form, [string]$Text, [int]$X, [int]$Y, [int]$Width, [int]$Height) {
    $label = New-Object Windows.Forms.Label
    $label.Location = New-Object Drawing.Point($X,$Y)
    $label.Size = New-Object Drawing.Size($Width,$Height)
    $label.TextAlign = 'MiddleLeft'
    $label.UseCompatibleTextRendering = $true
    $label.UseMnemonic = $false
    $label.Text = $Text
    $Form.Controls.Add($label)
    return $label
}

function Set-NHPlayerTone($View, [string]$Tone) {
    # The status dot: green ready, amber working, gold for an update, red for a failure.
    if (-not $View.PSObject.Properties['Dot'] -or $null -eq $View.Dot) { return }
    try {
        $View.Dot.Tag = $Tone
        $View.Dot.ForeColor = Get-NHLookColor (@{ready='Ready';busy='Busy';offer='Offer';error='Error'}[$Tone])
    } catch { Write-NHLookFault $_ } # Presentation only.
}

function Read-NHPlayerBanner([string]$CodeRoot) {
    # The package's own untitled release artwork; $null keeps the plain dark backdrop.
    try {
        $path = Join-Path $CodeRoot 'launcher-banner.jpg'
        if (-not [IO.File]::Exists($path)) { return $null }
        Assert-PlainPath $path
        $length = (New-Object IO.FileInfo($path)).Length
        if ($length -le 0 -or $length -gt 4194304) { throw 'The banner file is too large.' }
        $stream = New-Object IO.MemoryStream(,[IO.File]::ReadAllBytes($path))
        try {
            $image = [Drawing.Image]::FromStream($stream, $false, $true)
            try {
                if ($image.Width -lt 640 -or $image.Height -lt 320 -or $image.Width -gt 4096 -or $image.Height -gt 2048) {
                    throw 'The banner has unexpected dimensions.'
                }
                return (New-Object Drawing.Bitmap($image))
            } finally { $image.Dispose() }
        } finally { $stream.Dispose() }
    } catch { Write-NHLauncherLog ('Banner not shown: ' + $_.Exception.Message) }
    return $null
}

function Get-NHNewestLauncherRoot($View) {
    # The newest of this launcher's package and the installed tracks: the package whose
    # launcher, and so whose artwork, opens next time.
    $newest = $View.State.Code
    $version = Get-NHProductVersion $newest
    foreach ($track in @('stable','beta')) {
        $runtime = $View.State.Runtimes[$track]
        if ($null -eq $runtime) { continue }
        $installed = Get-NHProductVersion $runtime
        if ($installed -gt $version) { $newest = $runtime; $version = $installed }
    }
    return $newest
}

function Update-NHPlayerBanner($View) {
    # After an installation, shows the artwork the window would open with next time.
    # Artwork that is missing or damaged keeps the one shown.
    if (-not $View.PSObject.Properties['Banner'] -or $null -eq $View.Banner) { return }
    try {
        $root = Get-NHNewestLauncherRoot $View
        if ($root -ceq $View.State.Code) { return }
        $image = Read-NHPlayerBanner $root
        if ($null -eq $image) { return }
        $previous = $View.Banner.Tag
        $View.Banner.Tag = $image
        $View.Banner.Invalidate($true) # The status and version labels paint the artwork behind them.
        if ($previous -is [IDisposable]) { $previous.Dispose() }
        Write-NHLauncherLog 'Banner of the installed update shown'
    } catch { Write-NHLauncherLog ('Banner not refreshed: ' + $_.Exception.Message) }
}

function Write-NHPlayerBanner($Banner, $Paint) {
    # The artwork cropped to fill the banner, darkened behind the text, and the gold title.
    try {
        $graphics = $Paint.Graphics
        $graphics.SmoothingMode = 'AntiAlias'
        $graphics.InterpolationMode = 'HighQualityBicubic'
        $width = [single]$Banner.ClientSize.Width
        $height = [single]$Banner.ClientSize.Height
        if ($width -lt 8 -or $height -lt 8) { return }
        $graphics.Clear((Get-NHLookColor 'Panel'))
        $image = $Banner.Tag
        if ($image -is [Drawing.Image]) {
            $scale = [Math]::Max($width / $image.Width, $height / $image.Height)
            $graphics.DrawImage($image, [single](($width - $image.Width * $scale) / 2),
                [single](($height - $image.Height * $scale) / 2), [single]($image.Width * $scale), [single]($image.Height * $scale))
        }
        $shade = New-Object Drawing.RectangleF(0, ($height * 0.55), $width, ($height * 0.45 + 1))
        $brush = New-NHGradient $shade @([Drawing.Color]::FromArgb(0, 13, 10, 8), [Drawing.Color]::FromArgb(190, 13, 10, 8)) @(0, 1) 90
        try { $graphics.FillRectangle($brush, $shade) } finally { $brush.Dispose() }
        $side = New-Object Drawing.RectangleF(0, 0, ($width * 0.66 + 1), $height)
        $brush = New-NHGradient $side @([Drawing.Color]::FromArgb(219, 10, 8, 5), [Drawing.Color]::FromArgb(158, 10, 8, 5),
            [Drawing.Color]::FromArgb(46, 10, 8, 5), [Drawing.Color]::FromArgb(0, 10, 8, 5)) @(0, 0.455, 0.788, 1) 0
        try { $graphics.FillRectangle($brush, $side) } finally { $brush.Dispose() }
        $family = Get-NHLookSerifFamily $true
        if ($null -eq $family) { $family = (New-NHLookFont 'Georgia' 12 'Bold').FontFamily }
        $size = [single][Math]::Min($width / 15.5, $height / 7.6)
        $left = [single]($width * 0.042)
        $top = [single]($height * 0.16)
        $path = New-Object Drawing.Drawing2D.GraphicsPath
        $shadow = New-Object Drawing.Drawing2D.GraphicsPath
        try {
            $format = [Drawing.StringFormat]::GenericTypographic
            $path.AddString('NEW HORIZONS', $family, [int][Drawing.FontStyle]::Bold, $size, (New-Object Drawing.PointF($left, $top)), $format)
            $shadow.AddString('NEW HORIZONS', $family, [int][Drawing.FontStyle]::Bold, $size,
                (New-Object Drawing.PointF(($left + 2), ($top + 3))), $format)
            $dark = New-Object Drawing.SolidBrush([Drawing.Color]::FromArgb(166, 0, 0, 0))
            try { $graphics.FillPath($dark, $shadow) } finally { $dark.Dispose() }
            $ink = $path.GetBounds()
            $gold = New-NHGradient (New-Object Drawing.RectangleF($ink.X, ($ink.Y - 1), $ink.Width, ($ink.Height + 2))) @(
                [Drawing.Color]::FromArgb(255, 241, 176), [Drawing.Color]::FromArgb(240, 196, 92),
                [Drawing.Color]::FromArgb(214, 156, 52), [Drawing.Color]::FromArgb(150, 88, 22)) @(0, 0.45, 0.55, 1) 90
            try { $graphics.FillPath($gold, $path) } finally { $gold.Dispose() }
            $edge = New-Object Drawing.Pen([Drawing.Color]::FromArgb(230, 38, 20, 5), [single]1.2)
            try { $graphics.DrawPath($edge, $path) } finally { $edge.Dispose() }
            # A thin gold rule with a diamond under the title.
            $rule = [single]($ink.Bottom + 14)
            $line = New-Object Drawing.RectangleF($left, ($rule - 1), ($ink.Right - $left + 1), 2)
            $brush = New-NHGradient $line @([Drawing.Color]::FromArgb(0, 204, 168, 97), [Drawing.Color]::FromArgb(217, 204, 168, 97),
                [Drawing.Color]::FromArgb(217, 204, 168, 97), [Drawing.Color]::FromArgb(0, 204, 168, 97)) @(0, 0.15, 0.85, 1) 0
            try {
                $pen = New-Object Drawing.Pen($brush, [single]1)
                try { $graphics.DrawLine($pen, $left, $rule, $ink.Right, $rule) } finally { $pen.Dispose() }
            } finally { $brush.Dispose() }
            $middle = [single](($left + $ink.Right) / 2)
            $diamond = [Drawing.PointF[]]@((New-Object Drawing.PointF($middle, ($rule - 5))), (New-Object Drawing.PointF(($middle + 5), $rule)),
                (New-Object Drawing.PointF($middle, ($rule + 5))), (New-Object Drawing.PointF(($middle - 5), $rule)))
            $fill = New-Object Drawing.SolidBrush((Get-NHLookColor 'Panel'))
            $pen = New-Object Drawing.Pen((Get-NHLookColor 'Title'))
            try { $graphics.FillPolygon($fill, $diamond); $graphics.DrawPolygon($pen, $diamond) } finally { $fill.Dispose(); $pen.Dispose() }
        } finally { $path.Dispose(); $shadow.Dispose() }
    } catch { Write-NHLookFault $_ } # Presentation only: the status text and controls stay usable.
}

function Write-NHPlayerFrame($Form, $Paint) {
    # The thin gold frame of the window and the framed panel of controls.
    try {
        $graphics = $Paint.Graphics
        $layout = $Form.Tag
        if ($null -eq $layout) { return }
        $size = $Form.ClientSize
        $frame = New-Object Drawing.Pen((Get-NHLookColor 'Frame'))
        $dark = New-Object Drawing.Pen([Drawing.Color]::FromArgb(70, 56, 36))
        $fill = New-Object Drawing.SolidBrush((Get-NHLookColor 'Panel'))
        try {
            $graphics.DrawRectangle($frame, 3, 3, ($size.Width - 7), ($size.Height - 7))
            $graphics.DrawRectangle($dark, 5, 5, ($size.Width - 11), ($size.Height - 11))
            $panel = $layout.Panel.Panel
            $graphics.FillRectangle($fill, $panel)
            $graphics.DrawRectangle($frame, $panel.X, $panel.Y, $panel.Width, $panel.Height)
            $graphics.DrawRectangle($dark, ($panel.X + 2), ($panel.Y + 2), ($panel.Width - 4), ($panel.Height - 4))
            $divider = $layout.Panel.Divider
            $graphics.DrawLine($dark, $divider.X, $divider.Y, $divider.X, $divider.Bottom)
        } finally { $frame.Dispose(); $dark.Dispose(); $fill.Dispose() }
    } catch { Write-NHLookFault $_ } # Presentation only.
}

function Get-NHPlayerLayout([single]$Scale) {
    # 96-DPI layout of the Linux window: the banner, then the framed panel of controls.
    # On a short screen the artwork is cropped so the controls stay visible.
    $banner = 352
    try {
        $available = [int]([Windows.Forms.Screen]::PrimaryScreen.WorkingArea.Height / $Scale)
        $banner = [Math]::Max(200, [Math]::Min(352, $available - 240))
    } catch { }
    $top = 7 + $banner + 11
    return [PSCustomObject]@{Banner=$banner; Top=$top; Height=($top + 150 + 14); Panel=[PSCustomObject]@{
        Panel=(New-Object Drawing.Rectangle(20, $top, 680, 150)); Divider=(New-Object Drawing.Rectangle(333, ($top + 16), 1, 118))}}
}

function New-NHPlayerBanner($Form, $Layout, [string]$CodeRoot) {
    $banner = New-Object Windows.Forms.Panel
    $banner.Location = New-Object Drawing.Point(7,7)
    $banner.Size = New-Object Drawing.Size(706,$Layout.Banner)
    $banner.BackColor = Get-NHLookColor 'Panel'
    $banner.AccessibleRole = 'Graphic'
    $banner.AccessibleName = 'New Horizons release artwork'
    try { # Double buffering stops the artwork flickering behind the status text.
        [Windows.Forms.Control].GetProperty('DoubleBuffered', [Reflection.BindingFlags]'Instance,NonPublic').SetValue($banner, $true, $null)
    } catch { }
    $banner.Tag = Read-NHPlayerBanner $CodeRoot
    $banner.add_Paint({ param($sender, $e) Write-NHPlayerBanner $sender $e })
    $banner.add_Disposed({ param($sender, $e) if ($sender.Tag -is [IDisposable]) { $sender.Tag.Dispose() } })
    $Form.Controls.Add($banner)
    return $banner
}

function New-NHPlayerOverlay($Banner, [string]$Text, [int]$X, [int]$Y, [int]$Width, [int]$Height, [single]$Size) {
    # Text over the artwork: a transparent label paints the banner behind it.
    $label = New-NHPlayerLabel $Banner $Text $X $Y $Width $Height
    $label.BackColor = [Drawing.Color]::Transparent
    $label.Font = New-NHLookSerif $Size
    return $label
}

function New-NHPlayerTrack($Form, [string]$Track, [int]$Top) {
    # PowerShell names are case-insensitive: $track would be the [string] parameter $Track.
    $heading = New-NHPlayerLabel $Form 'VERSION TRACK' 354 ($Top + 14) 300 20
    $heading.Font = New-NHLookSerif 9
    $heading.ForeColor = Get-NHLookColor 'Section'
    $heading.BackColor = Get-NHLookColor 'Panel'
    $list = New-Object Windows.Forms.ComboBox
    Set-NHComboLook $list
    $list.Font = New-NHLookSerif 10
    $list.ItemHeight = 24
    $list.AccessibleName = 'Version track'
    $list.Location = New-Object Drawing.Point(354,($Top + 38))
    $list.Size = New-Object Drawing.Size(326,30)
    $null = $list.Items.Add('Stable')
    $null = $list.Items.Add('Beta (experimental, separate saves)')
    $list.SelectedIndex = [int]($Track -ceq 'beta')
    $Form.Controls.Add($list)
    return $list
}

function New-NHPlayerView($Runtimes, [string]$CodeRoot, [string]$Own = 'stable', [string]$Opening = '') {
    # The Linux launcher's window: release artwork with the title, status and version,
    # then a framed panel with Play and its links beside the track and update buttons.
    # Opening is the selected track; Own, the package's, chooses game files for an empty track.
    if ($Opening -cne 'stable' -and $Opening -cne 'beta') { $Opening = $Own }
    Initialize-NHWindowsLook
    $scale = [single]1
    try { $screen = [Drawing.Graphics]::FromHwnd([IntPtr]::Zero); try { $scale = $screen.DpiY / 96 } finally { $screen.Dispose() } } catch { }
    $layout = Get-NHPlayerLayout $scale
    $form = New-Object Windows.Forms.Form
    Start-NHFormLook $form 720 $layout.Height
    $form.Text = 'New Horizons'
    $form.StartPosition = 'CenterScreen'
    $form.FormBorderStyle = 'FixedDialog'
    $form.MaximizeBox = $false
    $form.Tag = $layout
    $form.add_Paint({ param($sender, $e) Write-NHPlayerFrame $sender $e })
    $banner = New-NHPlayerBanner $form $layout $CodeRoot
    $bottom = $layout.Banner
    $dot = New-NHPlayerOverlay $banner '' 30 ($bottom - 74) 14 20 11
    $dot.AccessibleRole = 'None'
    $dot.add_Paint({ param($sender, $e) Write-NHStatusDot $sender $e })
    $status = New-NHPlayerOverlay $banner 'Ready to play.' 52 ($bottom - 146) 400 94 12
    $status.TextAlign = 'BottomLeft'
    $status.AutoEllipsis = $true
    $status.ForeColor = Get-NHLookColor 'Text'
    $version = New-NHPlayerOverlay $banner '' 53 ($bottom - 50) 420 20 9.5
    $bar = New-Object Windows.Forms.ProgressBar
    $bar.Location = New-Object Drawing.Point(55,($bottom - 24))
    $bar.Size = New-Object Drawing.Size(220,10)
    $bar.Style = 'Marquee'
    $bar.MarqueeAnimationSpeed = 30
    $bar.Visible = $false
    $banner.Controls.Add($bar)
    $top = $layout.Top
    $play = New-NHPlayerButton $form 'Play' 40 ($top + 18) 272 60
    Set-NHPlayButtonLook $play
    $notes = New-NHPlayerLink $form "What's new" 28 ($top + 92) 84
    $assets = New-NHPlayerLink $form 'Original game files' 124 ($top + 92) 130
    $discord = New-NHPlayerLink $form 'Discord' 266 ($top + 92) 58
    $discord.AccessibleDescription = 'Join the New Horizons Discord server in your browser'
    $separators = @()
    foreach ($x in @(112, 254)) {
        $separator = New-NHPlayerLabel $form '|' $x ($top + 92) 12 26
        $separator.TextAlign = 'MiddleCenter'
        $separator.ForeColor = Get-NHLookColor 'DisabledText'
        $separator.BackColor = Get-NHLookColor 'Panel'
        $separator.AccessibleRole = 'None'
        $separators += $separator
    }
    Set-NHPlayerLinkRow @($notes, $assets, $discord) $separators 28 322
    $track = New-NHPlayerTrack $form $Opening $top
    $view = [PSCustomObject]@{Form=$form;Banner=$banner;Dot=$dot;Version=$version;Status=$status;Bar=$bar;Track=$track;
        Play=$play;
        Check=(New-NHPlayerButton $form 'Check for updates' 354 ($top + 90) 158);
        Install=(New-NHPlayerButton $form 'Install update' 522 ($top + 90) 158);
        Assets=$assets;
        Notes=$notes;
        Discord=$discord;
        State=[PSCustomObject]@{Runtime=$Runtimes[$Opening];Offer=$null;Busy=$false;ExitCode=0;
            Track=$Opening;Own=$Own;Runtimes=$Runtimes;Code=$CodeRoot;Notes=@{};Checking=$false;PlayRequested=$false;
            CloseRequested=$false;Launches=0}}
    $view.Install.Enabled = $false
    # Tab order follows the reading order: Play, its links, then the track and update buttons.
    $order = 0
    foreach ($control in @($play,$notes,$assets,$discord,$track,$view.Check,$view.Install)) { $control.TabIndex = $order++ }
    Set-NHPlayerTone $view 'ready'
    Update-NHPlayerVersion $view
    Complete-NHFormLook $form
    # Focus Play, as the Linux window shows no selected text field.
    if ($view.Play.Enabled) { $form.ActiveControl = $view.Play }
    return $view
}

function Test-NHLauncherAutoCheck([string]$Track = 'stable') {
    try {
        $local = Get-NHTrackLocalData $Track
        if (-not $local) { $local = $env:LOCALAPPDATA }
        $settings = Join-Path $local 'HeroesIII-NewHorizons\config\settings.json'
        if ([IO.File]::Exists($settings)) {
            Assert-PlainPath $settings
            $info = New-Object IO.FileInfo($settings)
            if ($info.Length -le 1048576) {
                $value = [IO.File]::ReadAllText($settings) | ConvertFrom-Json
                $general = $value.PSObject.Properties['general']
                if ($null -ne $general -and $null -ne $general.Value) {
                    $checks = $general.Value.PSObject.Properties['updateChecks']
                    if ($null -ne $checks -and $checks.Value -is [bool] -and -not $checks.Value) { return $false }
                }
            }
        }
    } catch { } # Optional preference failure does not hide manual update controls.
    return $true
}

function Show-NHPlayerLauncher([string]$Original, [string]$CodeRoot = '') {
    # CodeRoot is this launcher's own package; it differs from Original after a hand-over.
    if (-not $CodeRoot) { $CodeRoot = $Original }
    # Pinning any window of this launcher or of the setup and game it starts pins this EXE.
    $env:NH_LAUNCHER_ENTRY = Join-Path (Split-Path -Parent $Original) 'new-horizons.exe'
    Start-NHLauncherSession $CodeRoot
    # The launcher opens on the track the player last started the game on when this
    # installation has it, else on the track the installation was published on.
    $own = Get-NHPackageChannel $Original
    $runtimes = @{stable=(Get-NHTrackRuntime $Original 'stable'); beta=(Get-NHTrackRuntime $Original 'beta')}
    $plays = { param($track) if ($runtimes[$track]) { 'plays ' + $runtimes[$track] } else { 'not installed' } }
    Write-NHLauncherLog ('Installation ' + $Original + ' (' + $own + ' package); stable ' + (& $plays 'stable') +
        '; beta ' + (& $plays 'beta'))
    $opening = Get-NHOpeningTrack $own $runtimes
    $view = New-NHPlayerView $runtimes $CodeRoot $own $opening
    try {
        $view.Form.add_FormClosing({ param($sender,$event) Request-NHPlayerClose $view $event })
        $view.Play.add_Click({ Request-NHPlayerGame $view })
        $view.Assets.add_Click({ Invoke-NHPlayerGame $view $true })
        $view.Check.add_Click({ Invoke-NHPlayerUpdate $view $Original $false })
        $view.Install.add_Click({ Invoke-NHPlayerUpdate $view $Original $true })
        $view.Notes.add_Click({ Show-NHPlayerNotes $view $Original })
        $view.Discord.add_Click({ Open-NHPlayerDiscord $view })
        $view.Track.add_SelectedIndexChanged({ Set-NHPlayerTrack $view $Original $view.Track.SelectedIndex })
        $view.Form.add_Shown({ if (Test-NHLauncherAutoCheck $opening) { Invoke-NHPlayerUpdate $view $Original $false } })
        $null = $view.Form.ShowDialog()
        Write-NHLauncherLog ('Launcher window closed; exit code ' + $view.State.ExitCode)
        return [int]$view.State.ExitCode
    } finally { $view.Form.Dispose() }
}
