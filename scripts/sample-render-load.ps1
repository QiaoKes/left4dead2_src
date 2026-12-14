#requires -Version 7.0
# Observe one already-running process. Never launch or change its scheduling.
[CmdletBinding()]
param(
    [Parameter(Mandatory)][ValidateRange(1,2147483647)][int]$ProcessId,
    [Parameter(Mandatory)][string]$OutputFile,
    [ValidateRange(1,600)][int]$Samples=10
)
$ErrorActionPreference='Stop'
$process=Get-Process -Id $ProcessId
$cores=[Environment]::ProcessorCount
$clock=[Diagnostics.Stopwatch]::Frequency
$previous=$null
$rows=for ($i=0; $i -le $Samples; ++$i) {
    if ($i) { Start-Sleep -Milliseconds 1000 }
    if ($process.HasExited) { break }
    $process.Refresh()
    $now=[Diagnostics.Stopwatch]::GetTimestamp()
    $cpu=$process.TotalProcessorTime.TotalSeconds
    $engines=@{}
    $dedicated=$null
    $shared=$null
    try {
        $counters=Get-CimInstance Win32_PerfRawData_GPUPerformanceCounters_GPUEngine -Filter "Name LIKE 'pid_${ProcessId}_%engtype_3D'"
        foreach ($counter in $counters) {
            if ($counter.Name.StartsWith("pid_${ProcessId}_")) { $engines[$counter.Name]=$counter }
        }
        $memory=@(Get-CimInstance Win32_PerfRawData_GPUPerformanceCounters_GPUProcessMemory -Filter "Name LIKE 'pid_${ProcessId}_%'" |
            Where-Object { $_.Name.StartsWith("pid_${ProcessId}_") })
        if ($memory.Count) {
            $dedicated=($memory | Measure-Object DedicatedUsage -Sum).Sum/1MB
            $shared=($memory | Measure-Object SharedUsage -Sum).Sum/1MB
        }
    } catch { Write-Warning "GPU counters unavailable: $_" }
    if ($process.HasExited) { break }
    if ($previous) {
        $interval=($now-$previous.qpc)/$clock
        $busy=foreach ($key in $engines.Keys) {
            $old=$previous.engines[$key]
            if (!$old) { continue }
            $elapsed=[long]$engines[$key].Timestamp_Sys100NS-[long]$old.Timestamp_Sys100NS
            $active=[long]$engines[$key].RunningTime-[long]$old.RunningTime
            if ($elapsed -gt 0 -and $active -ge 0 -and $active -le $elapsed) { 100*$active/$elapsed }
        }
        [pscustomobject]@{
            ProcessId=$ProcessId
            Qpc=$now
            Seconds=$interval
            CpuPercent=100*($cpu-$previous.cpu)/($interval*$cores)
            LogicalProcessors=$cores
            Busiest3DPercent=($busy | Measure-Object -Maximum).Maximum
            WorkingSetMiB=$process.WorkingSet64/1MB
            PrivateMiB=$process.PrivateMemorySize64/1MB
            DedicatedMiB=$dedicated
            SharedMiB=$shared
        }
    }
    $previous=@{qpc=$now;cpu=$cpu;engines=$engines}
}
if (!$rows) { throw 'No complete sampling interval.' }
$rows | Export-Csv -LiteralPath $OutputFile -NoClobber
