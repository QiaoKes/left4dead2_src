#requires -Version 7.0
# Offline by default. No Steam client, maps, interactive input or new gameplay.
param([string]$Capture, [switch]$RenderLab, [string]$Python='python', [switch]$AfterXmakeTest)
$ErrorActionPreference='Stop'
Push-Location (Split-Path $PSScriptRoot)
try {
    if (!$AfterXmakeTest) {
        $targets = 'tier0_tests','foundation_tests','render_tests','vscript_tests','vphysics_tests'
        xmake build -j 6 @targets
        if ($LASTEXITCODE) { throw 'Test build failed' }
        foreach ($target in $targets) {
            xmake run $target
            if ($LASTEXITCODE) { throw "$target failed" }
        }
    }
    & $Python -B -m unittest discover -s tests/performance
    if ($LASTEXITCODE) { throw 'Trace analysis tests failed' }
    $tests = (Get-ChildItem tests/runtime,tests/resources -Filter '*.test.cjs').FullName
    node --test @tests
    if ($LASTEXITCODE) { throw 'Resource or behavior audit failed' }
    if ($RenderLab) { & "$PSScriptRoot/check-renderlab.ps1" -Python $Python }
    if ($Capture) {
        & $Python -B scripts/perf_review.py $Capture --replay
        if ($LASTEXITCODE) { throw 'Capture replay failed' }
    }
} finally {
    Pop-Location
}
