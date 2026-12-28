# SPDX-License-Identifier: GPL-2.0-or-later
# Windows PowerShell 5.1 smoke: which installed launcher opens the window. Starts the
# real Start-New-Horizons.ps1 of synthetic packages with real self-tests and update
# stores. Only the window itself is replaced: it records what it would have opened with.
$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest
$sourceDir = Split-Path -Parent $PSScriptRoot
. (Join-Path $sourceDir 'Portable-Release-Launcher.ps1')
. (Join-Path $sourceDir 'Player-Launcher.ps1')
function Assert-PlainPath([string]$Path) { Assert-UpdatePlainPath $Path }

$failures = 0
function Assert-HandOver([bool]$Condition, [string]$Message) {
    if ($Condition) { Write-Output ('PASS: ' + $Message) }
    else { Write-Output ('FAIL: ' + $Message); $script:failures++ }
}

$recorder = @'

function Show-NHPlayerLauncher([string]$Original, [string]$CodeRoot = '') {
    $runtimes = @{stable=(Get-NHTrackRuntime $Original 'stable'); beta=(Get-NHTrackRuntime $Original 'beta')}
    $versions = @{stable=''; beta=''}
    foreach ($track in @('stable', 'beta')) { if ($runtimes[$track]) { $versions[$track] = Get-NHProductVersionText $runtimes[$track] } }
    $record = [ordered]@{ original = $Original; code = (Get-NHProductVersionText $CodeRoot); stable = $versions.stable
        beta = $versions.beta; opening = (Get-NHOpeningTrack (Get-NHPackageChannel $Original) $runtimes) }
    [IO.File]::WriteAllText($env:NH_HAND_OVER_CAPTURE, ($record | ConvertTo-Json -Compress))
    return 7
}
'@

function New-HandOverPackage([string]$Runtime, [string]$Version, [string]$Channel) {
    foreach ($name in @('new-horizons.exe', 'VCMI_lib.dll', 'config\dirs.json', 'config\filesystem.json',
                        'config\newHorizonsCombat.json', 'config\schemas\newHorizonsCombat.json',
                        'config\newHorizonsMagic.json', 'config\schemas\newHorizonsMagic.json',
                        'Mods\vcmi\mod.json', 'Mods\new-horizons\mod.json', 'Mods\new-horizons\NewHorizons.nhart')) {
        $path = Join-Path $Runtime $name
        $null = [IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($path))
        [IO.File]::WriteAllText($path, 'SYNTHETIC PLACEHOLDER')
    }
    foreach ($script in @(Get-ChildItem -LiteralPath $script:sourceDir -Filter '*.ps1' -File)) {
        [IO.File]::Copy($script.FullName, (Join-Path $Runtime $script.Name))
    }
    [IO.File]::AppendAllText((Join-Path $Runtime 'Player-Launcher.ps1'), $script:recorder)
    [IO.File]::WriteAllText((Join-Path $Runtime 'config\newHorizonsVersion.json'), '{"version":"' + $Version + '"}')
    [IO.File]::WriteAllText((Join-Path $Runtime 'BUILD-IDENTITY.json'), '{"release_channel":"' + $Channel + '"}')
}

function New-HandOverInstallation([string]$Name, [string]$Version, [string]$Channel) {
    $original = Join-Path (Join-Path $script:fixture $Name) 'runtime'
    New-HandOverPackage $original $Version $Channel
    return [PSCustomObject]@{ original = $original; store = (Get-NHUpdateStore $original $true) }
}

