#requires -Version 7.0
<#
.SYNOPSIS
Reports per-run medians and ranges for the four DX11 presets in docs/performance.md.
.EXAMPLE
pwsh -File scripts/report-quality.ps1 -Directory build/perf/quality-131924 -OutputDir build/perf/report
.EXAMPLE
./scripts/report-quality.ps1 -Directory build/perf/session-a,build/perf/session-b
.NOTES
Each directory can be a run or a tree of runs. Margins are measured FPS minus
the 1440p target. Negative margins indicate shortfalls. Submission evidence
does not measure pixel coverage or establish visual acceptance of a preset.
#>
[CmdletBinding()]
param(
    [Parameter(Mandatory,Position=0)][Alias('Directories','Path')][string[]]$Directory,
    [string]$OutputDir = "$PSScriptRoot/../build/perf/report-$(Get-Date -Format yyyyMMdd-HHmmss-fff)"
)
$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest
$files = @(foreach ($entry in $Directory) {
    # pwsh -File supplies a comma-separated string, while native calls can use arrays.
    $paths = if (Test-Path -LiteralPath $entry) { $entry } else { $entry -split ',' }
    foreach ($path in $paths) {
        if (!(Test-Path -LiteralPath $path -PathType Container)) { throw "Missing capture directory: $path" }
        Get-ChildItem -LiteralPath $path -Recurse -File -Filter run.json | Select-Object -ExpandProperty FullName
    }
})
if (!$files.Count) { throw 'No run.json files found.' }

