# SPDX-License-Identifier: GPL-2.0-or-later
# Windows PowerShell 5.1. Keep this file ASCII.
# Where each release track keeps its profile, saves, settings, cache and logs.
# The launcher and Start-New-Horizons.ps1 dot-source it; callers define Assert-PlainPath.
# The beta root is this folder below the player's LOCALAPPDATA.
$script:NHBetaDataName = 'NewHorizons-Beta'
# Beside a track's save folder in LOCALAPPDATA: names the folder in Documents that holds
# its saves now. The game reads it too (VCMIDirsWIN32 in lib/VCMIDirs.cpp).
$script:NHSaveFolderRecord = 'new-horizons\save-folder.json'

function Get-NHTrackLocalData([string]$Track) {
    # Stable uses LOCALAPPDATA itself; beta keeps everything below its own root.
    if ($Track -ceq 'stable') { return '' }
    if ($Track -cne 'beta') { throw 'Unknown release track.' }
    $local = [Environment]::GetEnvironmentVariable('LOCALAPPDATA', 'Process')
    if ([string]::IsNullOrWhiteSpace($local) -or -not [IO.Path]::IsPathRooted($local)) {
        throw 'LOCALAPPDATA is unavailable. Run as your normal Windows user.'
    }
    $root = Join-Path ([IO.Path]::GetFullPath($local)) $script:NHBetaDataName
    Assert-PlainPath $root
    return $root
}

function Get-NHBetaAssetArguments([string]$BetaLocalData) {
    # Beta reuses the stable verified copy of the original game files until the
    # player imports or selects its own. Setup verifies the copy as usual.
    $own = Join-Path $BetaLocalData 'HeroesIII-NewHorizons\content\.nh-assets.json'
    if ([IO.File]::Exists($own)) { return @() }
    $local = [IO.Path]::GetFullPath([Environment]::GetEnvironmentVariable('LOCALAPPDATA', 'Process'))
    $stable = Join-Path $local 'HeroesIII-NewHorizons\content'
    if (-not [IO.File]::Exists((Join-Path $stable '.nh-assets.json'))) { return @() }
    return @('-AssetsPath', $stable)
}

function Test-NHLinkedEntry($Entry) {
    # A cloud-synced Documents folder marks its ordinary files as reparse points too, so
    # only real links count.
    if (($Entry.Attributes -band [IO.FileAttributes]::ReparsePoint) -eq 0) { return $false }
    return (Get-Item -LiteralPath $Entry.FullName -Force).LinkType -in @('SymbolicLink', 'Junction')
}

function Test-NHBetaLocalData([string]$LocalData) {
    return [IO.Path]::GetFileName([IO.Path]::GetFullPath($LocalData).TrimEnd([IO.Path]::DirectorySeparatorChar)) -ceq $script:NHBetaDataName
}

function Get-NHDocumentsFolder([string]$LocalData) {
    # Where Windows keeps the player's Documents, also when moved to another drive or a
    # cloud folder. '' when unavailable, or when LOCALAPPDATA was replaced by a private
    # folder (tests, portable profiles): such a profile keeps its saves inside.
    $local = [IO.Path]::GetFullPath($LocalData).TrimEnd([IO.Path]::DirectorySeparatorChar)
    if (Test-NHBetaLocalData $local) { $local = [IO.Path]::GetDirectoryName($local) }
    $windows = [Environment]::GetFolderPath('LocalApplicationData')
    if (-not $windows -or [IO.Path]::GetFullPath($windows).TrimEnd([IO.Path]::DirectorySeparatorChar) -ine $local) { return '' }
    return [Environment]::GetFolderPath('MyDocuments')
}

function Read-NHSaveFolderRecord([string]$LocalData) {
    # The recorded save folder, or '' when there is none that still exists. The game
    # decides the same way, so both always use the same folder.
    try {
        $path = Join-Path $LocalData $script:NHSaveFolderRecord
        if (-not [IO.File]::Exists($path) -or (New-Object IO.FileInfo($path)).Length -gt 8192) { return '' }
        $record = [IO.File]::ReadAllText($path, [Text.Encoding]::UTF8) | ConvertFrom-Json
        if ($record.path -isnot [string] -or -not [IO.Path]::IsPathRooted($record.path) -or
            -not [IO.Directory]::Exists($record.path)) { return '' }
        return $record.path
    } catch { return '' }
}

function ConvertTo-NHSaveFolderRecord([string]$Folder) {
    # Not ConvertTo-Json: Windows PowerShell 5.1 writes ' & and others as \uXXXX escapes,
    # which the game's JSON reader does not know. It reads all other characters as UTF-8.
    return '{"format":1,"path":"' + $Folder.Replace('\', '\\').Replace('"', '\"') + '"}'
}

function Test-NHEscapedSaveFolderRecord([string]$LocalData) {
    # True for a record with \uXXXX escapes (an odd number of backslashes before the u).
    # The game could not use it and went on saving in the earlier folder.
    try {
        $path = Join-Path $LocalData $script:NHSaveFolderRecord
        return [IO.File]::ReadAllText($path, [Text.Encoding]::UTF8) -cmatch '(?<!\\)(?:\\\\)*\\u[0-9a-fA-F]{4}'
    } catch { return $false }
}

