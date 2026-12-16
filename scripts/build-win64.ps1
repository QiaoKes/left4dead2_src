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
function Invoke-ProjectXmake {
    & $Xmake @args
    if ($LASTEXITCODE -ne 0) { throw "xmake $args failed ($LASTEXITCODE)" }
}
Push-Location -LiteralPath $root
try {
    $Xmake = (Get-Command $Xmake -CommandType Application -ErrorAction Stop).Source
    if ($Content) {
        if (!(Test-Path -LiteralPath "$Content/pak01_dir.vpk") -or
            !(Test-Path -LiteralPath "$Content/maps/c1m1_hotel.bsp")) {
            throw 'Use the original left4dead2 content directory containing pak01_dir.vpk and maps/c1m1_hotel.bsp.'
        }
        $env:L4D2_CONTENT = (Resolve-Path -LiteralPath $Content).Path
        $Tests = $true
    }
    if (!(Test-Path -LiteralPath 'src/lib/prepare-win64.ps1')) {
        $oldSkip = $env:GIT_LFS_SKIP_SMUDGE
        try {
            $env:GIT_LFS_SKIP_SMUDGE = '1'
            & git submodule update --init -- src/lib
            if ($LASTEXITCODE -ne 0) { throw 'Cannot initialize src/lib.' }
        } finally {
            $env:GIT_LFS_SKIP_SMUDGE = $oldSkip
        }
    }
    & ./src/lib/prepare-win64.ps1
    & ./scripts/prepare-video.ps1
    & ./src/ivp/prepare-physics.ps1 -Repository $PhysicsRepository
    $modes = if ($Mode -eq 'both') { 'release', 'debug' } else { $Mode }
    $enabled = if ($Tests) { 'y' } else { 'n' }
    foreach ($configuration in $modes) {
        Invoke-ProjectXmake f -y -p windows -a x64 -m $configuration -o build --game=y "--tests=$enabled" "--sdk_checks=$enabled"
        if ($Tests) {
            Invoke-ProjectXmake build -j $Jobs
            Invoke-ProjectXmake test -v
        } else {
            Invoke-ProjectXmake build -j $Jobs game_runtime
        }
        Write-Host "Ready: $root/build/windows/x64/$configuration/game"
    }
} finally {
    $env:L4D2_CONTENT = $previousContent
    Pop-Location
}
