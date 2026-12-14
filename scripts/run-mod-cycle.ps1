#requires -Version 7.0
[CmdletBinding()]
param(
    [Parameter(Mandatory)][ValidatePattern('^[a-z0-9][a-z0-9-]{0,30}$')][string]$Run,
    [Parameter(Mandatory)][string]$Fixture,
    [ValidateRange(2,20)][int]$Rounds=2
)
$ErrorActionPreference='Stop'
$root=[IO.Path]::GetFullPath("$PSScriptRoot/..")
$output="$root/build/test-results/mod-cycle-$Run.json"
if (Test-Path -LiteralPath $output) { throw 'Use a fresh run name.' }
$directories=@()
foreach ($i in 1..$Rounds) {
    $id="$Run-$i"
    $dir="$root/build/perf/campaign-visual-$id"
    & "$PSScriptRoot/check-campaign-visual.ps1" -Run $id -Smoke -Fixture $Fixture
    if (!(Test-Path -LiteralPath "$dir/report.json")) { throw "Incomplete capture $id" }
    $directories+=$dir
}
& "$PSScriptRoot/check-mod-cycle.ps1" -RunDirectory $directories -Output $output
if ($LASTEXITCODE) { throw "Cycle failed. See $output" }
