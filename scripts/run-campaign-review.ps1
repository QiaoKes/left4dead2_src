#requires -Version 7.0
[CmdletBinding()]
param(
    [Parameter(Mandatory)][ValidatePattern('^[a-z0-9][a-z0-9-]{0,34}$')][string]$Run,
    [ValidateRange(1,14)][int[]]$Campaign,
    [switch]$Full,
    [switch]$High,
    [string]$Python='python',
    [switch]$PlanOnly,
    [switch]$Resume
)
$ErrorActionPreference='Stop'
$root=[IO.Path]::GetFullPath("$PSScriptRoot/..")
if ($Full -and $Campaign) { throw 'Choose -Full or an explicit -Campaign list.' }
if ($Full) { $Campaign=1..14 }
if (!$Campaign -and ($PlanOnly -or $Resume -or $High)) { throw 'Specify -Full or -Campaign for capture.' }
if (!$PlanOnly) {
    & $Python -B -c "import numpy, PIL"
    if ($LASTEXITCODE) { throw 'Use -Python with a Python interpreter containing NumPy and Pillow.' }
}
# Without an explicit route only re-read existing evidence. No client launch.
if (!$Campaign) {
    & $Python "$PSScriptRoot/review-campaign.py" --run $Run --out "$root/build/test-results/campaign-$Run"
    if ($LASTEXITCODE) { throw 'Incomplete campaign evidence. See the offline report.' }
    return
}
$routes=node "$PSScriptRoot/campaign-visual.cjs" campaigns | ConvertFrom-Json
if ($LASTEXITCODE -or $routes.Count -ne 14) { throw 'Invalid route manifest' }
$failures=@()
foreach ($i in ($Campaign | Sort-Object -Unique)) {
    $key="$Run-c$i"
    $dir="$root/build/perf/campaign-visual-$key"
    if ($Resume -and (Test-Path -LiteralPath $dir) -and (Get-Process left4dead2 -ErrorAction SilentlyContinue)) {
        throw 'Cannot resume while another capture is in progress.'
    }
    $argsMap=@{Run=$key; Quick=$true; High=$High; Maps=$routes[$i-1]}
    & "$PSScriptRoot/check-campaign-visual.ps1" @argsMap -PlanOnly | Out-Null
    if ($PlanOnly) { Write-Output "$key $($argsMap.Maps)"; continue }
    if (Test-Path -LiteralPath $dir) {
        if (!$Resume) { throw "Use a fresh run or -Resume for $key" }
        if (Test-Path -LiteralPath "$dir/report.json") {
            $saved=Get-Content -LiteralPath "$dir/report.json" -Raw | ConvertFrom-Json
            if ($saved.quality -ne $(if ($High) { 3 } else { 0 })) { throw "Quality changed since $key. Use a new run." }
            $changed=Import-Csv "$dir/hashes.csv" | Where-Object { (Get-FileHash -LiteralPath $_.Path).Hash -ne $_.Hash }
            if ($changed) { throw "Build changed since $key. Use a new run." }
            Write-Output "$key retained for full report verification"
            continue
        }
        Rename-Item -LiteralPath $dir -NewName "campaign-visual-$key-failed-$([guid]::NewGuid().ToString('N'))"
    }
    try {
        Write-Output "$(Get-Date -Format HH:mm:ss) $key"
        & "$PSScriptRoot/check-campaign-visual.ps1" @argsMap
    } catch {
        $failures+=$key
        Write-Warning "$key $_"
        if (Get-Process left4dead2 -ErrorAction SilentlyContinue) { throw }
    }
}
if (!$PlanOnly) {
    & $Python "$PSScriptRoot/review-campaign.py" --run $Run --out "$root/build/test-results/campaign-$Run"
    if ($LASTEXITCODE -or $failures.Count) { throw "Incomplete campaign review. Capture failures: $failures" }
}
