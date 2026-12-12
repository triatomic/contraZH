[CmdletBinding()]
param()

$ErrorActionPreference = 'Stop'
$sync = Join-Path $PSScriptRoot 'Sync-OnlinePackage.ps1'
$root = [IO.Path]::Combine([IO.Path]::GetTempPath(), 'contra-pack-' + [guid]::NewGuid().ToString('N'))
$game = [IO.Directory]::CreateDirectory((Join-Path $root 'game')).FullName
$dev = [IO.Directory]::CreateDirectory((Join-Path $root 'dev')).FullName
$other = [IO.Directory]::CreateDirectory((Join-Path $root 'other')).FullName

function Write-TestPack($dir, $version, [byte]$value) {
    # A single entry called "x", with one byte of payload at offset 26.
    $bytes = [byte[]](66,73,71,70,27,0,0,0,0,0,0,1,0,0,0,26,0,0,0,26,0,0,0,1,120,0,$value)
    $file = Join-Path $dir "genonline_zerohour@$version.gpk"
    [IO.File]::WriteAllBytes($file, $bytes)
    return $file
}

function Confirm-Package($version, $value) {
    $installed = & $sync -GameDirectory $game -SourceDirectory @($dev, $other)
    if ($installed -ne (Join-Path $game "genonline_zerohour@$version.gpk") -or
        [IO.File]::ReadAllBytes($installed)[26] -ne $value) { throw "Unexpected winner for $version" }
}

try {
    $unrelated = Join-Path $game 'other.gpk'
    [IO.File]::WriteAllText($unrelated, 'user')
    $null = Write-TestPack $game '2026.12.1' 1
    $null = Write-TestPack $dev '2026.12.3' 3
    Confirm-Package '2026.12.3' 3
    Confirm-Package '2026.12.3' 3
    if (@(Get-ChildItem -LiteralPath (Join-Path $game 'PreviousOnlinePackages') -Recurse -File).Count -ne 1) {
        throw 'Expected one backup across two runs'
    }
    $null = Write-TestPack $other '2026.12.10' 10
    $null = Write-TestPack $dev '2026.12.9' 9
    Confirm-Package '2026.12.10' 10
    $future = Write-TestPack $dev '2027.1.2.4' 24
    [IO.File]::WriteAllText($future, 'partial')
    $failed = $false
    try { & $sync -GameDirectory $game -SourceDirectory $dev | Out-Null } catch { $failed = $true }
    if (!$failed -or !(Test-Path -LiteralPath (Join-Path $game 'genonline_zerohour@2026.12.10.gpk'))) {
        throw 'An incomplete download displaced the working pack'
    }
    $null = Write-TestPack $dev '2027.1.2.4' 24
    Confirm-Package '2027.1.2.4' 24
    $null = Write-TestPack $other '2027.1.2.4' 25
    $failed = $false
    try { & $sync -GameDirectory $game -SourceDirectory @($dev, $other) | Out-Null } catch { $failed = $true }
    if (!$failed -or [IO.File]::ReadAllText($unrelated) -ne 'user') { throw 'Conflicting sources or unrelated file' }
    Write-Output 'PASS: automatic GenOnline package selection and validation'
} finally {
    $temp = [IO.Path]::GetFullPath([IO.Path]::GetTempPath())
    if ([IO.Path]::GetDirectoryName([IO.Path]::GetFullPath($root)) -eq $temp.TrimEnd('\') -and
        [IO.Path]::GetFileName($root) -match '^contra-pack-[0-9a-f]{32}$') {
        Remove-Item -LiteralPath $root -Recurse -Force
    }
}
