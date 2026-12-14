#requires -Version 7.0
# Read only previously captured evidence. Never re-inventory the live fixture as history.
param(
    [Parameter(Mandatory)][ValidateCount(2,20)][string[]]$RunDirectory,
    [string]$Output = "build/test-results/mod-cycle-$([DateTime]::UtcNow.ToString('yyyyMMdd-HHmmss')).json"
)
$ErrorActionPreference='Stop'
$ids=@{}
$baseline=$null
$modules=$null
$reports=foreach ($run in $RunDirectory) {
    $dir=[IO.Path]::GetFullPath($run)
    $report=Get-Content -Raw -LiteralPath "$dir/report.json" | ConvertFrom-Json
    if (!$report.id -or $ids.ContainsKey($report.id)) { throw 'Duplicate or missing run identity.' }
    $ids[$report.id]=$true
    $verified=& node "$PSScriptRoot/campaign-visual.cjs" verifyFixture $dir $report.id $report.quality $report.size $report.fixture
    if ($LASTEXITCODE) { throw "Invalid campaign evidence in $dir" }
    $verified=$verified | ConvertFrom-Json
    $hash=(Get-FileHash -LiteralPath "$dir/addons-before.json").Hash
    $dll=(Get-FileHash -LiteralPath "$dir/hashes.csv").Hash
    if (!$baseline) { $baseline=$hash; $modules=$dll }
    if ($hash -ne $baseline -or $hash -ne (Get-FileHash -LiteralPath "$dir/addons-after.json").Hash -or $modules -ne $dll) {
        throw "Package inventory, order or modules changed in $dir"
    }
    $addon=Get-Content -Raw -LiteralPath "$dir/addons-before.json" | ConvertFrom-Json
    $enabled=@($addon.entries | Where-Object enabled)
    if ($addon.pass -ne $true -or !$enabled.Count -or $enabled.Count -ne $verified.refreshReused -or $addon.root -ne $report.fixture) {
        throw "Missing or mismatched package evidence in $dir"
    }
    $processId=(Get-Content -Raw -LiteralPath "$dir/pid.txt").Trim()
    $rows=@(Import-Csv -LiteralPath "$dir/load.csv")
    if ($processId -notmatch '^[1-9][0-9]*$' -or $rows.Count -lt 2) { throw "Invalid sampling window in $dir" }
    $last=0L
    foreach ($row in $rows) {
        if ($row.ProcessId -ne $processId -or [long]$row.Qpc -le $last) { throw "Invalid sample identity in $dir" }
        $last=[long]$row.Qpc
    }
    $metrics=[ordered]@{}
    foreach ($key in 'PrivateMiB','WorkingSetMiB','DedicatedMiB','SharedMiB','CpuPercent','Busiest3DPercent') {
        $values=@(foreach ($row in $rows) {
            if ([string]::IsNullOrWhiteSpace($row.$key)) { continue }
            $value=[double]::Parse($row.$key,[Globalization.CultureInfo]::InvariantCulture)
            if (![double]::IsFinite($value) -or $value -lt 0) { throw "Invalid $key in $dir" }
            $value
        })
        if (!$values.Count) { throw "Missing $key in $dir" }
        $metrics[$key]=[ordered]@{samples=$values.Count; peak=($values | Measure-Object -Maximum).Maximum; last=$values[-1]}
    }
    $first=Select-String -LiteralPath "$dir/console.log","$dir/game.log","$dir/game.err" -Pattern 'fatal error|unhandled exception|DXGI_ERROR_DEVICE_(REMOVED|HUNG|RESET)|out of memory|failed to allocate|no free edicts|reliable snapshot overflow|ED_Alloc:|Host_Error:' | Select-Object -First 1
    [pscustomobject]@{directory=$dir; id=$report.id; processId=$processId; metrics=$metrics; refreshReused=$verified.refreshReused
        firstError=if ($first) { "$($first.Filename):$($first.LineNumber) $($first.Line)" }; pass=(!$first)}
}
$delta=[ordered]@{}
foreach ($key in 'PrivateMiB','WorkingSetMiB','DedicatedMiB','SharedMiB') {
    $delta[$key]=$reports[-1].metrics[$key].peak-$reports[0].metrics[$key].peak
}
$result=[ordered]@{schema=1; inventorySha256=$baseline; modulesSha256=$modules; runs=$reports; restarts=$reports.Count-1
    peakDeltaMiB=$delta; pass=(@($reports | Where-Object { !$_.pass }).Count -eq 0)}
$outPath=[IO.Path]::GetFullPath($Output)
[void][IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($outPath))
$result | ConvertTo-Json -Depth 10 | Out-File -LiteralPath $outPath -Encoding utf8 -NoClobber
Write-Output "Wrote $outPath ($($reports.Count) runs)"
if (!$result.pass) { exit 2 }
