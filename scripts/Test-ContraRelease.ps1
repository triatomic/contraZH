[CmdletBinding()]
param([Parameter(Mandatory)][string]$Directory)
$ErrorActionPreference = 'Stop'
$root = (Get-Item -LiteralPath $Directory).FullName.TrimEnd('\')
$manifest = Join-Path $root '__ContraUpdater\merser-release.json'
if (-not [IO.File]::Exists($manifest)) {
    $manifest = Join-Path $root '__ContraUpdater\mercer-release.json'
}
$release = [IO.File]::ReadAllText($manifest) | ConvertFrom-Json
if ($release.Format -ne 1 -or $release.Channel -notin 'Merser','Mercer' -or
    $release.Files -isnot [array] -or $release.Files.Length -eq 0) {
    throw "Invalid release manifest in '$manifest'."
}
$seen = [Collections.Generic.HashSet[string]]::new([StringComparer]::OrdinalIgnoreCase)
foreach ($file in $release.Files) {
    $name = ([string]$file.Path).Replace('/', '\')
    $parts = $name.Split('\')
    if (-not $name -or [IO.Path]::IsPathRooted($name) -or $parts -contains '..' -or $parts -contains '.' -or
        $parts -contains '' -or $name -match '[:*?"<>|\x00-\x1f]' -or -not $seen.Add($name)) {
        throw "Invalid or duplicate release path '$name'."
    }
    if ($null -eq $file.Size -or [string]$file.Size -notmatch '^\d+$' -or [string]$file.Hash -notmatch '^[0-9a-f]{64}$') {
        throw "Invalid release size or SHA-256 for '$name'."
    }
    $path = $root
    foreach ($part in $parts) {
        $path = Join-Path $path $part
        $item = Get-Item -LiteralPath $path -ErrorAction Stop -Force
        if (($item.Attributes -band [IO.FileAttributes]::ReparsePoint) -ne 0) {
            throw "Release path '$name' traverses a reparse point."
        }
    }
    if ($item.PSIsContainer -or $item.Length -ne [long]$file.Size) { throw "Release size mismatch for '$name'." }
    $stream = [IO.File]::OpenRead($path)
    try {
        $sha = [Security.Cryptography.SHA256]::Create()
        try {
            $hash = [BitConverter]::ToString($sha.ComputeHash($stream)).Replace('-', '')
        } finally {
            $sha.Dispose()
        }
    } finally {
        $stream.Dispose()
    }
    if ($hash -ne $file.Hash) { throw "Release SHA-256 mismatch for '$name'." }
}
