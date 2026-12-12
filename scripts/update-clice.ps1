param(
    [ValidateSet('release', 'debug')]
    [string]$Mode = 'release',
    [string]$Xmake = 'xmake'
)

$ErrorActionPreference = 'Stop'
$previousConfig = $env:XMAKE_CONFIGDIR
Push-Location (Join-Path $PSScriptRoot '..')
try {
    if ($Xmake -eq 'xmake' -and !(Get-Command xmake -CommandType Application -ErrorAction SilentlyContinue)) {
        $Xmake = Join-Path $env:LOCALAPPDATA 'l4d2-build/xmake/xmake/xmake.exe'
    }
    # Keep editor options and the project lock separate from game builds.
    $env:XMAKE_CONFIGDIR = Join-Path $PWD 'build/clice'
    & $Xmake f -y -p windows -a x64 -m $Mode -o build --game=y --tests=y --sdk_checks=y
    if ($LASTEXITCODE) { throw "Xmake configuration failed ($LASTEXITCODE)" }
    & $Xmake project -k compile_commands build/clice
    if ($LASTEXITCODE) { throw "Compilation database generation failed ($LASTEXITCODE)" }
} finally {
    $env:XMAKE_CONFIGDIR = $previousConfig
    Pop-Location
}