$frameMetrics = 'AverageFps','Low1Fps','Low01Fps','P50ms','P99ms','P999ms','MaxMs','Over16PerMinute','Over33PerMinute'
$gpuMetrics = 'frame_ms','scene_ms','shadow_ms','post_ms','other_ms','gtao_ms','ssgi_ms','ssr_ms','composite_ms'
$cpuMetrics = 'render_ms','client_ms','server_ms','join_ms','cldll_ms','sound_ms','input_ms','PeakWorkingSetMiB','PeakPrivateMiB'
$submissionFields = [ordered]@{
    draws='DrawsPerFrame'; fullscreen='FullscreenPerFrame'; instanced='InstancedDrawsPerFrame'
    instances='InstancesPerFrame'; static_bytes='StaticBytesPerFrame'; dynamic_bytes='DynamicBytesPerFrame'
    texture_bytes='TextureBytesPerFrame'; cache_hits='CacheHitsPerFrame'
}
$windowMetrics = @('PeakLocalVramMiB','UploadBytesPerFrame') + @($submissionFields.Values)
$presets = '', 'PBR,IBL', 'PBR,IBL,GTAO,SSGI', 'PBR,IBL,GTAO,SSGI,SSR'
$rejected = [Collections.Generic.List[object]]::new()
function Get-BinaryIdentity([string]$Dir) {
    # Keep old captures without a complete manifest isolated from every other run.
    if (!(Test-Path -LiteralPath "$Dir/hashes.csv" -PathType Leaf)) { return $null }
    $hashes = @{}
    foreach ($file in Import-Csv -LiteralPath "$Dir/hashes.csv") {
        $name = [IO.Path]::GetFileName($file.Path).ToLowerInvariant()
        if ($file.Algorithm -ne 'SHA256' -or $file.Hash -notmatch '^[a-f0-9]{64}$' -or $hashes.ContainsKey($name)) {
            throw "Invalid or duplicate binary hash for $name"
        }
        $hashes[$name] = $file.Hash.ToUpperInvariant()
    }
    foreach ($name in 'left4dead2.exe','engine.dll','shaderapidx11.dll') {
        if (!$hashes.ContainsKey($name)) { return $null }
    }
    # Include the profiler and any additional binaries captured by newer scripts.
    $manifest = ($hashes.Keys | Sort-Object | ForEach-Object { "$_=$($hashes[$_])" }) -join "`n"
    $sha = [Security.Cryptography.SHA256]::Create()
    try { [BitConverter]::ToString($sha.ComputeHash([Text.Encoding]::UTF8.GetBytes($manifest))).Replace('-','') }
    finally { $sha.Dispose() }
}
function Get-WindowMetrics([string]$Dir, [string]$Command) {
    $stats = @{}
    if (!(Test-Path -LiteralPath "$Dir/console.log" -PathType Leaf)) { return $stats }
    $log = [IO.File]::ReadAllText("$Dir/console.log")
    $id = if ($Command -match '-testscript\s+perf_([a-f0-9]+)\.txt') { "$($Matches[1]) " } else { '' }
    $begin = $log.IndexOf("${id}PERF_BEGIN", [StringComparison]::Ordinal)
    if ($begin -lt 0) { return $stats }
    $end = $log.IndexOf("${id}PERF_END", $begin, [StringComparison]::Ordinal)
    if ($end -lt 0) { return $stats }
    $segment = $log.Substring($begin, $end - $begin)
    # VRAM is sampled at the instant of each report. -1 means unavailable.
    foreach ($match in [regex]::Matches($segment, 'local VRAM=(\d+) MiB')) {
        $stats.PeakLocalVramMiB = [math]::Max([long]$stats['PeakLocalVramMiB'], [long]$match.Groups[1].Value)
    }
    # PERF_SUBMIT reports deltas, unlike VRAM. The first block can straddle BEGIN.
    $blocks = [regex]::Matches($segment, 'PERF_SUBMIT [^\r\n]+')
    if ($blocks.Count -lt 2) { return $stats }
    $totals = @{}
    $counts = @{}
    for ($i=1; $i -lt $blocks.Count; ++$i) {
        $values = @{}
        foreach ($field in [regex]::Matches($blocks[$i].Value, '(\w+)=(\d+)')) {
            $values[$field.Groups[1].Value] = [long]$field.Groups[2].Value
        }
        if ($values['frames'] -le 0) { return $stats }
        foreach ($key in $values.Keys) {
            $totals[$key] += $values[$key]
            $counts[$key] += 1
        }
    }
    $stats.SubmissionFrames = $totals.frames
    foreach ($key in $submissionFields.Keys) {
        if ($counts[$key] -eq $blocks.Count-1) { $stats[$submissionFields[$key]] = $totals[$key] / $totals.frames }
    }
    if ($stats.ContainsKey('StaticBytesPerFrame') -and $stats.ContainsKey('DynamicBytesPerFrame') -and $stats.ContainsKey('TextureBytesPerFrame')) {
        $stats.UploadBytesPerFrame = $stats.StaticBytesPerFrame + $stats.DynamicBytesPerFrame + $stats.TextureBytesPerFrame
    }
    return $stats
}
function Read-Run([string]$Dir) {
    $run = Get-Content -LiteralPath "$Dir/run.json" -Raw | ConvertFrom-Json -AsHashtable
    if ($run['Failure']) { throw $run['Failure'] }
    $s = Get-Content -LiteralPath "$Dir/summary.json" -Raw | ConvertFrom-Json -AsHashtable
    $d = Get-Content -LiteralPath "$Dir/diagnostics.json" -Raw | ConvertFrom-Json -AsHashtable
    foreach ($record in $run,$s) {
        if ($record['Valid'] -isnot [bool] -or !$record.Valid -or $record['BackgroundDiagnostic'] -or $record['VProf']) {
            throw 'Invalid, background or VProf run'
        }
    }
    if ($run['LostEvents'] -or $s['LostFocusPolls'] -or $s['EngineFocusLosses'] -or $s['BackgroundEnabled'] -or
        $d['GpuFailure'] -or $d['VProfFailure'] -or $d['EffectFailure'] -or $d['VProfRequested']) { throw 'Capture diagnostics failed' }
    if ($s.SwapChain -notmatch '^swap chain ([1-9]\d*x[1-9]\d*), vsync 0$') { throw 'Missing or incompatible swap chain' }
    $resolution = $Matches[1]
    if ($run.Scene -notin 'room','roof','horde' -or $s.Samples -le 0 -or $s.ProcessId -ne $run.ProcessId) { throw 'Invalid scene, sample count or PID' }
    if ($d.GpuRequested -and ($d['GpuSamples'] -le 0 -or $null -eq $d['frame_ms'])) { throw 'Missing requested GPU samples' }
    if ($run.Command -match '(?:^|\s)-dx11scene\s+[1-9]') { throw 'Scene debug output enabled' }
    $legacy = !$run.Contains('Quality')
    if ($legacy) {
        if ($run.Command -match '(?:^|\s)-(?:dx11(?:quality|pbr|ibl|gtao|ssgi|ssr)|vpk)\b' -or $d['Effects']) {
            throw 'Cannot infer preset of unlabelled enhanced capture'
        }
        $q = 0
    } else {
        if ([string]$run.Quality -notmatch '^[0-3]$') { throw 'Unknown preset' }
        $q = [int]$run.Quality
        $e = $d.Effects
        if ($e.Quality -ne $q -or ($e.Requested -join ',') -ne $presets[$q] -or
            ($e.Submitted -join ',') -ne $presets[$q] -or $e.Unconfirmed.Count -or $e.Unexpected.Count -or $e.Fallbacks.Count) {
            throw 'Nonstandard preset, material fallback or missing draw evidence'
        }
        if ($q -and !$run['PbrVpkSha256']) { throw 'Missing PBR test package identity' }
    }
    $window = Get-WindowMetrics $Dir $run.Command
    $identity = Get-BinaryIdentity $Dir
    $row = [ordered]@{
        Scene=$run.Scene; Quality=$q; Resolution=$resolution; Legacy=$legacy
        Warmup=$run.Warmup; Seconds=$run.Seconds; ThreadModes=$s.ThreadModes -join ','
        Commit=$run.Commit; PbrVpkSha256=$run['PbrVpkSha256']; GpuTimed=[bool]$d.GpuRequested
        BinarySetSha256=$identity; UnverifiedBuild=if (!$identity) { $Dir } else { $null }
        CpuSamples=$d['CpuSamples']; SubmissionFrames=$window['SubmissionFrames']
        Samples=$s.Samples; Low1Count=$s.Low1Count; Low01Count=$s.Low01Count; GpuSamples=$d['GpuSamples']; Directory=$Dir
    }
    foreach ($key in $frameMetrics + $gpuMetrics + $cpuMetrics + $windowMetrics) {
        $value = if ($key -in $frameMetrics) { $s[$key] } elseif ($key -in $windowMetrics) { $window[$key] } else { $d[$key] }
        if ($null -eq $value -and $key -notin $frameMetrics) { $row[$key]=$null; continue }
        if ($null -eq $value -or ![double]::IsFinite([double]$value) -or $value -lt 0 -or
            ($key -in $frameMetrics -and $key -notlike 'Over*' -and $value -eq 0)) { throw "Invalid $key" }
        $row[$key] = [double]$value
    }
    [pscustomobject]$row
}

