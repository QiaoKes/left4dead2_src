#requires -Version 7.0
[CmdletBinding()]
param(
    [string]$Python='python',
    [string]$Run=(Get-Date -Format 'yyyyMMdd-HHmmss-fff'),
    [switch]$Hardware,
    [switch]$Flip,
    [string]$Golden,
    [switch]$PerfGate,
    [switch]$CaptureOnFailure,
    [switch]$WithTests
)
$ErrorActionPreference='Stop'
if ($Run -cnotmatch '\A[A-Za-z0-9][A-Za-z0-9_-]{0,63}\z') { throw 'Invalid run name' }
if ($PerfGate -and (!$Hardware -or !$Golden)) { throw 'PerfGate requires Hardware and Golden' }
$root=Split-Path $PSScriptRoot
Push-Location $root
$originalPath=$env:PYTHONPATH
try {
    $env:PYTHONPATH="$root/build/tools/renderlab;$originalPath"
    $out="$root/build/test-results/$Run"
    if (Test-Path -LiteralPath $out) { throw 'Output directory already exists' }
    & xmake build renderlab_warp
    if ($LASTEXITCODE) { throw 'Render Lab build failed' }
    if ($WithTests) {
        & xmake build render_tests
        if ($LASTEXITCODE) { throw 'Render tests build failed' }
        & xmake run render_tests
        if ($LASTEXITCODE) { throw 'Render tests failed' }
        foreach ($suite in 'renderlab','performance') {
            & $Python -B -m unittest discover -s "tests/$suite" -p 'test_*.py'
            if ($LASTEXITCODE) { throw "Failed suite: $suite" }
        }
    }
    $options=@('--out',$out)
    if ($Hardware) { $options+='--hardware' }
    if ($Flip) { $options+='--flip' }
    if ($Golden) { $options+=@('--golden',$Golden) }
    if ($PerfGate) { $options+='--perf-gate' }
    if ($CaptureOnFailure) { $options+='--capture-on-failure' }
    & $Python -B scripts/renderlab.py @options
    $code=$LASTEXITCODE
    if (Test-Path -LiteralPath "$out/report.html") { Write-Output "$out/report.html" }
    exit $code
} finally {
    $env:PYTHONPATH=$originalPath
    Pop-Location
}