function Add-HandOverUpdate($Installation, [string]$Version, [string]$Channel, [string]$Digit) {
    $digest = $Digit * 64
    $runtime = Join-Path $Installation.store ('r\' + $digest.Substring(0, 24) + '\runtime')
    New-HandOverPackage $runtime $Version $Channel
    Set-NHUpdateSelection $Installation.store ([ordered]@{format=1; version=$Version; sha256=$digest}) (Get-NHTrackSelectionName $Channel)
    return $runtime
}

function Invoke-HandOver([string]$Runtime, [string]$Delegated = '') {
    # What the window opened with, or $null when it did not open.
    $capture = Join-Path $script:fixture 'capture.json'
    if ([IO.File]::Exists($capture)) { [IO.File]::Delete($capture) }
    $info = New-Object Diagnostics.ProcessStartInfo
    $info.FileName = Join-Path $PSHOME 'powershell.exe'
    $info.Arguments = '-NoLogo -NoProfile -NonInteractive -ExecutionPolicy Bypass -File "' + (Join-Path $Runtime 'Start-New-Horizons.ps1') + '"'
    $info.WorkingDirectory = $Runtime
    $info.UseShellExecute = $false
    $info.CreateNoWindow = $true
    $info.RedirectStandardOutput = $true
    $info.RedirectStandardError = $true
    foreach ($name in @('NH_LAUNCHER_LOG_SESSION', 'NH_WINDOWS_PORTABLE_UPDATE_CHILD', 'NH_WINDOWS_BOOTSTRAP_ARGUMENTS_V1',
                        'NH_WINDOWS_LAUNCHER_DELEGATED')) { $info.EnvironmentVariables.Remove($name) }
    $info.EnvironmentVariables['NH_WINDOWS_BOOTSTRAP_UI'] = '1'
    $info.EnvironmentVariables['NH_HAND_OVER_CAPTURE'] = $capture
    if ($Delegated) { $info.EnvironmentVariables['NH_WINDOWS_LAUNCHER_DELEGATED'] = $Delegated }
    $process = [Diagnostics.Process]::Start($info)
    try {
        $output = $process.StandardOutput.ReadToEndAsync()
        $errors = $process.StandardError.ReadToEndAsync()
        if (-not $process.WaitForExit(120000)) {
            $process.Kill()
            throw 'The launcher start timed out.'
        }
        $script:lastOutput = 'exit ' + $process.ExitCode + ' ' + $output.Result + $errors.Result
        if (-not [IO.File]::Exists($capture)) { return $null }
        if ($process.ExitCode -ne 7) { throw ('The window exit code was lost: ' + $script:lastOutput) }
        return [IO.File]::ReadAllText($capture) | ConvertFrom-Json
    } finally { $process.Dispose() }
}

function Test-EntryPrograms {
    # An installation whose entry programs are older than its update's, with the entry
    # running as it is in a real start. A copy of cmd.exe waiting for input stands in for it.
    $installation = New-HandOverInstallation 'e' '0.96.0' 'stable'
    $folder = [IO.Path]::GetDirectoryName($installation.original)
    $entry = Join-Path $folder 'new-horizons.exe'
    $setup = Join-Path $folder 'Setup.exe'
    [IO.File]::Copy((Join-Path ([Environment]::SystemDirectory) 'cmd.exe'), $entry)
    [IO.File]::WriteAllText($setup, 'old setup')
    $before = (Get-FileHash -LiteralPath $entry -Algorithm SHA256).Hash
    $runtime = Add-HandOverUpdate $installation '0.97.0' 'stable' 'f'
    $package = [IO.Path]::GetDirectoryName($runtime)
    [IO.File]::WriteAllText((Join-Path $package 'new-horizons.exe'), 'new entry')
    [IO.File]::WriteAllText((Join-Path $package 'Setup.exe'), 'new setup')
    $manifest = Join-Path $runtime 'SHA256SUMS.txt'
    $lines = @(foreach ($name in @('new-horizons.exe', 'Setup.exe')) {
        (Get-FileHash -LiteralPath (Join-Path $package $name) -Algorithm SHA256).Hash.ToLowerInvariant() + '  ' + $name })

    [IO.File]::WriteAllText($manifest, (('0' * 64) + "  new-horizons.exe`n" + ('0' * 64) + "  Setup.exe`n"))
    Assert-Opened (Invoke-HandOver $installation.original) $installation '0.97.0' '0.97.0' '' 'programs that differ from the manifest do not stop the launcher'
    Assert-HandOver ((Get-FileHash -LiteralPath $entry -Algorithm SHA256).Hash -ceq $before -and
        [IO.File]::ReadAllText($setup) -ceq 'old setup') 'programs that differ from the manifest are not installed'
    [IO.File]::WriteAllText($manifest, (($lines -join "`n") + "`n"))

    $info = New-Object Diagnostics.ProcessStartInfo
    $info.FileName = $entry
    $info.Arguments = '/d /q'
    $info.UseShellExecute = $false
    $info.CreateNoWindow = $true
    $info.RedirectStandardInput = $true
    $running = [Diagnostics.Process]::Start($info)
    $held = [IO.File]::Open($setup, [IO.FileMode]::Open, [IO.FileAccess]::Read, [IO.FileShare]::Read)
    try {
        Assert-Opened (Invoke-HandOver $installation.original) $installation '0.97.0' '0.97.0' '' 'the updated launcher opens while the entry program runs'
        Assert-HandOver (-not $running.HasExited) 'the old entry program keeps running'
        Assert-HandOver ([IO.File]::ReadAllText($entry) -ceq 'new entry') 'the running entry program is replaced'
        Assert-HandOver (@([IO.Directory]::GetFiles($folder, 'new-horizons.exe.nh-old-*')).Count -eq 1) 'the running one waits beside it for removal'
        Assert-HandOver ([IO.File]::ReadAllText($setup) -ceq 'old setup') 'a locked Setup.exe is kept'
    } finally {
        $held.Dispose()
        if (-not $running.HasExited) { $running.Kill() }
        $null = $running.WaitForExit(5000)
        $running.Dispose()
    }
    Assert-Opened (Invoke-HandOver $installation.original) $installation '0.97.0' '0.97.0' '' 'the next start opens the same launcher'
    Assert-HandOver ([IO.File]::ReadAllText($setup) -ceq 'new setup') 'the next start replaces Setup.exe'
    Assert-HandOver ([IO.File]::ReadAllText($entry) -ceq 'new entry') 'an identical entry program stays'
    Assert-HandOver (@([IO.Directory]::GetFiles($folder)).Count -eq 2) 'no old or staged program is left'
    $written = [IO.File]::ReadAllText((Get-NHLauncherLogPath))
    Assert-HandOver (-not $written.Contains('Explorer was not told') -and -not $written.Contains('programs were not checked')) 'the log has no icon or check failure'
}

function Test-HandOverRefused([string]$Runtime, [string]$Delegated) {
    # In this process: a refused start opens a message box, which nobody can close here.
    try { $null = Resolve-NHLauncherOriginal $Runtime $Delegated; return $false } catch { return $true }
}

function Assert-Opened($Opened, $Installation, [string]$Code, [string]$Stable, [string]$Beta, [string]$Message) {
    $found = 'not opened: ' + $script:lastOutput
    if ($null -ne $Opened) { $found = $Opened | ConvertTo-Json -Compress }
    Assert-HandOver ($null -ne $Opened -and $Opened.original -ieq $Installation.original -and $Opened.code -ceq $Code -and
        $Opened.stable -ceq $Stable -and $Opened.beta -ceq $Beta) ($Message + ' [' + $found + ']')
}

$savedLocal = $env:LOCALAPPDATA
$lastOutput = ''
# Short names: the packages sit deep below the temporary folder.
$fixture = Join-Path ([IO.Path]::GetTempPath()) ('NHo-' + [Guid]::NewGuid().ToString('N').Substring(0, 8))
$null = [IO.Directory]::CreateDirectory($fixture)
try {
    $fixture = Get-NHCanonicalUpdateDirectory $fixture
    $env:LOCALAPPDATA = Join-Path $fixture 'ld'
    $null = [IO.Directory]::CreateDirectory($env:LOCALAPPDATA)
    $log = Get-NHLauncherLogPath

    $betaPackage = New-HandOverInstallation 'b' '0.94.0-beta.27' 'beta'
    Assert-Opened (Invoke-HandOver $betaPackage.original) $betaPackage '0.94.0-beta.27' '' '0.94.0-beta.27' 'a lone package keeps its launcher'
    $newerBeta = Add-HandOverUpdate $betaPackage '0.94.0-beta.28' 'beta' 'b'
    $newerStable = Add-HandOverUpdate $betaPackage '0.94.4' 'stable' 'c'
    Save-NHRememberedTrack 'stable'
    $opened = Invoke-HandOver $betaPackage.original
    Assert-Opened $opened $betaPackage '0.94.4' '0.94.4' '0.94.0-beta.28' 'a beta package opens the newer stable launcher'
    Assert-HandOver ($null -ne $opened -and $opened.opening -ceq 'stable') 'the window opens on the remembered track after the hand-over'
    Assert-HandOver ([IO.File]::ReadAllText($log).Contains('Handing over to the launcher of the selected stable update 0.94.4')) 'the log names the hand-over'
    # An original with the old rule reaches its own track first; that launcher looks again.
    Assert-Opened (Invoke-HandOver $newerBeta $betaPackage.original) $betaPackage '0.94.4' '0.94.4' '0.94.0-beta.28' 'a handed-over beta launcher passes on to the newer stable'

    # The stable launcher as released up to 0.94.3 does not know the other-track self-test.
    $operation = Join-Path $newerStable 'Player-Launcher-Operation.ps1'
    $current = [IO.File]::ReadAllText($operation)
    [IO.File]::WriteAllText($operation, $current.Replace(",'OtherTrackSelfTest')", ')'))
    Assert-Opened (Invoke-HandOver $betaPackage.original) $betaPackage '0.94.0-beta.28' '0.94.4' '0.94.0-beta.28' 'an older kind of stable launcher is passed over for the beta one'
    [IO.File]::WriteAllText($operation, 'exit 3')
    Assert-Opened (Invoke-HandOver $newerBeta $betaPackage.original) $betaPackage '0.94.0-beta.28' '0.94.4' '0.94.0-beta.28' 'a stable launcher that fails its self-test is not used'
    [IO.File]::WriteAllText($operation, $current)

    # A linked runtime is no selected update, for the sender and for the receiver.
    $moved = Join-Path $fixture 'moved'
    [IO.Directory]::Move($newerStable, $moved)
    $null = New-Item -ItemType Junction -Path $newerStable -Target $moved
    try {
        Assert-Opened (Invoke-HandOver $betaPackage.original) $betaPackage '0.94.0-beta.28' '' '0.94.0-beta.28' 'a linked stable runtime is ignored'
        Assert-HandOver (Test-HandOverRefused $newerStable $betaPackage.original) 'a linked runtime refuses to take over'
    } finally { [IO.Directory]::Delete($newerStable) }
    Assert-HandOver (Test-HandOverRefused $moved $betaPackage.original) 'a launcher outside the store refuses to take over'
    [IO.Directory]::Move($moved, $newerStable)
    Assert-HandOver (-not (Test-HandOverRefused $newerStable $betaPackage.original)) 'the restored stable runtime is accepted again'

    $stablePackage = New-HandOverInstallation 's' '0.94.3' 'stable'
    $null = Add-HandOverUpdate $stablePackage '0.94.0-beta.26' 'beta' 'd'
    Assert-Opened (Invoke-HandOver $stablePackage.original) $stablePackage '0.94.3' '0.94.3' '0.94.0-beta.26' 'an older beta launcher never takes over a stable package'
    $null = Add-HandOverUpdate $stablePackage '0.95.0-beta.1' 'beta' 'e'
    Assert-Opened (Invoke-HandOver $stablePackage.original) $stablePackage '0.95.0-beta.1' '0.94.3' '0.95.0-beta.1' 'a stable package opens the newer beta launcher'

    Test-EntryPrograms
} catch {
    Write-Output ('FAIL: the hand-over smoke threw: ' + $_.Exception.Message + ' ' + $_.InvocationInfo.PositionMessage)
    $failures++
} finally {
    $env:LOCALAPPDATA = $savedLocal
    Remove-Item -LiteralPath $fixture -Recurse -Force -ErrorAction SilentlyContinue
}
if ($failures -ne 0) { exit 1 }
exit 0
