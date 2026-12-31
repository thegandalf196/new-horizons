# Heroes III: New Horizons - isolated Windows asset setup and player launch
# SPDX-License-Identifier: GPL-2.0-or-later
# Windows PowerShell 5.1. Keep this script ASCII (or use UTF-8 with BOM).
[CmdletBinding()]
param(
    [string]$AssetsPath,
    [switch]$SelectAssets,
    [switch]$SetupOnly
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
$profileRoot = $null
$stage = $null
$lock = $null
$launchExitCode = 0
. (Join-Path $PSScriptRoot 'Launch-Process.ps1')
. (Join-Path $PSScriptRoot 'Setup-Progress.ps1')
. (Join-Path $PSScriptRoot 'Complete-Assets.ps1')
. (Join-Path $PSScriptRoot 'Track-Data.ps1')
if ($SetupOnly) { $script:NHLook['IconFile'] = Join-Path (Split-Path -Parent $PSScriptRoot) 'Setup.exe' }
$importProgress = $null

function Test-ReportableGameExit {
    param([int]$ExitCode, [bool]$ForwardedStop = $false)
    if ($ForwardedStop) { return $false }
    # Keep the signed Process.ExitCode and the actual child handling unchanged.
    $status = [BitConverter]::ToUInt32([BitConverter]::GetBytes($ExitCode), 0)
    # CRT abort/terminate commonly exits 3. This is unexpected/unclean exit
    # evidence, not proof of a crash; no ordinary client path currently uses 3.
    $reportable = @(3L, 3221225477L, 3221225501L, 3221225620L, 3221225621L, 3221225725L, 3221226505L, 1073741845L)
    return $reportable -contains [long]$status
}

function Assert-PlainPath([string]$Path) {
    # Reject existing junctions/symlinks, including ancestors. Never traverse them.
    $cursor = [IO.Path]::GetFullPath($Path)
    while ($cursor) {
        if (Test-Path -LiteralPath $cursor) {
            $item = Get-Item -LiteralPath $cursor -Force
            if (($item.Attributes -band [IO.FileAttributes]::ReparsePoint) -ne 0) {
                throw "Linked folders/files are not supported: $cursor. Choose an ordinary local folder."
            }
        }
        $cursor = [IO.Path]::GetDirectoryName($cursor)
    }
}

function Get-SafeChildPath([string]$Root, [string]$Relative) {
    if ([string]::IsNullOrWhiteSpace($Relative) -or [IO.Path]::IsPathRooted($Relative) -or
        $Relative.Contains(':') -or (($Relative -split '[\\/]') -contains '..')) {
        throw 'Invalid relative asset path. Select the Complete installation again.'
    }
    $prefix = [IO.Path]::GetFullPath($Root).TrimEnd('\') + '\'
    $result = [IO.Path]::GetFullPath([IO.Path]::Combine($Root, $Relative))
    if (-not $result.StartsWith($prefix, [StringComparison]::OrdinalIgnoreCase)) {
        throw 'Asset path escapes its content folder.'
    }
    # VCMIDirsWIN32 and Windows PowerShell 5.1 are not a long-path contract.
    if ($result.Length -ge 260) {
        throw "Path is too long: $result. Use a shorter local installation/profile path."
    }
    return $result
}

function Assert-CompleteLayout([string]$Root) {
    Assert-PlainPath $Root
    foreach ($folder in @('Data', 'Maps', 'Mp3')) {
        $path = Get-SafeChildPath $Root $folder
        Assert-PlainPath $path
        if (-not (Test-Path -LiteralPath $path -PathType Container)) {
            throw "Missing $folder folder in $Root. Select the installed Heroes III Complete folder, or its Data subfolder, not a ZIP or a GOG installer."
        }
    }
    # These are VCMI's SoD/base and Armageddon's Blade archive names.
    foreach ($archive in @('Data\H3bitmap.lod', 'Data\H3sprite.lod', 'Data\H3ab_bmp.lod', 'Data\H3ab_spr.lod')) {
        $path = Get-SafeChildPath $Root $archive
        Assert-PlainPath $path
        if (-not (Test-Path -LiteralPath $path -PathType Leaf) -or (Get-Item -LiteralPath $path).Length -eq 0) {
            throw "Missing or empty Complete archive: $archive. Supply an intact, unmodified Complete installation. Heroes III HD Edition is unsupported."
        }
    }
}

function Get-AssetInventory([string]$Root) {
    Assert-CompleteLayout $Root
    $prefix = [IO.Path]::GetFullPath($Root).TrimEnd('\') + '\'
    $pending = New-Object 'System.Collections.Generic.Stack[string]'
    foreach ($folder in @('Data', 'Maps', 'Mp3')) {
        $pending.Push((Get-SafeChildPath $Root $folder))
    }
    while ($pending.Count -gt 0) {
        foreach ($item in @(Get-ChildItem -LiteralPath ($pending.Pop()) -Force)) {
            if (($item.Attributes -band [IO.FileAttributes]::ReparsePoint) -ne 0) {
                throw "Linked asset is unsupported: $($item.FullName). Original folders are only read, never linked or changed."
            }
            if ($item.PSIsContainer) {
                $pending.Push($item.FullName)
            } else {
                $relative = $item.FullName.Substring($prefix.Length)
                $null = Get-SafeChildPath $Root $relative
                [PSCustomObject]@{ path = $relative; length = [long]$item.Length }
            }
        }
    }
}

function Assert-ReadyContent([string]$Root) {
    Assert-CompleteLayout $Root
    $marker = Get-SafeChildPath $Root '.nh-assets.json'
    Assert-PlainPath $marker
    if (-not (Test-Path -LiteralPath $marker -PathType Leaf)) {
        throw 'No completed import record. Reselect your Complete folder to make a verified private copy.'
    }
    $manifest = [IO.File]::ReadAllText($marker, [Text.Encoding]::UTF8) | ConvertFrom-Json
    if ($manifest.format -ne 1 -or $manifest.product -ne 'HeroesIII-NewHorizons' -or $manifest.complete -ne $true) {
        throw 'Invalid import record. Reselect your Complete folder.'
    }
    $files = @($manifest.files)
    if ($files.Count -lt 4) { throw 'Incomplete import record. Reselect your Complete folder.' }
    foreach ($file in $files) {
        if (($file.path -split '[\\/]')[0] -notin @('Data', 'Maps', 'Mp3')) {
            throw 'Unexpected import record path. Reselect your Complete folder.'
        }
        $path = Get-SafeChildPath $Root $file.path
        Assert-PlainPath $path
        if (-not (Test-Path -LiteralPath $path -PathType Leaf) -or (Get-Item -LiteralPath $path).Length -ne $file.length) {
            throw "Imported file missing or changed in size: $($file.path). Reselect your Complete folder."
        }
    }
    # Full hashes are verified during import. Launch checks the manifest and sizes,
    # not multi-gigabyte hashes on every play. Extra generated maps are allowed.
}

function Set-ManagedPreset([string]$PackageRoot, [string]$ProfileRoot) {
    # Mounting a root module does not activate it. Own only the fixed preset;
    # ordinary settings and saves remain untouched. Caller holds the profile lock.
    $mods = @('vcmi', 'core')
    if (Test-Path -LiteralPath (Join-Path $PackageRoot 'Mods/new-horizons/mod.json') -PathType Leaf) {
        foreach ($required in @('config/newHorizonsCombat.json', 'config/schemas/newHorizonsCombat.json',
                               'config/newHorizonsMagic.json', 'config/schemas/newHorizonsMagic.json')) {
            if (-not (Test-Path -LiteralPath (Join-Path $PackageRoot $required) -PathType Leaf)) {
                throw "Incomplete curated package: missing $required. Re-extract the matching full ZIP."
            }
        }
        $mods += 'new-horizons'
    }
    $directory = Join-Path $ProfileRoot 'config'
    Assert-PlainPath $directory
    $path = Join-Path $directory 'modSettings.json'
    Assert-PlainPath $path
    $temporary = Join-Path $directory ('.nh-mod-preset-' + [Guid]::NewGuid().ToString('N'))
    $preset = [ordered]@{ activePreset = 'default'; presets = @{ default = @{ mods = $mods; settings = @{} } } }
    try {
        [IO.File]::WriteAllText($temporary, ($preset | ConvertTo-Json -Depth 6), (New-Object Text.UTF8Encoding $false))
        if ([IO.File]::Exists($path)) {
            [IO.File]::Replace($temporary, $path, [NullString]::Value)
        } else {
            [IO.File]::Move($temporary, $path)
        }
    } finally {
        if ([IO.File]::Exists($temporary)) { [IO.File]::Delete($temporary) }
    }
}

function Select-CompleteFolder {
    Initialize-NHWindowsLook
    $dialog = New-Object System.Windows.Forms.FolderBrowserDialog
    $dialog.Description = 'Select your installed, legitimate Heroes III Complete folder (containing Data, Maps and Mp3), or its Data folder. Files will be copied, not modified.'
    $dialog.ShowNewFolderButton = $false
    $owner = New-NHDialogOwner 'New Horizons setup'
    try {
        if ($dialog.ShowDialog($owner) -eq [System.Windows.Forms.DialogResult]::OK) {
            return $dialog.SelectedPath
        }
        return $null
    } finally {
        $dialog.Dispose()
        if ($null -ne $owner) { $owner.Dispose() }
    }
}

try {
    $argumentEnvelope = $env:NH_WINDOWS_BOOTSTRAP_ARGUMENTS_V1
    $gameArguments = @(Read-BootstrapArguments)
    $packageRoot = [IO.Path]::GetFullPath($PSScriptRoot)
    $portableChild = $env:NH_WINDOWS_PORTABLE_UPDATE_CHILD -ceq $packageRoot
    $env:NH_WINDOWS_PORTABLE_UPDATE_CHILD = $null
    # Set only while an original launcher hands its window over to this copy.
    $delegatedOriginal = $env:NH_WINDOWS_LAUNCHER_DELEGATED
    $env:NH_WINDOWS_LAUNCHER_DELEGATED = $null
    if ($portableChild) {
        # Launchers older than the hand-over run only this script from an update.
        $originalUpgrade = Join-Path $packageRoot 'Update-NHOriginalLauncher.ps1'
        try {
            if ([IO.File]::Exists($originalUpgrade)) {
                . $originalUpgrade
                Update-NHOriginalLauncher $packageRoot
            }
        } catch { [Console]::Error.WriteLine('New Horizons: The launcher upgrade was skipped: ' + $_.Exception.Message) }
    }
    if (-not $portableChild) {
        $updateLauncher = Join-Path $packageRoot 'Portable-Release-Launcher.ps1'
        if (Test-Path -LiteralPath $updateLauncher -PathType Leaf) {
            Assert-PlainPath $updateLauncher
            . $updateLauncher
            if ($env:NH_WINDOWS_BOOTSTRAP_UI -eq '1' -and $gameArguments.Count -eq 0 -and
                -not $SetupOnly -and -not $SelectAssets -and -not $AssetsPath) {
                # The session log starts before a hand-over and records its self-test.
                . (Join-Path $packageRoot 'Player-Launcher-Log.ps1')
                Start-NHLauncherSession $packageRoot
                $launcherOriginal = Resolve-NHLauncherOriginal $packageRoot $delegatedOriginal
                # Run the self-tested launcher of the newest selected update in this same
                # owned process. A handed-over launcher looks again, because an older
                # original knows only its own track; each step must be strictly newer.
                $newerLauncher = Get-NHNewerLauncher $launcherOriginal $packageRoot
                if ($newerLauncher) {
                    $env:NH_WINDOWS_LAUNCHER_DELEGATED = $launcherOriginal
                    & $newerLauncher
                    exit $LASTEXITCODE
                }
                if ($launcherOriginal -ine $packageRoot) {
                    # The newest launcher also brings the installation's own programs up to date.
                    try {
                        . (Join-Path $packageRoot 'Update-NHOriginalLauncher.ps1')
                        Update-NHEntryPrograms $launcherOriginal $packageRoot
                    } catch { Write-UpdateLog 'The installed programs were not checked' $_ }
                }
                $playerLauncher = Join-Path $packageRoot 'Player-Launcher.ps1'
                Assert-PlainPath $playerLauncher
                . $playerLauncher
                exit (Show-NHPlayerLauncher $launcherOriginal $packageRoot)
            }
            $selectedRelease = Select-NHPortableRelease $packageRoot $false
            # A beta package plays its own track with the beta saves and settings.
            if ((Get-NHPackageChannel $packageRoot) -ceq 'beta') { $env:LOCALAPPDATA = Get-NHTrackLocalData 'beta' }
            if ($selectedRelease.runtime -cne $packageRoot) {
                $env:NH_WINDOWS_PORTABLE_UPDATE_CHILD = $selectedRelease.runtime
                $env:NH_WINDOWS_BOOTSTRAP_ARGUMENTS_V1 = $argumentEnvelope
                & (Join-Path $selectedRelease.runtime 'Start-New-Horizons.ps1') @PSBoundParameters
                exit $LASTEXITCODE
            }
        }
    }
    $clientName = 'new-horizons.exe'
    $identityPath = Join-Path $packageRoot 'BUILD-IDENTITY.json'
    if (Test-Path -LiteralPath $identityPath -PathType Leaf) {
        $identity = [IO.File]::ReadAllText($identityPath, [Text.Encoding]::UTF8) | ConvertFrom-Json
        $names = @($identity.PSObject.Properties.Name)
        if ($names -contains 'client_executable' -and $identity.client_executable -eq 'VCMI_client.exe') {
            if ($names -notcontains 'legacy_client_source_commit' -or $names -notcontains 'source_commit' -or
                $identity.source_commit -notmatch '^[0-9a-f]{40}$' -or
                $identity.legacy_client_source_commit -ne $identity.source_commit) {
                throw 'Legacy client requires an explicit matching frozen source identity.'
            }
            $clientName = 'VCMI_client.exe'
        }
    }
    $client = Join-Path $packageRoot $clientName
    foreach ($required in @($clientName, 'VCMI_lib.dll', 'config\dirs.json', 'config\filesystem.json')) {
        if (-not (Test-Path -LiteralPath (Join-Path $packageRoot $required) -PathType Leaf)) {
            throw "Incomplete download/extraction: missing $required. Extract the entire New Horizons Windows ZIP, then open new-horizons.exe at its root."
        }
    }
    if ($gameArguments.Count -eq 1 -and $gameArguments[0] -in @('--help', '-h', '--version', '-v')) {
        exit (Invoke-NativeClient $client $packageRoot $gameArguments)
    }
    $localData = [Environment]::GetEnvironmentVariable('LOCALAPPDATA', 'Process')
    if ([string]::IsNullOrWhiteSpace($localData) -or -not [IO.Path]::IsPathRooted($localData)) {
        throw 'LOCALAPPDATA is unavailable. Run as your normal Windows user; do not run as administrator.'
    }
    Copy-NHStableSavesToBeta $localData
    $profileRoot = [IO.Path]::GetFullPath((Join-Path $localData 'HeroesIII-NewHorizons'))
    $content = Join-Path $profileRoot 'content'
    # Refuse mismatched profiles rather than silently writing one and launching another.
    $dirs = [IO.File]::ReadAllText((Join-Path $packageRoot 'config\dirs.json'), [Text.Encoding]::UTF8) | ConvertFrom-Json
    $expected = @{
        userDataPath = 'content'; userConfigPath = 'config'; userCachePath = 'cache'
        userLogsPath = 'logs'
    }
    $saveRoot = Get-SafeChildPath $localData 'new-horizons'
    $savePath = Get-SafeChildPath $saveRoot 'Saves'
    if ($dirs.userSavePath -cne '%LOCALAPPDATA%\new-horizons\Saves') {
        throw 'Unexpected userSavePath in config\dirs.json. Restore that file from this release.'
    }
    Assert-PlainPath $saveRoot
    Assert-PlainPath $savePath
    foreach ($directory in @($saveRoot, $savePath)) {
        if ((Test-Path -LiteralPath $directory) -and -not (Test-Path -LiteralPath $directory -PathType Container)) {
            throw 'New Horizons save path must be an ordinary directory.'
        }
    }
    foreach ($key in $expected.Keys) {
        $value = '%LOCALAPPDATA%\HeroesIII-NewHorizons\' + $expected[$key]
        if ($dirs.$key -cne $value) {
            throw "Unexpected $key in config\dirs.json. Restore that file from this release; setup will not overwrite a custom profile."
        }
        $path = Get-SafeChildPath $profileRoot $expected[$key]
        Assert-PlainPath $path
    }
    Assert-PlainPath $profileRoot
    $null = [IO.Directory]::CreateDirectory($profileRoot)
    $lockPath = Join-Path $profileRoot '.setup.lock'
    Assert-PlainPath $lockPath
    try {
        $lock = [IO.File]::Open($lockPath, [IO.FileMode]::OpenOrCreate, [IO.FileAccess]::ReadWrite, [IO.FileShare]::None)
    } catch {
        throw "NH profile is busy or not writable: $profileRoot. Close other New Horizons sessions, check free space and your user-folder permissions, then retry without elevation."
    }
    foreach ($folder in @('config', 'cache', 'logs')) {
        $null = [IO.Directory]::CreateDirectory((Join-Path $profileRoot $folder))
    }
    $null = [IO.Directory]::CreateDirectory($savePath)
    $savePath = Resolve-NHSaveFolder $localData $savePath (Join-Path $profileRoot 'logs\save-folder.log')

    $ready = $false
    try {
        Assert-ReadyContent $content
        $ready = $true
    } catch {
        Write-Host ('Asset setup needed: ' + $_.Exception.Message)
    }
    if (-not $ready -or $SelectAssets -or -not [string]::IsNullOrWhiteSpace($AssetsPath)) {
        Write-Host 'First import needs space for a full copy of Data, Maps and Mp3.'
        Write-Host 'Reselection needs another full copy; the last-good copy and Saves are retained.'
        $source = $AssetsPath
        if ([string]::IsNullOrWhiteSpace($source)) { $source = Select-CompleteFolder }
        if ([string]::IsNullOrWhiteSpace($source)) {
            Write-Host 'Setup cancelled. Existing content and saves were not replaced. No game was started.'
            exit 0
        }
        $source = Resolve-CompleteAssetRoot $source
        $sourcePrefix = $source.TrimEnd('\') + '\'
        $profilePrefix = $profileRoot.TrimEnd('\') + '\'
        if ($profilePrefix.StartsWith($sourcePrefix, [StringComparison]::OrdinalIgnoreCase) -or
            $sourcePrefix.StartsWith($profilePrefix, [StringComparison]::OrdinalIgnoreCase)) {
            throw 'Choose the original Complete installation outside the NH profile, not the NH content folder or its parent.'
        }
        $inventory = @(Get-AssetInventory $source)
        if (@($inventory | Where-Object { $_.path -like 'Maps\*.h3m' }).Count -eq 0 -or
            @($inventory | Where-Object { $_.path -like 'Mp3\*.mp3' }).Count -eq 0) {
            throw 'Complete installation needs Maps (.h3m) and music (.mp3). Restore missing original files before importing.'
        }
        $bytes = ($inventory | Measure-Object -Property length -Sum).Sum
        Write-Host ('Importing {0} files ({1:N2} GiB); copying and verifying may take several minutes.' -f $inventory.Count, ($bytes / 1GB))
        $drive = New-Object IO.DriveInfo ([IO.Path]::GetPathRoot($profileRoot))
        if ($drive.AvailableFreeSpace -lt ($bytes + 64MB)) {
            throw 'Not enough free space for a staged asset copy plus working space. Free space on the NH profile drive and retry; existing content is unchanged.'
        }
        $stage = Join-Path $profileRoot ('.import-' + [Guid]::NewGuid().ToString('N'))
        $null = [IO.Directory]::CreateDirectory($stage)
        foreach ($folder in @('Data', 'Maps', 'Mp3')) {
            $null = [IO.Directory]::CreateDirectory((Join-Path $stage $folder))
        }
        $completed = 0
        $copiedBytes = 0L
        $importProgress = Show-AssetImportProgress $inventory.Count $bytes
        foreach ($file in $inventory) {
            $from = Get-SafeChildPath $source $file.path
            $to = Get-SafeChildPath $stage $file.path
            Assert-PlainPath $from
            $null = [IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($to))
            Update-AssetImportProgress $importProgress $completed $copiedBytes ('Copying and verifying ' + $file.path)
            [IO.File]::Copy($from, $to, $false)
            if ((Get-Item -LiteralPath $from).Length -ne $file.length -or
                (Get-Item -LiteralPath $to).Length -ne $file.length -or
                (Get-FileHash -LiteralPath $from -Algorithm SHA256).Hash -ne (Get-FileHash -LiteralPath $to -Algorithm SHA256).Hash) {
                throw "Copy verification failed for $($file.path). Stop other programs modifying the source, check the disk, then retry."
            }
            $completed++
            $copiedBytes += $file.length
            Update-AssetImportProgress $importProgress $completed $copiedBytes 'Copying and verifying assets'
            Write-Progress -Activity 'Copying and verifying Complete assets' -Status "$completed / $($inventory.Count)" -PercentComplete (100 * $completed / $inventory.Count)
        }
        Write-Progress -Activity 'Copying and verifying Complete assets' -Completed
        Update-AssetImportProgress $importProgress $completed $copiedBytes 'Validating and activating verified content'
        Assert-CompleteLayout $stage
        $manifest = [ordered]@{ format = 1; product = 'HeroesIII-NewHorizons'; complete = $true; files = $inventory }
        $json = $manifest | ConvertTo-Json -Depth 5
        [IO.File]::WriteAllText((Join-Path $stage '.nh-assets.json'), $json, (New-Object Text.UTF8Encoding $false))
        Assert-ReadyContent $stage

        # Rename only after successful copy AND validation. Never merge into live content.
        $backup = $null
        if (Test-Path -LiteralPath $content) {
            Assert-PlainPath $content
            $backup = Join-Path $profileRoot ('content.previous-' + [Guid]::NewGuid().ToString('N'))
            [IO.Directory]::Move($content, $backup)
        }
        try {
            [IO.Directory]::Move($stage, $content)
            $stage = $null
        } catch {
            $activationError = $_.Exception.Message
            if ($backup) {
                try { [IO.Directory]::Move($backup, $content) }
                catch { throw "Activation failed ($activationError). Previous content is safe at $backup; restore it to content while the game is closed. Saves were not moved." }
            }
            throw "Could not activate the verified copy: $activationError. Existing content was restored; close the game and retry."
        }
        if ($backup) { Write-Host "Previous content retained at: $backup" }
    }
    Assert-ReadyContent $content
    Set-ManagedPreset $packageRoot $profileRoot
    if ($SetupOnly) {
        Write-Host 'Verified private assets are ready. No game was started.'
        exit 0
    }
    Write-Host "Starting New Horizons. Saves: $savePath; logs: $profileRoot\logs"
    # No shell-evaluated selected path and no administrator verb. Hold profile lock until exit.
    $reportRoot = Join-Path $profileRoot 'logs\crash-reports'
    if (Test-Path -LiteralPath $reportRoot) {
        $retained = Get-ChildItem -LiteralPath $reportRoot -Directory | Where-Object {
            $_.Name -match '^run-[0-9a-f]{32}$' -and
            (Test-Path -LiteralPath (Join-Path $_.FullName 'pending'))
        } | Select-Object -First 1
        if ($retained) {
            Close-AssetImportProgress $importProgress
            $importProgress = $null
            try {
                $null = Invoke-NativeClient $client $packageRoot @('--nointro', '--report-bug', 'pending')
            } catch {
                [Console]::Error.WriteLine('A retained report could not open; evidence remains in the logs folder.')
            }
        }
    }
    $crashSession = Join-Path $profileRoot ('logs\crash-reports\run-' + [Guid]::NewGuid().ToString('N'))
    if (Test-Path -LiteralPath $crashSession) { throw 'The assigned crash session already exists.' }
    $previousCrashSession = $env:NH_CRASH_SESSION_DIR
    $env:NH_CRASH_SESSION_DIR = $crashSession
    try {
        $startupProgress = Show-GameStartupProgress $importProgress $gameArguments
        $importProgress = $null
        $launchExitCode = Invoke-NativeClient $client $packageRoot $gameArguments $startupProgress
    } finally {
        $env:NH_CRASH_SESSION_DIR = $previousCrashSession
    }
    try { Complete-NativeClientSession $crashSession $launchExitCode } catch {
        [Console]::Error.WriteLine('Session disposition could not be recorded; retained evidence is unchanged.')
    }
    if ((Test-ReportableGameExit -ExitCode $launchExitCode) -and (Test-Path -LiteralPath (Join-Path $crashSession 'pending'))) {
        try {
            # Keep the profile lock and matching package alive until form closes.
            # The session path is quoted as one argument; no shell evaluation.
            $null = Invoke-NativeClient $client $packageRoot @('--nointro', '--report-bug', $crashSession)
        } catch {
            [Console]::Error.WriteLine('The report form could not open; crash evidence remains in the logs folder.')
        }
    }
    if ($launchExitCode -ne 0) {
        [Console]::Error.WriteLine("$clientName exited with code $launchExitCode. Check $profileRoot\logs.")
    }
} catch {
    [Console]::Error.WriteLine('New Horizons: ' + $_.Exception.Message)
    [Console]::Error.WriteLine('Setup failures prevent launch. Check free space/permissions and README-New-Horizons.txt. Do not use administrator mode.')
    if ($env:NH_WINDOWS_BOOTSTRAP_UI -eq '1') {
        Initialize-NHWindowsLook
        $owner = New-NHDialogOwner 'New Horizons setup'
        try { $null = [Windows.Forms.MessageBox]::Show([Windows.Forms.IWin32Window]$owner, $_.Exception.Message, 'New Horizons setup') }
        finally { if ($null -ne $owner) { $owner.Dispose() } }
    }
    $launchExitCode = 1
} finally {
    Close-AssetImportProgress $importProgress
    if ($stage -and (Test-Path -LiteralPath $stage)) {
        # Only this invocation's unique, never-activated staging directory is eligible.
        try { Remove-Item -LiteralPath $stage -Recurse -Force }
        catch { [Console]::Error.WriteLine("Incomplete staging copy remains at $stage. It is not active; remove it later with the game closed.") }
    }
    if ($lock) { $lock.Dispose() }
}

exit $launchExitCode
