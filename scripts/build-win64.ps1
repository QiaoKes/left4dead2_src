# Run from any directory. Only the repository's build tree receives game binaries.
[CmdletBinding()]
param(
    [ValidateSet('release', 'debug', 'both')]
    [string]$Mode = 'release',
    [ValidateRange(1, 128)]
    [int]$Jobs = 6,
    [switch]$Tests,
    [string]$Content,
    [string]$PhysicsRepository,
    [string]$Xmake = 'xmake'
)
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$previousContent = $env:L4D2_CONTENT
# Compatibility entry. Profile flags, tool discovery and deployment live in build.ps1.
Push-Location -LiteralPath $root
try {
    if ($Content) {
        if (!(Test-Path -LiteralPath "$Content/pak01_dir.vpk") -or
            !(Test-Path -LiteralPath "$Content/maps/c1m1_hotel.bsp")) {
            throw 'Use the original left4dead2 content directory containing pak01_dir.vpk and maps/c1m1_hotel.bsp.'
        }
        $env:L4D2_CONTENT = (Resolve-Path -LiteralPath $Content).Path
        $Tests = $true
    }
    $modes = if ($Mode -eq 'both') { 'release', 'debug' } else { $Mode }
    foreach ($configuration in $modes) {
        $profile = if (!$Tests) { $configuration } elseif ($configuration -eq 'debug') { 'tests-debug' } else { 'tests' }
        & ./build.ps1 -Profile $profile -Jobs $Jobs -Xmake $Xmake -PhysicsRepository $PhysicsRepository
    }
} finally {
    $env:L4D2_CONTENT = $previousContent
    Pop-Location
}
