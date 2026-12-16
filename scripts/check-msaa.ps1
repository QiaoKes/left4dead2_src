#requires -Version 7.0
param([ValidateSet(2,4,8)][int[]]$Modes=@(2,4,8))
$ErrorActionPreference='Stop'
if (Get-Process left4dead2 -ErrorAction SilentlyContinue) { throw 'Game already running' }
$root=Split-Path $PSScriptRoot
$stage=(Resolve-Path "$root/build/windows/x64/release/game").Path
$mod="$stage/left4dead2"
$id='aa_'+[guid]::NewGuid().ToString('N').Substring(0,10)
$out=(New-Item -ItemType Directory "$root/build/test-results/$id").FullName
Write-Host $out
$log="$mod/console.log"
$scriptPath="$mod/testscripts/$id.txt"
$command="-game left4dead2 -localbaseline -insecure -windowed -noborder -w 2560 -h 1440 -novid -nojoy -nobreakpad -testscript $id.txt -condebug -dx11stats -dx11gputime -nomouse +sv_lan 1"
$modules='shaderapidx11.dll','materialsystem.dll','gameui.dll'
foreach ($name in $modules) {
    if ((Get-FileHash "$stage/bin/$name").Hash -ne (Get-FileHash "$stage/../$name").Hash) { throw "Stale module $name" }
}
Get-FileHash ($modules | ForEach-Object { "$stage/bin/$_" }) | Export-Csv "$out/modules.csv"
$start=@"
Test_Wait 6
Test_SendKey \r
Test_Wait 2
"@
$street=@"
map c1m2_streets coop
Test_WaitForCheckPoint FinishedMapLoad once
Test_Wait 4
sv_cheats 1
unpause
Test_Wait 2
director_stop
sb_stop 1
ent_remove_all infected
god 1
r_drawviewmodel 0
mat_force_tonemap_scale 1
mat_grain_scale_override 0
noclip
Test_Wait 1
setpos_exact 260 3050 520
setang_exact -10 90 0
Test_Wait 2
"@
function Invoke-AAClient($run,$scenario) {
    $scenario | Set-Content $scriptPath -Encoding ascii
    Copy-Item $scriptPath "$out/$run.txt"
    $p=Start-Process "$stage/left4dead2.exe" -WindowStyle Hidden -WorkingDirectory $stage -ArgumentList $command -PassThru -RedirectStandardOutput "$out/$run.log" -RedirectStandardError "$out/$run.err"
    if (!$p.WaitForExit(160000)) { $p.Kill(); $p.WaitForExit(); throw "Timeout $run" }
    Copy-Item "$mod/cfg/video.txt" "$out/$run-video.txt"
    Move-Item $log "$out/$run-console.log"
    if ($p.ExitCode -ne 0 -or !(Select-String -LiteralPath "$out/$run-console.log" -SimpleMatch 'AA_DONE' -Quiet)) { throw "Client failed $run $($p.ExitCode)" }
}
foreach ($name in 'config.cfg','video.txt') { Copy-Item "$mod/cfg/$name" "$out/$name" }
if (Test-Path $log) { Move-Item $log "$out/previous.log" }
try {
    $sequence=foreach ($n in (@(1)+$Modes)) {
@"
Test_VideoAA $n
mat_savechanges
Test_Wait 3
mat_configcurrent
getpos
echo AA_BEGIN_$n
Test_Wait 6
echo AA_END_$n
jpeg ${id}_$n 100
Test_WaitForCheckPoint screenshot
Test_Wait 0.3
"@
    }
    Invoke-AAClient 'switch' (@($start,$street)+$sequence+@('echo AA_DONE','disconnect','Test_Wait 1','quit') -join "`n")
    $last=$Modes[-1]
    if ((Get-Content "$out/switch-video.txt" -Raw) -notmatch """setting.mat_antialias""\s+""$last""") { throw 'AA not saved' }
    Invoke-AAClient 'restart' @"
$start
mat_configcurrent
$street
changelevel c1m1_hotel
Test_WaitForCheckPoint FinishedMapLoad
Test_Wait 5
mat_configcurrent
jpeg ${id}_hotel 100
Test_WaitForCheckPoint screenshot
Test_Wait 0.3
echo AA_DONE
disconnect
Test_Wait 1
quit
"@
} finally {
    foreach ($name in 'config.cfg','video.txt') { Copy-Item "$out/$name" "$mod/cfg/$name" -Force }
    if (Test-Path $scriptPath) { Remove-Item -LiteralPath $scriptPath }
    if (Test-Path $log) { Move-Item $log "$out/unfinished.log" }
    if (Test-Path "$out/previous.log") { Move-Item "$out/previous.log" $log }
    foreach ($shot in Get-ChildItem "$mod/screenshots/${id}_*.jpg") { Move-Item $shot.FullName "$out/$($shot.Name.Substring($id.Length+1))" }
}
$console=Get-Content "$out/switch-console.log" -Raw
$startup=Get-Content "$out/switch.log" -Raw
$restart=Get-Content "$out/restart-console.log" -Raw
foreach ($run in 'switch','restart') {
    $diag=Get-Content "$out/$run.log" -Raw
    if ($diag -notmatch 'ShaderAPI: connected shaderapidx11\.dll' -or
        $diag -notmatch 'failed 0, distinct failures 0, rejected batches 0\.') { throw "Check device failures $run" }
}
if (([regex]::Matches($restart,"(?m)^aasamples: $last\b")).Count -ne 2 -or
    !(Select-String -LiteralPath "$out/restart.log" -SimpleMatch "color/depth ${last}x, flip 1x" -Quiet) -or
    !(Test-Path "$out/hotel.jpg")) { throw 'Restart or map transition failed' }
$poses=[regex]::Matches($console,'(?m)^setpos .*;setang .*')
if ($poses.Count -ne 1+$Modes.Count -or @($poses.Value | Sort-Object -Unique).Count -ne 1) { throw 'Camera moved' }
$summary=foreach ($n in (@(1)+$Modes)) {
    $section=[regex]::Match($console,"(?s)AA_BEGIN_$n\b(.*?)AA_END_$n\b").Groups[1].Value
    $before=$startup+$console.Substring(0,$console.IndexOf("AA_BEGIN_$n"))
    if ([regex]::Matches($before,'color/depth (\d+)x, flip 1x')[-1].Groups[1].Value -ne "$n" -or
        [regex]::Matches($before,'aasamples: (\d+)')[-1].Groups[1].Value -ne "$n" -or
        !(Test-Path "$out/$n.jpg")) { throw "Missing MSAA evidence $n" }
    $stats=[regex]::Matches($section,'p50=([\d.]+) p99=([\d.]+) ms, local VRAM=(\d+)') | Select-Object -Skip 1
    $gpu=[regex]::Matches($section,'frame_ms=([\d.]+)') | Select-Object -Skip 1
    if (!$stats -or !$gpu) { throw "No complete measurement $n" }
    function Get-BlockMean($rows,$index) {
        [math]::Round((($rows | ForEach-Object { [double]$_.Groups[$index].Value }) | Measure-Object -Average).Average,3)
    }
    [pscustomobject]@{Samples=$n;GpuMs=Get-BlockMean $gpu 1;PresentP50Ms=Get-BlockMean $stats 1;PresentP99Ms=Get-BlockMean $stats 2;LocalMiB=Get-BlockMean $stats 3}
}
$summary | Export-Csv "$out/summary.csv"
$summary | Format-Table
