#requires -Version 7.0
[CmdletBinding(DefaultParameterSetName='Capture')]
param(
    [Parameter(ParameterSetName='Capture')][ValidateSet('roof','room','horde','waterfront')][string]$Scene='roof',
    [Parameter(ParameterSetName='Capture')][string]$Stage='build/profiles/performance/windows/x64/release/game',
    [ValidateRange(320,16384)][int]$Width=2560, [ValidateRange(240,16384)][int]$Height=1440,
    [ValidateRange(1,600)][int]$Warmup=30, [ValidateRange(3,600)][int]$Seconds=60,
    [string]$ExtraArgs='', [string]$PresentMon=$env:PRESENTMON_EXE,
    [Parameter(ParameterSetName='Capture')][switch]$PrepareOnly,
    [Parameter(ParameterSetName='Capture')][switch]$Uncapped,
    [Parameter(ParameterSetName='Capture')][switch]$AllowBackgroundDiagnostic,
    [Parameter(ParameterSetName='Capture')][switch]$VProf,
    [Parameter(ParameterSetName='Capture')][switch]$ClientProbe,
    [Parameter(ParameterSetName='Capture')][switch]$Trace,
    [Parameter(ParameterSetName='Capture')][switch]$PlayOverhead,
    [Parameter(ParameterSetName='Capture')][ValidateSet(-1,0,2)][int]$WaterfrontQueue=-1,
    [switch]$PresentOnly,
    [ValidateRange(0.01,60000)][double]$SlowMs=(1000.0/120),
    [Parameter(ParameterSetName='Capture')][switch]$Crowd,
    [Parameter(ParameterSetName='Capture')][string]$TrainingPack,
    [Parameter(ParameterSetName='Capture')][switch]$LocalSpecials,
    [Parameter(ParameterSetName='Capture')][ValidateSet('fixed','moving','combat')][string]$CrowdRoute='fixed',
    [Parameter(Mandatory,ParameterSetName='Compare')][string]$Baseline,
    [Parameter(Mandatory,ParameterSetName='Compare')][string]$Candidate,
    [Parameter(Mandatory,ParameterSetName='Summary')][string]$Summarize,
    [Parameter(Mandatory,ParameterSetName='Summary')][int]$ProcessId,
    [long]$BeginQpc=0, [long]$EndQpc=[long]::MaxValue,
    [string]$OutputDir
)
$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest
$root = Split-Path $PSScriptRoot
if ($PSBoundParameters.ContainsKey('WaterfrontQueue') -and $Scene -ne 'waterfront') {
    throw '-WaterfrontQueue requires -Scene waterfront'
}
if ($PresentOnly -and $PSCmdlet.ParameterSetName -eq 'Compare') { throw 'Present-only data cannot be compared as a baseline.' }
if ($LocalSpecials -and (!$Crowd -or !$ClientProbe -or $CrowdRoute -ne 'combat')) {
    throw 'LocalSpecials requires -Crowd -ClientProbe -CrowdRoute combat'
}
if ($ExtraArgs -match '(?i)(^|\s)-(perfplay|perftrace|perfdetail|perfcpu|dx11gputime)(\s|$)') { throw 'Use -PlayOverhead, -Trace or -ClientProbe for local timing.' }
if ($PlayOverhead) {
    if ($Trace -or $ClientProbe -or $VProf -or $TrainingPack -or $AllowBackgroundDiagnostic) {
        throw 'Light capture overhead must be measured independently on the isolated foreground baseline.'
    }
    $ExtraArgs += ' -perfplay'
}
if ($Crowd -and ($Scene -ne 'horde' -or $Seconds -lt 8 -or $Seconds -gt 20 -or $VProf)) {
    throw 'Crowd requires horde, 8 to 20 seconds and no VProf'
}
$boneProbe = $ExtraArgs -match '(?:^|\s)-perfbones(?:$|\s)'
if ($boneProbe -and !$ClientProbe) { throw '-perfbones requires -ClientProbe' }
$moving = $CrowdRoute -ne 'fixed'
if ($moving -and !$Crowd) { throw 'Moving routes require -Crowd' }
if ($TrainingPack) {
    if (!$moving) { throw 'TrainingPack requires a moving crowd route' }
    if ($Trace -or $ClientProbe -or $AllowBackgroundDiagnostic) { throw 'TrainingPack is for foreground benchmarks only' }
    $TrainingPack = (Resolve-Path -LiteralPath $TrainingPack).Path
    $ExtraArgs += ' -readonlyaddons "' + $TrainingPack + '"'
}
$routeSeconds = $Seconds
$preSpawn = $moving -and !$ClientProbe
if ($ClientProbe) {
    if ($Scene -ne 'horde' -or $Seconds -lt 8 -or $Seconds -gt 20 -or $VProf) {
        throw 'ClientProbe requires horde, 8 to 20 seconds after the trigger and no VProf'
    }
    $Trace = $true
}
if ($Trace) { $ExtraArgs += ' -perftrace' }
if ($Uncapped) { $ExtraArgs += ' -perfuncapped' }
if ($PSCmdlet.ParameterSetName -eq 'Capture' -and !$PrepareOnly -and
    (Test-Path -LiteralPath "$root/build/perf/stop-capture.flag")) {
    throw 'Capture queue stopped by build/perf/stop-capture.flag before launching the game.'
}
$frequency = [Diagnostics.Stopwatch]::Frequency
function Write-JsonFile($Value, $Path) { ConvertTo-Json -InputObject $Value -Depth 7 | Set-Content -LiteralPath $Path -Encoding utf8 }
function Get-TraceLoss([string]$Messages) {
    $lost = 0L
    foreach ($m in [regex]::Matches($Messages,'(?i)([\d,]+)\s+(?:ETW\s+)?(?:events?|buffers?)\s+(?:were |was )?lost')) {
        $lost += [long]$m.Groups[1].Value.Replace(',','')
    }
    return $lost
}
function Get-GameDiagnostics($Console, $Memory, $Markers, $Directory) {
    $detail = [ordered]@{ VProfRequested=[bool]$VProf; GpuRequested=($Trace -and $ExtraArgs -notmatch 'shaderapidx9') }
    if ($VProf) {
        $report = [regex]::Match($Console,'(?s)BEGIN VPROF REPORT.*?END VPROF REPORT')
        if ($report.Success) { $report.Value | Set-Content -LiteralPath "$Directory/vprof.txt" }
        if (!$Console.Contains('VProf enabled.') -or !$Console.Contains('VProf reset.') -or !$Console.Contains('VProf disabled.')) {
            $detail.VProfFailure = 'Missing VProf enable, reset or disable acknowledgement'
        } elseif (!$report.Success -or $report.Value.Contains('No samples')) {
            $detail.VProfFailure = 'VProf did not produce a complete report with samples'
        }
    }
    $samples = @($Memory | Where-Object { $_.Qpc -ge $Markers.BEGIN -and $_.Qpc -lt $Markers.END })
    if ($samples.Count) {
        $detail.PeakWorkingSetMiB = ($samples | Measure-Object WorkingSetMiB -Maximum).Maximum
        $detail.PeakPrivateMiB = ($samples | Measure-Object PrivateMiB -Maximum).Maximum
    }
    if ($Trace) {
        $threshold = $SlowMs.ToString([Globalization.CultureInfo]::InvariantCulture)
        & python "$PSScriptRoot/perf_trace.py" "$Directory/events.log" $Directory --pid $game.Id --begin $Markers.BEGIN --end $Markers.END --slow-ms $threshold
        if ($LASTEXITCODE) { throw 'Invalid performance trace' }
        $traceData = Get-Content -Raw -LiteralPath "$Directory/trace.json" | ConvertFrom-Json -AsHashtable
        foreach ($key in $traceData.Keys) { $detail[$key] = $traceData[$key] }
        if ($detail.GpuRequested -and !$traceData.GpuSamples) { $detail.GpuFailure = 'No valid GPU timestamps in trace' }
    }
    Write-JsonFile $detail "$Directory/diagnostics.json"
    return $detail
}
function Add-FrameContext($Result, $Segment, $Directory) {
    # A periodic engine marker supplies context only. Its frame number does
    # not necessarily identify the submitted image or its simulation tick.
    $records = @([regex]::Matches($Segment,'PERF_FRAME [^\r\n]+') | ForEach-Object {
        $fields = @{}
        foreach ($match in [regex]::Matches($_.Value,'(\w+)=([^\s]+)')) {
            $fields[$match.Groups[1].Value] = $match.Groups[2].Value
        }
        if ($fields.qpc -and $fields.frequency -and $fields.frame -and $fields.tick) {
            [pscustomobject]@{ Frame=[long]$fields.frame; Tick=[long]$fields.tick; Qpc=[long]$fields.qpc
                Frequency=[long]$fields.frequency; ThreadMode=$fields['thread_mode'] }
        }
    } | Sort-Object Qpc)
    $Result.EngineFrameMarkers = $records.Count
    if (!$records.Count) { return }
    $records | Export-Csv -LiteralPath "$Directory/engine-frames.csv"
    $Result.ThreadModes = @($records | Select-Object -ExpandProperty ThreadMode -Unique)
    $cursor = -1
    $contexts = @(foreach ($row in (Import-Csv -LiteralPath "$Directory/slow.csv" | Sort-Object { [long]$_.QPCTime })) {
        $qpc = [long]$row.QPCTime
        while ($cursor+1 -lt $records.Count -and $records[$cursor+1].Qpc -le $qpc) { ++$cursor }
        $context = [ordered]@{ PresentQpc=$qpc; Ms=[double]$row.msBetweenPresents; MarkerQpc=$null; MarkerFrame=$null; MarkerTick=$null; MarkerAgeMs=$null }
        if ($cursor -ge 0) {
            $r = $records[$cursor]
            $context.MarkerQpc = $r.Qpc; $context.MarkerFrame = $r.Frame; $context.MarkerTick = $r.Tick
            $context.MarkerAgeMs = 1000.0 * ($qpc-$r.Qpc) / $r.Frequency
        }
        if ($qpc -eq $Result.MaxQpc) { $Result.MaxFrameContext = $context }
        [pscustomobject]$context
    })
    $contexts | Export-Csv -LiteralPath "$Directory/slow-context.csv"
}
function Get-PerfSummary($Path, [int]$Target, [long]$Start, [long]$End, $Directory) {
    $rows = @(Import-Csv -LiteralPath $Path)
    if (!$rows.Count) { throw 'Empty PresentMon CSV' }
    foreach ($name in 'ProcessID','SwapChainAddress','msBetweenPresents','QPCTime','PresentMode','SyncInterval','Dropped') {
        if ($PresentOnly -and $name -in 'Dropped','PresentMode') { continue }
        if ($name -notin $rows[0].PSObject.Properties.Name) { throw "Missing PresentMon v1 column $name" }
    }
    $chains = @($rows | Where-Object { [int]$_.ProcessID -eq $Target -and [long]$_.QPCTime -ge $Start -and [long]$_.QPCTime -lt $End } |
        Group-Object SwapChainAddress | Sort-Object Count -Descending)
    if (!$chains.Count -or !$chains[0].Name) { throw "No presents for PID $Target in sample window" }
    if ($chains.Count -gt 1 -and $chains[1].Count -eq $chains[0].Count) { throw 'Ambiguous main swap chain' }
    $main = $chains[0].Group
    $times = [Collections.Generic.List[double]]::new()
    $slow = [Collections.Generic.List[object]]::new()
    $maxRow = $null; $sum = 0.0; $dropped = 0; $over16 = 0; $over33 = 0
    # Only intervals with both endpoints in this window are comparable.
    for ($i=1; $i -lt $main.Count; ++$i) {
        $r = $main[$i]; $ms = [double]$r.msBetweenPresents
        if (![double]::IsFinite($ms) -or $ms -le 0 -or [long]$r.QPCTime -le [long]$main[$i-1].QPCTime) { throw "Invalid frame at main-chain row $i" }
        if ($ms -gt 16.67) { ++$over16; $slow.Add($r) }
        if ($ms -gt 33.33) { ++$over33 }
        if (!$PresentOnly -and [int]$r.Dropped) { ++$dropped }
        if (!$maxRow -or $ms -gt [double]$maxRow.msBetweenPresents) { $maxRow = $r }
        $times.Add($ms); $sum += $ms
    }
    $n = $times.Count
    if (!$n) { throw 'No complete intervals on the main swap chain' }
    if ($PresentOnly) { $dropped = $null }
    $times.Sort()
    $low1 = [int][math]::Ceiling($n / 100.0); $low01 = [int][math]::Ceiling($n / 1000.0)
    function Get-LowFps([int]$Count) {
        $total = 0.0
        for ($j=$n-$Count; $j -lt $n; ++$j) { $total += $times[$j] }
        [math]::Round(1000.0 * $Count / $total, 3)
    }
    if (!$slow.Contains($maxRow)) { $slow.Add($maxRow) }
    if ($Directory) {
        $slow | Export-Csv -LiteralPath "$Directory/slow.csv"
        $main | Export-Csv -LiteralPath "$Directory/main-chain.csv"
    }
    [ordered]@{
        ProcessId=$Target; Chain=$chains[0].Name; Chains=@($chains | Select-Object Name,Count)
        Modes=@(if (!$PresentOnly) { $main | Group-Object PresentMode,SyncInterval | Select-Object Name,Count })
        PresentOnly=[bool]$PresentOnly
        SyncIntervals=@($main | Select-Object -ExpandProperty SyncInterval -Unique)
        Samples=$n; Dropped=$dropped; DurationSeconds=$sum/1000.0; FirstQpc=[long]$main[0].QPCTime; LastQpc=[long]$main[-1].QPCTime
        AverageFps=[math]::Round(1000.0*$n/$sum,3); Low1Fps=Get-LowFps $low1; Low01Fps=Get-LowFps $low01
        Low1Count=$low1; Low01Count=$low01; P50ms=$times[[math]::Ceiling($n*0.5)-1]; P95ms=$times[[math]::Ceiling($n*0.95)-1]; P99ms=$times[[math]::Ceiling($n*0.99)-1]
        P999ms=$times[[math]::Ceiling($n*0.999)-1]; MaxMs=$times[-1]; MaxQpc=[long]$maxRow.QPCTime
        Over16ms=$over16; Over33ms=$over33; Over16PerMinute=60000.0*$over16/$sum; Over33PerMinute=60000.0*$over33/$sum
    }
}
if (!$OutputDir) { $OutputDir = Join-Path $root "build/perf/$(Get-Date -Format yyyyMMdd-HHmmss-fff)-$Scene" }
$out = (New-Item -Path $OutputDir -ItemType Directory -Force).FullName
if ($PSCmdlet.ParameterSetName -eq 'Compare') {
    $limit = (Get-Content -Raw -LiteralPath "$root/tests/performance/thresholds.json" | ConvertFrom-Json).limits.frame
    if ($limit -isnot [ValueType] -or $limit -is [bool] -or ![double]::IsFinite($limit) -or $limit -lt 0) {
        throw 'Invalid frame regression threshold'
    }
    $metrics = 'AverageFps','Low1Fps','Low01Fps','P50ms','P95ms','P99ms','P999ms','MaxMs','Over16PerMinute','Over33PerMinute'
    $runs = @(foreach ($dir in $Baseline,$Candidate) {
        $run = Get-Content -Raw -LiteralPath "$dir/run.json" | ConvertFrom-Json -AsHashtable
        $summary = Get-Content -Raw -LiteralPath "$dir/summary.json" | ConvertFrom-Json -AsHashtable
        if ($run.Valid -isnot [bool] -or !$run.Valid -or $summary.Valid -isnot [bool] -or !$summary.Valid -or
            $run.Crowd -isnot [bool] -or $summary.Uncapped -isnot [bool] -or
            $run['Failure'] -or $run.VProf -or $run.Trace -or $run.ClientProbe -or $run.BackgroundDiagnostic -or
            $summary.VProf -or $summary.ClientProbe -or $summary.BackgroundDiagnostic -or $summary.BackgroundEnabled -or
            $run.GameExit -ne 0 -or $run.PresentMonExit -ne 0 -or $run.LostEvents -ne 0 -or !$run.HasCsv -or
            !$summary.CameraAligned -or !$summary.FocusPolls -or !$summary.EngineFocusSamples -or
            $summary.LostFocusPolls -ne 0 -or $summary.EngineFocusLosses -ne 0 -or
            $run.Command -match '(?:^|\s)-(?:perfplay|perftrace|perfbackground|perfstacks|perfbones)(?:\s|$)') {
            throw "Invalid or diagnostic run: $dir"
        }
        if ($run.CrowdRoute -ne $summary.CrowdRoute -or $run.CrowdRoute -notin 'fixed','moving','combat' -or
            ($run.Crowd -and ($run.Scene -ne 'horde' -or $summary.Created -ne 150 -or !$summary.HundredAlive -or $summary.HordeAlive.Minimum -lt 100 -or
             $summary.CrowdFront.Count -ne [math]::Ceiling($run.Seconds/2))) -or
            ($run.Scene -eq 'horde' -and $summary.HordeAlive.Maximum -lt 10) -or
            ($run.CrowdRoute -ne 'fixed' -and (!$run.Crowd -or $summary.Route.Points -ne $run.Seconds+1 -or
             $summary.Route.DistanceXY -lt 64 -or ($run.CrowdRoute -eq 'combat' -and $summary.Route.Shots -le 0)))) {
            throw "Invalid route or workload: $dir"
        }
        # Recompute using the original measurement window. Ignore no frame simply because it was slow.
        $measured = Get-PerfSummary "$dir/main-chain.csv" $run.ProcessId $run.Markers.BEGIN $run.Markers.END $null
        $span = ($run.Markers.END - $run.Markers.BEGIN) / $run.Frequency
        if ($measured.SyncIntervals.Count -ne 1 -or $measured.SyncIntervals[0] -ne '0' -or
            [math]::Abs($span - $run.Seconds) -gt 1 -or [math]::Abs($measured.DurationSeconds - $span) -gt 0.5 -or
            !$summary.ThreadModes.Count -or !$summary.SwapChain) { throw "Invalid capture window: $dir" }
        foreach ($key in $metrics + @('ProcessId','Samples','FirstQpc','LastQpc','Dropped')) {
            if (!$summary.Contains($key) -or $measured[$key] -ne $summary[$key]) {
                throw "Inconsistent $key in $dir"
            }
        }
        $identity = [ordered]@{}
        foreach ($key in 'Scene','Map','Machine','Video','ContentHash','Tool','Seconds','Warmup','Crowd','CrowdRoute','Command') {
            if ([string]::IsNullOrWhiteSpace($run[$key])) { throw "Missing $key in $dir" }
            $identity[$key] = $run[$key]
        }
        $identity.Command = $run.Command -replace '(?<=-testscript )perf_[0-9a-f]+\.txt','perf_ID.txt'
        $identity.Route = (Get-Content -Raw -LiteralPath "$dir/perf.txt") -replace '(?m)^echo [0-9a-f]+_PERF_','echo ID_PERF_'
        if ([string]::IsNullOrWhiteSpace($identity.Route)) { throw "Empty route in $dir" }
        $identity.Script = (Get-FileHash -LiteralPath "$dir/perf_load.nut").Hash
        $identity.Uncapped = $summary.Uncapped
        $identity.SwapChain = $summary.SwapChain
        $identity.ThreadModes = $summary.ThreadModes -join ','
        $identity.PresentModes = ($measured.Modes.Name | Sort-Object) -join ','
        [pscustomobject]@{ Identity=$identity; Data=$summary }
    })
    $a,$b = $runs
    foreach ($key in $a.Identity.Keys) {
        if ($a.Identity[$key] -cne $b.Identity[$key]) { throw "Mismatch in $key" }
    }
    foreach ($metric in 'PeakWorkingSetMiB','PeakPrivateMiB') {
        if ($a.Data['Diagnostics'] -and $b.Data['Diagnostics'] -and $a.Data.Diagnostics.Contains($metric) -and $b.Data.Diagnostics.Contains($metric)) {
            $metrics += $metric
            $a.Data[$metric] = $a.Data.Diagnostics[$metric]
            $b.Data[$metric] = $b.Data.Diagnostics[$metric]
        }
    }
    $comparison = foreach ($metric in $metrics) {
        $before = $a.Data[$metric]; $after = $b.Data[$metric]
        $delta = if ($before) { 100.0*($after-$before)/$before }
        # Positive degradation always means worse, independently of measurement units.
        $worse = switch ($metric) {
            { $_ -in 'AverageFps','Low1Fps' } { -$delta }
            { $_ -in 'P95ms','P99ms' } { $delta }
        }
        [pscustomobject]@{ Metric=$metric; Baseline=$before; Candidate=$after; Delta=$after-$before
            Percent=if ($before) { [math]::Round($delta,3) }
            Status=if ($null -eq $worse) { 'info' } elseif ($worse -gt $limit+1e-10) { 'fail' } else { 'pass' } }
    }
    $passed = !($comparison | Where-Object Status -eq 'fail')
    $comparison | Export-Csv -LiteralPath "$out/comparison.csv"
    Write-JsonFile ([ordered]@{ Baseline=$Baseline; Candidate=$Candidate; Scene=$a.Identity.Scene
        LimitPercent=$limit; Passed=$passed; Metrics=$comparison }) "$out/comparison.json"
    $comparison
    if (!$passed) { exit 2 }
    return
}
if (!$Summarize -and (Test-Path -LiteralPath "$out/run.json")) { throw 'Select a fresh capture directory to preserve previous evidence' }
if ($Summarize) {
    $result = Get-PerfSummary $Summarize $ProcessId $BeginQpc $EndQpc $out
    Write-JsonFile $result "$out/summary.json"
    return [pscustomobject]$result
}
$stage = (Resolve-Path -LiteralPath $Stage).Path
if (!$PrepareOnly -and $stage.StartsWith("$root\build\profiles\",[StringComparison]::OrdinalIgnoreCase)) {
    . "$PSScriptRoot/build-profiles.ps1"
    $profileName = [IO.Path]::GetRelativePath("$root/build/profiles",$stage).Split('\')[0]
    $profilePlan = Get-BuildProfile $profileName
    if ($stage -ne [IO.Path]::GetFullPath("$root/$($profilePlan.Directory)/game")) { throw 'Invalid profile stage' }
    node "$PSScriptRoot/check-runtime-layout.cjs" $profileName --ready
    if ($LASTEXITCODE) { throw 'Unverified benchmark profile' }
}
$exe = (Resolve-Path -LiteralPath "$stage/left4dead2.exe").Path
$gameDir = "$stage/left4dead2"
if (!(Test-Path -LiteralPath "$stage/bin/shaderapidx11.dll") -or !(Test-Path -LiteralPath "$gameDir/testscripts")) { throw 'Expected isolated DX11 stage' }
if (!$PrepareOnly -and (Get-Process -Name left4dead2 -ErrorAction SilentlyContinue)) { throw 'Close the running game before sampling' }
$map = if ($Scene -eq 'room') { 'c1m2_streets' } else { 'c1m1_hotel' }
$position = if ($Scene -eq 'room') { '2270.051514 5111.726562 448.03125' } else { '518 5632 2912' }
$angle = if ($Scene -eq 'room') { '3 0 0' } else { '9 -25 0' }
if ($Scene -eq 'waterfront') {
    # Front-facing view from the C5 trace, frame 11072. Eye height is 62 units.
    $map = 'c5m1_waterfront'
    $position = '-512.03 352.90 -371.35'
    $angle = '4.28 -129.27 0'
    $Warmup = [Math]::Max($Warmup, 24)
}
if ($Crowd) {
    $map = 'c1m2_streets'
    $position = '3130 4225 790'
    $angle = '11 0 0'
}
if ($TrainingPack) {
    $map = 'tgxl_day'
    $position = '-2580 -870 1290'
    $angle = '2 0 0'
}
$camera = "setpos_exact $position`nsetang_exact $angle"
# The first campaign map keeps control of the camera during its opening shot.
# Short diagnostic runs must still wait until the survivor owns the view.
if ($map -eq 'c1m1_hotel' -and $Warmup -lt 20) {
    Write-Host 'Allowing 20 seconds for the hotel introduction before positioning the camera.'
    $Warmup = 20
}
$setup = "god 1`nnoclip`nTest_Wait 1`n$camera"
$route = [Collections.Generic.List[string]]::new()
if ($boneProbe) { $route.Add('perf_bones_phase 1') }
if ($ClientProbe) {
    $route.Add("perf_detail_phase 1`nscript PerfLoad()`nTest_Wait 4`nscript PerfLoad()`nTest_Wait 4`nperf_detail_phase 2")
}
if ($Crowd -and !$preSpawn) { $route.Add('script PerfCrowd()') }
if ($moving) {
    # Return from the camera fixture to ordinary player movement and collision.
    $route.Add("noclip`nscript PerfRouteBegin()")
}
$step = if ($Crowd) { 2 } else { 5 }
for ($i=0; $i -lt $Seconds; $i+=$step) {
    $phase = [int](($i / 5) % 6)
    $delay = [math]::Min($step,$Seconds-$i)
    if ($Crowd) {
        if (!$i -and !$preSpawn) { $route.Add('director_force_panic_event') }
        if ($moving) {
            $route.Add('script PerfMovingSample()')
            # Replay the same input pattern. Contacts can alter the actual path.
            for ($j=0; $j -lt $delay; ++$j) {
                $index = ($i + $j) % 6
                if ($LocalSpecials) { $route.Add('script PerfSpecials()') }
                $key = @('forward','moveright','back','moveleft','forward','back')[$index]
                $yaw = @(0,18,-12,-20,8,0)[$index]
                $route.Add("setang_exact 5 $yaw 0`n+$key")
                if ($CrowdRoute -eq 'combat') {
                    if ($index -eq 0 -or $index -eq 3) { $route.Add('impulse 100') }
                    $route.Add("+attack`nTest_Wait 0.4`n-attack`nTest_Wait 0.6")
                } else {
                    $route.Add('Test_Wait 1')
                }
                $route.Add("-$key`nscript PerfRoutePoint()")
            }
            continue
        }
        $route.Add('script PerfCrowdSample()')
    } elseif ($Scene -eq 'waterfront') {
        if ($phase -eq 1 -or $phase -eq 3) { $route.Add('impulse 100') }
        $route.Add('script PerfLoad()')
    } elseif ($Scene -eq 'horde') {
        if (!$i) { $route.Add('director_force_panic_event') }
        if ($i % 15 -eq 0) { $route.Add('z_spawn mob') }
        $route.Add('script PerfLoad()')
    } else {
        if ($phase -eq 0) {
            $route.Add($camera)
            $route.Add("+forward`nTest_Wait 0.2`n-forward")
            $delay -= 0.2
        }
        if ($phase -eq 1 -or $phase -eq 4) { $route.Add('impulse 100') }
        if ($phase -eq 2) { $route.Add('setang_exact 8 45 0') }
        if ($phase -eq 3) { $route.Add('setang_exact 4 -60 0') }
        if ($phase -eq 5) { $route.Add($camera) }
    }
    $route.Add("Test_Wait $delay")
}
$id = [guid]::NewGuid().ToString('N').Substring(0,10)
$session = "L4D2_$id"
$template = Get-Content -Raw -LiteralPath "$root/tests/runtime/perf_route.txt"
if ($Scene -eq 'waterfront') { $template = $template.Replace('mat_queue_mode -1',"mat_queue_mode $WaterfrontQueue") }
if ($TrainingPack) { $template = $template.Replace('sv_cheats 1',"Test_SendKey \r`ngameui_hide`nsv_cheats 1") }
$vStart = if ($VProf) { "vprof_on`nTest_RunFrame`nTest_RunFrame`nvprof_reset`nTest_RunFrame`nTest_RunFrame" } else { '' }
$vStop = if ($VProf) { "vprof_generate_report`nTest_RunFrame`nTest_RunFrame`nvprof_off`nTest_RunFrame`nTest_RunFrame" } else { '' }
if ($ClientProbe) {
    $Seconds += 8
    $vStop = 'perf_detail_phase 0'
    if ($boneProbe) { $vStop += "`nperf_bones_phase 0" }
}
if ($preSpawn) {
    $vStart = "script PerfCrowd()`ndirector_force_panic_event`nTest_Wait 1"
}
$template = $template.Replace('@VPROF_START@',$vStart).Replace('@VPROF_STOP@',$vStop)
$template.Replace('@MAP@',$map).Replace('@WARMUP@',"$Warmup").Replace('@SETUP@',$setup).Replace('@CAMERA@',$camera).Replace('@ROUTE@',($route -join "`n")).Replace('echo PERF_',"echo ${id}_PERF_") | Set-Content -Encoding ascii -LiteralPath "$out/perf.txt"
Copy-Item -LiteralPath "$root/tests/runtime/perf_load.nut" -Destination $out
if ($Crowd) {
    Add-Content -LiteralPath "$out/perf_load.nut" -Encoding ascii -Value ("`n" + (Get-Content "$root/tests/runtime/perf_crowd.nut" -Raw))
}
if ($moving) {
    Add-Content -LiteralPath "$out/perf_load.nut" -Encoding ascii -Value ("`n" + (Get-Content "$root/tests/runtime/perf_moving.nut" -Raw))
}
if ($PrepareOnly) { return $out }
if ($LocalSpecials) {
    Add-Content -LiteralPath "$out/perf_load.nut" -Encoding ascii -Value ("`n" + (Get-Content "$root/tests/runtime/perf_specials.nut" -Raw))
}
if (!$PresentMon) { $PresentMon = "$root/build/tools/PresentMon.exe" }
$PresentMon = (Resolve-Path -LiteralPath $PresentMon).Path
if ($ExtraArgs -match '(?i)(^|\s)-perfbackground(\s|$)') { throw 'Use -AllowBackgroundDiagnostic to mark background runs' }
if ($ExtraArgs -match '(?i)(^|\s)[+-]vprof') { throw 'Use -VProf to mark diagnostic runs' }
if (!('PerfForeground' -as [type])) {
    Add-Type -TypeDefinition @'
using System;
using System.Runtime.InteropServices;
public static class PerfForeground {
    [DllImport("user32.dll")] static extern IntPtr GetForegroundWindow();
    [DllImport("user32.dll")] static extern uint GetWindowThreadProcessId(IntPtr window, out uint process);
    [DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr window);
    public static uint Owner() {
        uint process;
        GetWindowThreadProcessId(GetForegroundWindow(), out process);
        return process;
    }
}
'@
}
$background = if ($AllowBackgroundDiagnostic) { '-perfbackground' } else { '' }
$gameArgs = "-game left4dead2 -localbaseline -windowed -noborder -w $Width -h $Height -mat_vsync 0 -novid -nojoy -nobreakpad -testscript perf_$id.txt -condebug -conclearlog -perfmonitor $background +sv_lan 1 $ExtraArgs"
if ($TrainingPack) { $gameArgs = $gameArgs.Replace(' -localbaseline ', ' ') }
$meta = [ordered]@{ Scene=$Scene; Map=$map; Stage=$stage; Command=$gameArgs; Warmup=$Warmup; Seconds=$Seconds; Frequency=$frequency; StartUtc=[datetime]::UtcNow; Commit=(git -C $root rev-parse HEAD); Tool=(Get-Item -LiteralPath $PresentMon).VersionInfo.FileVersion }
if (!$meta.Tool) { $meta.Tool = [string](& $PresentMon --help 2>&1 | Select-Object -First 1) }
if (Test-Path -LiteralPath "$gameDir/steam.inf") { Copy-Item -LiteralPath "$gameDir/steam.inf" -Destination $out }
git -C $root status --short | Set-Content "$out/worktree.txt"
$artifacts = @($exe,"$stage/bin/engine.dll","$stage/bin/shaderapidx11.dll","$stage/bin/shaders/dx11_sm5.bin",$PresentMon)
$artifacts += @('launcher','tier0','vstdlib','vscript','filesystem_stdio','materialsystem') | ForEach-Object { "$stage/bin/$_.dll" }
$artifacts += @("$stage/left4dead2/bin/client.dll","$stage/left4dead2/bin/server.dll")
if ($ExtraArgs -match '(?:^|\s)-perfstacks(?:$|\s)') {
    $artifacts += @("$stage/bin/studiorender.dll","$stage/bin/tier0.dll","$stage/bin/vphysics.dll","$stage/bin/stdshader_dx9.dll")
}
Get-FileHash -LiteralPath $artifacts | Export-Csv "$out/hashes.csv"
$log = "$gameDir/console.log"; $cfg = "$gameDir/cfg/config_x64.cfg"; $scriptPath = "$gameDir/testscripts/perf_$id.txt"
$nut = "$gameDir/scripts/vscripts/perf_load.nut"
if (Test-Path -LiteralPath $cfg) { Copy-Item -LiteralPath $cfg -Destination "$out/config-before.cfg" }
if (Test-Path -LiteralPath $nut) { Copy-Item -LiteralPath $nut -Destination "$out/previous.nut" }
$game = $null; $pm = $null; $markers = [ordered]@{}
$focus = [Collections.Generic.List[object]]::new()
$memory = [Collections.Generic.List[object]]::new()
$nextMemory = 0L
$nextPoll = 0L
$reader = $null; $tail = ''
$content = @("$gameDir/pak01_dir.vpk")
if (!$TrainingPack) { $content += "$gameDir/maps/$map.bsp" }
$addonRoot = if ($TrainingPack) { $TrainingPack } else { $gameDir }
if (Test-Path "$addonRoot/addonlist.txt") { $content += "$addonRoot/addonlist.txt" }
if (Test-Path "$addonRoot/addons") {
    $content += @(Get-ChildItem "$addonRoot/addons" -Filter '*.vpk' -File -Recurse | Sort-Object FullName | ForEach-Object FullName)
}
$inventory = @(Get-FileHash -LiteralPath $content | ForEach-Object { "$($_.Hash) $([IO.Path]::GetRelativePath($gameDir,$_.Path))" })
$inventory | Set-Content "$out/content.txt" -Encoding utf8
$meta.ContentHash = (Get-FileHash "$out/content.txt").Hash
$meta.BackgroundDiagnostic = [bool]$AllowBackgroundDiagnostic
$meta.VProf = [bool]$VProf
$meta.Trace = [bool]$Trace
$meta.PlayOverhead = [bool]$PlayOverhead
$meta.ClientProbe = [bool]$ClientProbe
$meta.Crowd = [bool]$Crowd
$meta.CrowdRoute = $CrowdRoute.ToLowerInvariant()
$meta.LocalSpecials = [bool]$LocalSpecials
$meta.Valid = $false
try {
    # -conclearlog can target the update search path instead of this log.
    if (Test-Path -LiteralPath $log) { Move-Item -LiteralPath $log -Destination "$out/console-before.log" }
    Copy-Item -LiteralPath "$out/perf.txt" -Destination $scriptPath
    Copy-Item -LiteralPath "$out/perf_load.nut" -Destination $nut -Force
    Write-Host "Evidence: $out"
    $game = Start-Process -FilePath $exe -WorkingDirectory $stage -ArgumentList $gameArgs -PassThru -RedirectStandardOutput "$out/game.log" -RedirectStandardError "$out/game.err"
    if ($game.Path -ne $exe) { throw 'Unexpected game executable' }
    $meta.ProcessId = $game.Id
    # The CLI cannot always receive process-exit events without elevation.
    # Start two seconds before the sample, then allow the trace to drain.
    $pmArgs = "--process_id $($game.Id) --session_name $session --qpc_time --v1_metrics --no_console_stats --timed $($Seconds+5) --terminate_after_timed --output_file `"$out/frames.csv`""
    if ($PresentOnly) { $pmArgs += " --no_track_display --no_track_gpu" }
    $meta.PresentOnly = [bool]$PresentOnly
    $meta.PresentMonArgs = $pmArgs
    $deadline = [datetime]::UtcNow.AddSeconds($Warmup+$Seconds+150)
    while (!$game.WaitForExit(35)) {
        if ([datetime]::UtcNow -gt $deadline) { throw 'Game timed out' }
        if ($pm -and $pm.HasExited -and !$markers.Contains('END')) { throw "PresentMon exited early ($($pm.ExitCode)), see pm.err" }
        $now = [Diagnostics.Stopwatch]::GetTimestamp()
        if ($now -ge $nextMemory) {
            $nextMemory = $now + $frequency
            $game.Refresh()
            if (!$game.HasExited) {
                $memory.Add([pscustomobject]@{ Qpc=$now; WorkingSetMiB=$game.WorkingSet64 / 1MB; PrivateMiB=$game.PrivateMemorySize64 / 1MB })
            }
        }
        if ($now -ge $nextPoll) {
            $nextPoll = $now + [long]($frequency / 5)
            if (!$AllowBackgroundDiagnostic -and !$markers.Contains('BEGIN') -and !$markers.Contains('WARM') -and
                !$meta.Contains('ActivationAttempt')) {
                $game.Refresh()
                if ($game.MainWindowHandle -ne [IntPtr]::Zero) {
                    # One request at launch. Never take focus back from the user.
                    $meta.ActivationAttempt = [PerfForeground]::SetForegroundWindow($game.MainWindowHandle)
                }
            }
            $owner = [PerfForeground]::Owner()
            $focus.Add([pscustomobject]@{ Qpc=$now; OwnerPid=$owner; Foreground=($owner -eq $game.Id) })
            if (!$AllowBackgroundDiagnostic -and $markers.Contains('BEGIN') -and
                !$markers.Contains('END') -and $owner -ne $game.Id) {
                throw 'Focus lost during sampling. Capture stopped early. No automatic retry.'
            }
        }
        if ($markers.Count -eq 3) { continue }
        if (!$reader) {
            if (!(Test-Path -LiteralPath $log)) { continue }
            try {
                $stream = [IO.File]::Open($log, 'Open', 'Read', [IO.FileShare]::ReadWrite -bor [IO.FileShare]::Delete)
                $reader = [IO.StreamReader]::new($stream)
            } catch [IO.IOException] { continue }
        }
        $tail += $reader.ReadToEnd()
        foreach ($key in 'WARM','BEGIN','END') {
            if (!$markers.Contains($key) -and $tail.Contains("${id}_PERF_$key")) {
                $markers[$key] = [Diagnostics.Stopwatch]::GetTimestamp()
                Write-Host "PERF_$key $($markers[$key])"
                if ($key -eq 'WARM') {
                    if (!$AllowBackgroundDiagnostic -and [PerfForeground]::Owner() -ne $game.Id) {
                        throw 'Game is not in the foreground after warmup. PresentMon was not started.'
                    }
                    $pm = Start-Process -FilePath $PresentMon -ArgumentList $pmArgs -WindowStyle Hidden -PassThru -RedirectStandardOutput "$out/pm.log" -RedirectStandardError "$out/pm.err"
                }
            }
        }
        if ($tail.Length -gt 128) { $tail = $tail.Substring($tail.Length-128) }
    }
    $meta.GameExit = $game.ExitCode
    if ($Trace -or $PlayOverhead) {
        Move-Item -LiteralPath "$stage/perf_events_$($game.Id).log" -Destination "$out/events.log"
        if ($PlayOverhead) {
            if (!(Select-String -LiteralPath "$out/events.log" -Pattern '^PERF_PLAY .*active=1 ' -Quiet) -or
                (Get-Content "$out/events.log" -Tail 1) -notmatch '^PERF_END_SESSION written=\d+ dropped=0$') {
                throw 'Missing gameplay frames or incomplete light trace'
            }
        }
    }
    if ($ClientProbe) {
        if ($boneProbe) {
            Move-Item -LiteralPath "$stage/perf_bones_$($game.Id).csv" -Destination "$out/bones.csv"
        }
        if ($ExtraArgs -match '(?:^|\s)-perfstacks(?:$|\s)') {
            Move-Item -LiteralPath "$stage/perf_stacks_$($game.Id).csv" -Destination "$out/stacks.csv"
        }
    }
    $console = [IO.File]::ReadAllText($log)
    if ($markers.Contains('BEGIN') -and $markers.Contains('END')) {
        $meta.Diagnostics = Get-GameDiagnostics $console $memory $markers $out
    }
    if (!$pm) { throw 'Game exited before the warmup checkpoint' }
    if (!$pm.WaitForExit(12000)) { throw 'PresentMon did not finish after game exit' }
    $pm.WaitForExit() # Flush asynchronous stdout and stderr redirection.
    $meta.PresentMonExit = $pm.ExitCode
    if ($meta.GameExit -ne 0 -or $meta.PresentMonExit -ne 0) { throw 'Abnormal game or PresentMon exit' }
    $meta.LostEvents = Get-TraceLoss ([IO.File]::ReadAllText("$out/pm.err") + "`n" + [IO.File]::ReadAllText("$out/pm.log"))
    $meta.HasCsv = (Test-Path -LiteralPath "$out/frames.csv" -PathType Leaf) -and (Get-Item -LiteralPath "$out/frames.csv").Length -gt 0
    if ($meta.LostEvents -or !$meta.HasCsv) {
        throw "Incomplete PresentMon trace. Lost ETW events/buffers=$($meta.LostEvents), nonempty CSV=$($meta.HasCsv). See pm.err."
    }
    if (!$console.Contains("PERF_READY $map") -or $markers.Count -ne 3) { throw 'Missing map or timing checkpoint' }
    $span = ($markers.END - $markers.BEGIN) / $frequency
    if ([math]::Abs($span-$Seconds) -gt 1.0) { throw "Unexpected sample length $span s" }
    $result = Get-PerfSummary "$out/frames.csv" $game.Id $markers.BEGIN $markers.END $out
    $observations = @($focus | Where-Object { $_.Qpc -ge $markers.BEGIN -and $_.Qpc -lt $markers.END })
    $segment = $console.Substring($console.IndexOf("${id}_PERF_BEGIN")).Split("${id}_PERF_END")[0]
    $result.FocusPolls = $observations.Count
    $result.LostFocusPolls = @($observations | Where-Object { !$_.Foreground }).Count
    $engineFocus = [regex]::Matches($segment, 'PERF_FOCUS [^\r\n]+')
    $result.EngineFocusSamples = $engineFocus.Count
    $result.EngineFocusLosses = @($engineFocus | Where-Object { $_.Value -match '\b(?:active=0|foreground=0|minimized=1|waits=[1-9])' }).Count
    $result.BackgroundEnabled = @($engineFocus | Where-Object { $_.Value -match '\bbackground=1\b' }).Count
    $result.FpsLimit300 = @($engineFocus | Where-Object { $_.Value -match '\bfps_max=300(?:\.0+)?(?:\s|$)' }).Count
    $result.BackgroundDiagnostic = [bool]$AllowBackgroundDiagnostic
    $result.ClientProbe = [bool]$ClientProbe
    $result.CrowdRoute = $meta.CrowdRoute
    if ($moving) {
        $points = @([regex]::Matches($segment,'(?m)^PERF_ROUTE tick=(\d+) x=(\S+) y=(\S+) z=(\S+) fx=(\S+) fy=(\S+) shots=(\d+) hits=(\d+) light=([01])') | ForEach-Object {
            [pscustomobject]@{
                Tick=[int]$_.Groups[1].Value; X=[double]$_.Groups[2].Value; Y=[double]$_.Groups[3].Value
                Z=[double]$_.Groups[4].Value; ForwardX=[double]$_.Groups[5].Value; ForwardY=[double]$_.Groups[6].Value
                Shots=[int]$_.Groups[7].Value; Hits=[int]$_.Groups[8].Value; Light=[int]$_.Groups[9].Value
            }
        })
        $points | Export-Csv "$out/route.csv"
        if ($points.Count -ne ($routeSeconds + 1)) { throw 'Incomplete PERF_ROUTE points' }
        $distance = 0.0
        for ($j=1; $j -lt $points.Count; ++$j) {
            $a=$points[$j-1]; $b=$points[$j]
            if ($a.Tick -ge $b.Tick) { throw 'Route tick did not advance' }
            $distance += [math]::Sqrt([math]::Pow($b.X-$a.X,2)+[math]::Pow($b.Y-$a.Y,2))
        }
        if ($distance -lt 64) { throw 'Missing player movement' }
        if ($CrowdRoute -eq 'combat' -and !$points[-1].Shots) { throw 'Missing host combat events' }
        $result.Route = [ordered]@{ Points=$points.Count; DistanceXY=$distance; Shots=$points[-1].Shots
            Hits=$points[-1].Hits; LightSamples=@($points | Where-Object Light).Count }
    }
    $result.VProf = [bool]$VProf
    $result.Diagnostics = $meta.Diagnostics
    $result.Valid = $false
    $poses = [regex]::Matches($console, '(?m)^setpos ([-.\d]+) ([-.\d]+) ([-.\d]+);setang ([-.\d]+) ([-.\d]+) ([-.\d]+)')
    $result.Poses = @($poses | ForEach-Object { $_.Value })
    $expected = [double[]](($position + ' ' + $angle) -split ' ')
    $expected[2] += 62 # getpos returns the eye, setpos_exact takes the player origin.
    $result.CameraAligned = $poses.Count -ge 2
    if ($poses.Count) {
        $checkPoses = if ($Scene -eq 'waterfront') { $poses } else { $poses[0] }
        foreach ($pose in $checkPoses) {
            for ($j=0; $j -lt 6; ++$j) {
                if ([math]::Abs([double]$pose.Groups[$j+1].Value - $expected[$j]) -gt 1) { $result.CameraAligned = $false }
            }
        }
    }
    $result.SwapChain = [regex]::Match([IO.File]::ReadAllText("$out/game.log"), 'swap chain \d+x\d+, vsync \d').Value
    $startup = [IO.File]::ReadAllText("$out/game.log")
    $adapter = [regex]::Match($startup,'DX11: adapter [^\r\n]+').Value
    $meta.Machine = "$((Get-ItemProperty 'HKLM:\HARDWARE\DESCRIPTION\System\CentralProcessor\0').ProcessorNameString.Trim()) / $adapter"
    $meta.Video = [regex]::Match($console,'(?ms)^m_nForceAnisotropicLevel: .*?^shadowdepthtexture: [^\r\n]+').Value
    $result.QualityConfirmed = $meta.Video -match '(?m)^aasamples: 8\b' -and
        $meta.Video -match '(?m)^m_nForceAnisotropicLevel: 16\b' -and
        $meta.Video -match '(?m)^skipMipLevels: -1\b' -and
        $meta.Video -match 'DISABLE_SPECULAR: false' -and $meta.Video -match 'shadowdepthtexture: true' -and
        $startup.Contains("display $($Width)x$Height, color/depth 8x, flip 1x")
    if (!$adapter -or !$meta.Video) { throw 'Missing GPU or material settings' }
    if ($TrainingPack) {
        $mounted = [regex]::Match($console,'Addons: read-only list [^\r\n]+ accepted=(\d+) skipped=0\b')
        $result.Mounted = [int]$mounted.Groups[1].Value
        if (!$result.Mounted -or $result.Mounted -ne @(Get-ChildItem "$addonRoot/addons" -Filter '*.vpk' -File -Recurse).Count) {
            throw 'Training pack not fully mounted'
        }
    }
    if ($Crowd) {
        $result.Created = [int][regex]::Match($console,'PERF_CROWD created=(\d+)').Groups[1].Value
        if ($result.Created -ne 150) { throw "Expected 150 successful spawns, got $($result.Created)" }
    }
    Add-FrameContext $result $segment $out
    Write-JsonFile $result "$out/summary.json"
    if ([math]::Abs($result.DurationSeconds-$span) -gt 0.5) { throw 'Main swap chain does not cover the sample' }
    if ($AllowBackgroundDiagnostic -and (!$engineFocus.Count -or $result.BackgroundEnabled -ne $engineFocus.Count)) {
        throw 'Background diagnostics unavailable. Rebuild engine.dll with Xmake --perf_background=y and restage the client.'
    }
    if (!$engineFocus.Count) { throw 'No PERF_FOCUS samples. Rebuild and restage engine.dll with -perfmonitor support.' }
    $result.Uncapped = [bool]$Uncapped
    if ($Uncapped) {
        if (@($engineFocus | Where-Object { $_.Value -notmatch '\bfps_max=0(?:\.0+)?(?:\s|$)' }).Count) {
            throw 'Engine did not confirm fps_max=0 throughout the sample'
        }
    } elseif ($result.FpsLimit300 -ne $engineFocus.Count) { throw 'Engine did not confirm fps_max=300 throughout the sample' }
    if (!$AllowBackgroundDiagnostic -and $result.BackgroundEnabled) { throw 'Background mode unexpectedly active in a foreground run' }
    if (!$AllowBackgroundDiagnostic -and ($result.SyncIntervals.Count -ne 1 -or $result.SyncIntervals[0] -ne '0')) {
        throw 'Expected SyncInterval=0 on every main-chain Present'
    }
    if ($result.SwapChain -ne "swap chain ${Width}x${Height}, vsync 0") { throw 'Unexpected DX11 swap chain resolution or sync mode' }
    if (!$result.CameraAligned) { throw 'View differs from the reference camera. Inspect getpos and increase -Warmup.' }
    if ($Scene -eq 'waterfront' -and ($result.ThreadModes.Count -ne 1 -or
        ($WaterfrontQueue -ne -1 -and [int]$result.ThreadModes[0] -ne $WaterfrontQueue))) {
        throw 'Material queue mode differs from the requested mode or changed during sampling.'
    }
    if ($Scene -in 'horde','waterfront') {
        $loads = @([regex]::Matches($console,'PERF_LOAD frame=(\d+) playerTick=(\d+) time=([\d.]+) alive=(\d+) entities=(\d+) survivors=(\d+)') | ForEach-Object {
            [pscustomobject]@{ Frame=[int]$_.Groups[1].Value; PlayerTick=[int]$_.Groups[2].Value; ServerSeconds=[double]$_.Groups[3].Value; Alive=[int]$_.Groups[4].Value; Entities=[int]$_.Groups[5].Value; Survivors=[int]$_.Groups[6].Value }
        })
        $loads | Export-Csv "$out/load.csv"
        $loadDuration=$Seconds
        if ($ClientProbe) {
            $loads = @($loads | Select-Object -Skip 2)
            $loadDuration -= 8
        }
        if ($loads.Count -lt [math]::Ceiling($loadDuration/$step) -or
            ($Scene -eq 'horde' -and ($loads | Measure-Object Alive -Maximum).Maximum -lt 10)) { throw 'Missing or insufficient live horde load' }
        if ($Crowd) {
            $front = @([regex]::Matches($console,'PERF_CROWD front=(\d+)') | ForEach-Object { [int]$_.Groups[1].Value })
            if ($front.Count -ne $loads.Count) { throw 'Incomplete crowd observations' }
            $result.CrowdFront = $front
            $result.HundredAlive = ($loads | Measure-Object Alive -Minimum).Minimum -ge 100
        }
        $result.HordeAlive = $loads | Measure-Object Alive -Minimum -Maximum -Average | Select-Object Minimum,Maximum,Average
    }
    $focused = $observations.Count -gt 0 -and !$result.LostFocusPolls -and !$result.EngineFocusLosses
    $meta.Valid = $result.Valid = $focused -and !$PresentOnly -and !$Trace -and !$PlayOverhead -and !$AllowBackgroundDiagnostic -and !$VProf -and
        $ExtraArgs -notmatch '(?:^|\s)-perfstacks(?:\s|$)' -and !$meta.Diagnostics.Contains('GpuFailure')
    if ($Crowd -and !$ClientProbe) {
        $meta.Valid = $result.Valid = $result.Valid -and $result.HundredAlive
        $result.BaselineEligible = $result.Valid -and $result.QualityConfirmed -and $CrowdRoute -eq 'combat' -and
            $Uncapped -and $Width -eq 2560 -and $Height -eq 1440 -and $front.Count -eq [math]::Ceiling($Seconds/2)
        $result.Meets300And120 = $result.BaselineEligible -and $result.AverageFps -ge 300 -and $result.Low1Fps -ge 120
    }
    if ($Uncapped) { $result.Meets600And300 = $result.Valid -and $result.AverageFps -ge 600 -and $result.Low1Fps -ge 300 }
    Write-JsonFile $result "$out/summary.json"
    if (!$focused -and !$AllowBackgroundDiagnostic) { throw 'Focus lost during sampling. Raw capture retained, invalid for comparison.' }
    if ($meta.Diagnostics.Contains('VProfFailure')) { throw $meta.Diagnostics.VProfFailure }
    if ($meta.Diagnostics.Contains('GpuFailure')) { throw $meta.Diagnostics.GpuFailure }
    if ($Trace -and !$AllowBackgroundDiagnostic) {
        $meta.Markers = $markers
        Write-JsonFile $meta "$out/run.json"
        & python "$PSScriptRoot/perf_review.py" $out | Out-Host
        if ($LASTEXITCODE) { throw 'Incomplete diagnostic capture, see coverage.json' }
    }
    [pscustomobject]$result
} catch {
    $meta.Failure = $_.Exception.Message
    throw
} finally {
    if ($reader) { $reader.Dispose() }
    if ($pm -and (!$pm.HasExited -or $meta.Contains('Failure'))) {
        # Never touch the default PresentMon session or another profiler.
        # Stop the unique logger before killing its consumer so ETW can drain.
        & logman.exe query $session -ets *> "$out/session-query.log"
        if ($LASTEXITCODE -eq 0) {
            & logman.exe stop $session -ets *> "$out/session-stop.log"
            $meta.TraceStopExit = $LASTEXITCODE
            if ($LASTEXITCODE) { Write-Warning "Failed to stop ETW session $session. See session-stop.log" }
            if (!$pm.HasExited) { $null = $pm.WaitForExit(3000) }
        }
    }
    foreach ($p in $game,$pm) { if ($p -and !$p.HasExited) { $p.Kill(); $p.WaitForExit() } }
    $meta.Markers = $markers; $meta.EndUtc = [datetime]::UtcNow
    $focus | Export-Csv -LiteralPath "$out/focus.csv"
    $memory | Export-Csv -LiteralPath "$out/memory.csv"
    Write-JsonFile $meta "$out/run.json"
    if (($Trace -or $PlayOverhead) -and $game -and $game.HasExited) {
        foreach ($kind in 'fault','events') {
            $source = "$stage/perf_${kind}_$($game.Id).log"
            if (Test-Path -LiteralPath $source) { Move-Item -LiteralPath $source -Destination "$out/$kind.log" }
        }
    }
    if (Test-Path -LiteralPath $log) { Copy-Item -LiteralPath $log -Destination "$out/console.log" }
    if (Test-Path -LiteralPath $cfg) { Copy-Item -LiteralPath $cfg -Destination "$out/config-after.cfg" }
    if (Test-Path -LiteralPath "$out/config-before.cfg") { Copy-Item -LiteralPath "$out/config-before.cfg" -Destination $cfg -Force }
    if (Test-Path -LiteralPath "$out/previous.nut") { Copy-Item -LiteralPath "$out/previous.nut" -Destination $nut -Force }
    elseif (Test-Path -LiteralPath $nut) { Remove-Item -LiteralPath $nut }
    if (Test-Path -LiteralPath $scriptPath) { Remove-Item -LiteralPath $scriptPath }
}
