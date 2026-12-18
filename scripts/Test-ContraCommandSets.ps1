[CmdletBinding()]
param([Parameter(Mandatory)][string]$DataRoot)

$ErrorActionPreference = 'Stop'
$root = (Get-Item -LiteralPath $DataRoot).FullName.TrimEnd('\') + '\'
$active = [Collections.Generic.HashSet[string]]::new([StringComparer]::OrdinalIgnoreCase)

function Read-IniLines([string]$file) {
    $file = [IO.Path]::GetFullPath($file)
    if (-not $file.StartsWith($root, [StringComparison]::OrdinalIgnoreCase)) {
        throw "Include outside the mod data directory: $file"
    }
    if (-not $active.Add($file)) { throw "Circular INI include: $file" }
    try {
        foreach ($raw in [IO.File]::ReadLines($file, [Text.Encoding]::GetEncoding(28591))) {
            $line = ($raw -split ';', 2)[0].Trim()
            if ($line -match '^#include\s+["<]([^">]+)[">]') {
                $include = $Matches[1].Replace('/', '\')
                $base = if ($include.StartsWith('Data\', [StringComparison]::OrdinalIgnoreCase)) {
                    $root
                } else {
                    [IO.Path]::GetDirectoryName($file)
                }
                Read-IniLines ([IO.Path]::Combine($base, $include))
            } elseif ($line) {
                [PSCustomObject]@{ Text = $line; File = $file }
            }
        }
    } finally {
        [void]$active.Remove($file)
    }
}

$buttons = [Collections.Generic.HashSet[string]]::new([StringComparer]::Ordinal)
Read-IniLines (Join-Path $root 'Data\INI\CommandButton.ini') | ForEach-Object {
    if ($_.Text -match '^CommandButton\s+(\S+)') { [void]$buttons.Add($Matches[1]) }
}
$setName = $null
Read-IniLines (Join-Path $root 'Data\INI\CommandSet.ini') | ForEach-Object {
    if ($_.Text -match '^CommandSet\s+(\S+)') {
        $setName = $Matches[1]
    } elseif ($_.Text -eq 'End') {
        $setName = $null
    } elseif ($setName -and $_.Text -match '^(\d+)\s*=\s*(\S+)') {
        $slot = $Matches[1]
        $button = $Matches[2]
        if ($button -ne 'None' -and -not $buttons.Contains($button)) {
            throw "$($_.File): $setName slot $slot references missing command button '$button'."
        }
    }
}
