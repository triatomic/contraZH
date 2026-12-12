#Requires -Version 5.1
#Requires -PSEdition Desktop
[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)][string]$DevDirectory,
    [Parameter(Mandatory = $true)][string]$MerserDirectory,
    [Parameter(Mandatory = $true)][string]$CacheDirectory
)
$ErrorActionPreference = 'Stop'
if (-not ('ContraReleasePreparation.MerserBaseSync' -as [type]))
{
    Add-Type -Path (Join-Path $PSScriptRoot 'Release/ComposeDevOverlay.cs') -ReferencedAssemblies 'System.dll','System.Core.dll','System.Web.Extensions.dll'
}
[ContraReleasePreparation.MerserBaseSync]::Prepare($DevDirectory, $MerserDirectory, $CacheDirectory)
