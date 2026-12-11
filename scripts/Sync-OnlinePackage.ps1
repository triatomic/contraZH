[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$GameDirectory,
    [Parameter(Mandatory)][string[]]$SourceDirectory
)

$ErrorActionPreference = 'Stop'
$root = (Get-Item -LiteralPath $GameDirectory)
if (-not $root.PSIsContainer) { throw "Game directory is not a folder: $GameDirectory" }

function Read-Packages([string]$Directory) {
    foreach ($item in Get-ChildItem -LiteralPath $Directory -File -Filter 'genonline_zerohour@*.gpk') {
        if ($item.Name -notmatch '^genonline_zerohour@([0-9]+(?:\.[0-9]+){2,3})\.gpk$') { continue }
        $version = $null
        if ([version]::TryParse($Matches[1], [ref]$version)) {
            [PSCustomObject]@{ File = $item; Version = $version }
        }
    }
}

$source = @(foreach ($directory in $SourceDirectory) { Read-Packages $directory })
if (!$source.Count) { throw 'The selected folders contain no versioned Generals Online package.' }
$installed = @(Read-Packages $root.FullName)
$best = @($source + $installed | Sort-Object Version -Descending)[0].Version
$candidates = @($source | Where-Object Version -eq $best | Sort-Object { $_.File.Name })
$chosen = if ($candidates.Count) { $candidates[0] } else { @($installed | Where-Object Version -eq $best | Sort-Object { $_.File.Name })[0] }
$target = Join-Path $root.FullName $chosen.File.Name
function Get-PackageHash([string]$Path) {
    $stream = [IO.File]::OpenRead($Path)
    $algorithm = [Security.Cryptography.SHA256]::Create()
    try { return [BitConverter]::ToString($algorithm.ComputeHash($stream)) }
    finally { $algorithm.Dispose(); $stream.Dispose() }
}
$hash = Get-PackageHash $chosen.File.FullName
foreach ($candidate in $candidates) {
    if ((Get-PackageHash $candidate.File.FullName) -ne $hash) {
        throw "The selected source folders disagree on the contents of version $best."
    }
}

$backupRoot = Join-Path $root.FullName 'PreviousOnlinePackages'
$backup = Join-Path $backupRoot ([guid]::NewGuid().ToString('N'))
function Get-BackupPath([string]$Name) {
    [void][IO.Directory]::CreateDirectory($backup)
    return (Join-Path $backup $Name)
}

if (!(Test-Path -LiteralPath $target -PathType Leaf) -or (Get-PackageHash $target) -ne $hash) {
    $stage = Join-Path $root.FullName ('.online-package-' + [guid]::NewGuid().ToString('N') + '.tmp')
    try {
        [IO.File]::Copy($chosen.File.FullName, $stage)
        if ((Get-PackageHash $stage) -ne $hash) {
            throw 'The package changed during staging. Run the update again.'
        }
        if ([IO.File]::Exists($target)) {
            [IO.File]::Replace($stage, $target, (Get-BackupPath $chosen.File.Name))
        } else {
            [IO.File]::Move($stage, $target)
        }
    } finally {
        if ([IO.File]::Exists($stage)) { [IO.File]::Delete($stage) }
    }
}
foreach ($entry in $installed) {
    if ($entry.Version -le $best -and $entry.File.FullName -ne $target) {
        [IO.File]::Move($entry.File.FullName, (Get-BackupPath $entry.File.Name))
    }
}
Write-Output $target