function Write-NHSaveFolderRecord([string]$LocalData, [string]$Folder) {
    $path = Join-Path $LocalData $script:NHSaveFolderRecord
    $temporary = $path + '.' + [Guid]::NewGuid().ToString('N')
    try {
        [IO.File]::WriteAllText($temporary, (ConvertTo-NHSaveFolderRecord $Folder), (New-Object Text.UTF8Encoding $false))
        if ([IO.File]::Exists($path)) { [IO.File]::Replace($temporary, $path, [NullString]::Value) }
        else { [IO.File]::Move($temporary, $path) }
    } finally {
        if ([IO.File]::Exists($temporary)) { [IO.File]::Delete($temporary) }
    }
}

function Assert-NHWritableFolder([string]$Folder) {
    $null = [IO.Directory]::CreateDirectory($Folder)
    $probe = Join-Path $Folder ('.nh-write-test-' + [Guid]::NewGuid().ToString('N'))
    [IO.File]::WriteAllText($probe, '')
    [IO.File]::Delete($probe)
}

function Resolve-NHSaveFolder([string]$LocalData, [string]$Default, [string]$Log) {
    # The folder the game saves in: My Games\nh\Saves in Documents, or Saves-Beta for the
    # beta, whose saves a stable version cannot read and would offer to delete. The first
    # start copies the earlier saves there and records the folder; the earlier ones stay.
    # Any failure keeps the previous folder and tries again at the next start.
    $current = Read-NHSaveFolderRecord $LocalData
    if (-not $current -or (Test-NHEscapedSaveFolderRecord $LocalData)) { $current = $Default }
    try {
        $documents = Get-NHDocumentsFolder $LocalData
        if (-not $documents) { return $current }
        $name = if (Test-NHBetaLocalData $LocalData) { 'Saves-Beta' } else { 'Saves' }
        $folder = Join-Path $documents (Join-Path 'My Games\nh' $name)
        # Autosaves add a folder and a long name; Windows' limit for all of it is 260.
        if ($folder.Length -gt 180) { throw 'The path of your Documents folder is too long.' }
        Assert-NHWritableFolder $folder
        if ($current -ine $folder) {
            Copy-NHPlainSaveTree $current $folder
            Write-NHSaveFolderRecord $LocalData $folder
            $message = 'Your saves are now in ' + $folder + '. The earlier files stay in ' + $current
            Write-Host $message
            try { [IO.File]::WriteAllText($Log, $message) } catch { }
        }
        return $folder
    } catch {
        $message = 'Your saves stay in ' + $current + ': ' + $_.Exception.Message
        [Console]::Error.WriteLine('New Horizons: ' + $message)
        try { [IO.File]::WriteAllText($Log, $message) } catch { }
        return $current
    }
}

function Copy-NHPlainSaveTree([string]$From, [string]$To) {
    # Ordinary folders and files only; linked entries are never followed or copied.
    # Existing files stay. Each copy gets its name only once it is complete.
    $null = [IO.Directory]::CreateDirectory($To)
    foreach ($entry in (New-Object IO.DirectoryInfo($From)).GetFileSystemInfos()) {
        if (Test-NHLinkedEntry $entry) { continue }
        $target = Join-Path $To $entry.Name
        if ($entry -is [IO.DirectoryInfo]) {
            Copy-NHPlainSaveTree $entry.FullName $target
            try { [IO.Directory]::SetLastWriteTimeUtc($target, $entry.LastWriteTimeUtc) } catch { } # Only sorts the load list.
            continue
        }
        if ([IO.File]::Exists($target)) { continue }
        $part = Join-Path $To ('.nh-copy-' + [Guid]::NewGuid().ToString('N'))
        try {
            [IO.File]::Copy($entry.FullName, $part, $false) # Keeps the file's time.
            if ((New-Object IO.FileInfo($part)).Length -ne $entry.Length) { throw ('The copy of ' + $entry.Name + ' is incomplete.') }
            [IO.File]::Move($part, $target)
        } finally {
            if ([IO.File]::Exists($part)) {
                [IO.File]::SetAttributes($part, [IO.FileAttributes]::Normal)
                [IO.File]::Delete($part)
            }
        }
    }
}

function Copy-NHStableSavesToBeta([string]$LocalData) {
    # The first start that creates the beta root seeds it with a copy of the
    # stable saves: 0.93.0 and 0.93.1 beta packages kept theirs there, and a beta
    # reads older saves. The stable saves are never moved or changed.
    $root = [IO.Path]::GetFullPath($LocalData).TrimEnd([IO.Path]::DirectorySeparatorChar)
    if (-not (Test-NHBetaLocalData $root) -or
        [IO.Directory]::Exists($root) -or [IO.File]::Exists($root)) { return }
    $parent = [IO.Path]::GetDirectoryName($root)
    $source = Read-NHSaveFolderRecord $parent
    if (-not $source) {
        $source = Join-Path $parent 'new-horizons\Saves'
        try { Assert-PlainPath $source } catch { return } # A linked stable save folder is not copied.
        if (-not [IO.Directory]::Exists($source)) { return }
    }
    $stage = Join-Path $parent ($script:NHBetaDataName + '.copying-' + [Guid]::NewGuid().ToString('N'))
    try {
        Copy-NHPlainSaveTree $source (Join-Path $stage 'new-horizons\Saves')
        # One rename on the same volume: the beta root appears complete or not at all.
        [IO.Directory]::Move($stage, $root)
        Write-Host ('Copied your saves to the beta: ' + (Join-Path $root 'new-horizons\Saves'))
    } catch {
        throw ('Could not copy your saves to the beta (' + $_.Exception.Message + '). Your saves are unchanged. Check free space and folder permissions, then try again.')
    } finally {
        if ([IO.Directory]::Exists($stage)) { [IO.Directory]::Delete($stage, $true) }
    }
}