$runs = @(foreach ($file in $files | Sort-Object -Unique) {
    $dir = Split-Path $file
    try { Read-Run $dir }
    catch { $rejected.Add([pscustomobject]@{ Directory=$dir; Reason=$_.Exception.Message }) }
})
$out = (New-Item -ItemType Directory -Path $OutputDir -Force).FullName
$rejected | Export-Csv -LiteralPath "$out/rejected.csv" -Encoding utf8
if ($rejected.Count) { Write-Warning "Excluded $($rejected.Count) runs. See $out/rejected.csv" }

# Aggregate runs rather than blending individual frame distributions. A missing
# timing on any run leaves that metric blank for the whole comparison group.
$keys = 'Scene','Quality','Resolution','Legacy','Warmup','Seconds','ThreadModes','Commit','BinarySetSha256','UnverifiedBuild','PbrVpkSha256','GpuTimed'
$report = @(foreach ($group in $runs | Group-Object -Property $keys) {
    $first = $group.Group[0]
    $row = [ordered]@{}
    foreach ($key in $keys) { $row[$key] = $first.$key }
    $row.Runs = $group.Count
    foreach ($key in 'Samples','Low1Count','Low01Count','GpuSamples','CpuSamples','SubmissionFrames') {
        $row[$key] = if (!($group.Group | Where-Object { $null -eq $_.$key })) { [long]($group.Group | Measure-Object $key -Sum).Sum }
    }
    foreach ($key in $frameMetrics + $gpuMetrics + $cpuMetrics + $windowMetrics) {
        $values = @($group.Group | ForEach-Object { $_.$key } | Where-Object { $null -ne $_ } | Sort-Object)
        $row[$key] = $row["${key}Min"] = $row["${key}Max"] = $null
        if ($values.Count -ne $group.Count) { continue }
        $mid = $values.Count -shr 1
        $row[$key] = [math]::Round(($values[$mid] + $values[$values.Count-1-$mid]) / 2, 6)
        $row["${key}Min"] = $values[0]
        $row["${key}Max"] = $values[-1]
    }
    $row.AverageTarget = $row.AverageMargin = $row.Low1Target = $row.Low1Margin = $null
    if ($first.Resolution -eq '2560x1440') {
        if ($first.Scene -eq 'horde') {
            $row.Low1Target = @(180,165,144,120)[$first.Quality]
        } else {
            $row.AverageTarget = @(290,280,240,180)[$first.Quality]
            $row.AverageMargin = [math]::Round($row.AverageFps - $row.AverageTarget, 4)
            $row.Low1Target = @(240,210,180,144)[$first.Quality]
        }
        $row.Low1Margin = [math]::Round($row.Low1Fps - $row.Low1Target, 4)
    }
    $row.Directories = $group.Group.Directory -join ' | '
    [pscustomobject]$row
})
$report | Export-Csv -LiteralPath "$out/quality.csv" -Encoding utf8
ConvertTo-Json -Depth 6 -InputObject ([ordered]@{
    Statistic='Per-run median with min/max. FPS margins = measured minus target. Pixel coverage and visual quality are not evaluated.'
    Groups=$report; Runs=$runs; Rejected=$rejected
}) | Set-Content -LiteralPath "$out/quality.json" -Encoding utf8
Write-Host "Quality report: $out"
if (!$runs.Count) { throw 'No eligible runs remain.' }
$report | Select-Object Scene,Quality,Resolution,Runs,Samples,AverageFps,AverageMargin,Low1Fps,Low1Margin,Low01Fps,P99ms,frame_ms
