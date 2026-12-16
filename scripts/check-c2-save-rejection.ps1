#requires -Version 7.0
param([Parameter(Mandatory)][ValidatePattern('^[a-z0-9][a-z0-9-]{0,39}$')][string]$Run)
$ErrorActionPreference='Stop'
. "$PSScriptRoot/runtime-files.ps1"
if (Get-Process left4dead2,left4dead2_x64 -ErrorAction SilentlyContinue) { throw 'Client already running' }
$out=[IO.Path]::GetFullPath("$PSScriptRoot/../build/perf/install-$Run")
$root=Get-RuntimeFixtureRoot $out
$mod="$root/left4dead2"
$files=(Get-Content -Raw "$out/install.json" | ConvertFrom-Json).files
$sentinels=Get-Content -Raw "$out/sentinels.json" | ConvertFrom-Json
Assert-RuntimeFiles $root $files $sentinels
function Get-SaveInventory {
    foreach ($entry in Get-ChildItem -LiteralPath "$mod/save" -Force -Recurse | Sort-Object FullName) {
        if ($entry.Attributes -band [IO.FileAttributes]::ReparsePoint) { throw "Linked save entry $entry" }
        $digest=if ($entry.PSIsContainer) { 'directory' } else { (Get-FileHash -LiteralPath $entry.FullName).Hash }
        "$digest $([IO.Path]::GetRelativePath($mod,$entry.FullName))"
    }
}
foreach ($path in $mod,"$mod/save","$mod/testscripts") {
    if ([IO.File]::GetAttributes($path) -band [IO.FileAttributes]::ReparsePoint) { throw "Linked directory $path" }
}
$id='saveprobe_'+[guid]::NewGuid().ToString('N').Substring(0,10)
$dir=(New-Item -ItemType Directory "$out/$id").FullName
$log="$mod/console.log"
$scenario="$mod/testscripts/$id.txt"
if (Test-Path $scenario) { throw 'Scenario name collision' }
$command="-game left4dead2 -localbaseline -insecure -c1audit -maxplayers 1 -windowed -noborder -w 1280 -h 720 -novid -nojoy -nomouse -nobreakpad -testscript $id.txt -perfbackground -condebug +sv_lan 1"
$command | Set-Content "$dir/args.txt"
Write-Output $dir
$before=@(Get-SaveInventory)
$before | Set-Content "$dir/before.txt"
@('Test_Wait 6','Test_SendKey \r','Test_Wait 3','map c1m1_hotel coop',
  'Test_WaitForCheckPoint FinishedMapLoad once','Test_Wait 5','unpause','Test_Wait 2',
  'echo C2_BEGIN','maxplayers','sv_cheats',"save $id wait",'Test_Wait 1',
  "load $id",'Test_Wait 1','echo C2_END','disconnect','Test_Wait 1','quit') |
    Set-Content "$dir/scenario.txt" -Encoding ascii
Get-FileHash "$out/runtime.zip","$dir/scenario.txt","$root/bin64/engine.dll","$mod/bin64/server.dll" | Export-Csv "$dir/hashes.csv"
Copy-Item "$dir/scenario.txt" $scenario
$p=$null
if (Test-Path $log) { Move-Item -LiteralPath $log -Destination "$dir/previous.log" }
try {
    $p=Start-Process "$root/left4dead2_x64.exe" -WorkingDirectory $root -WindowStyle Hidden -ArgumentList $command -PassThru -RedirectStandardOutput "$dir/game.log" -RedirectStandardError "$dir/game.err"
    $null=$p.Handle
    if (!$p.WaitForExit(150000)) { throw 'Save rejection probe timed out' }
    $p.ExitCode | Set-Content "$dir/exit.txt"
    if ($p.ExitCode -ne 0) { throw "Client exit $($p.ExitCode)" }
} finally {
    if ($p -and !$p.HasExited) { $p.Kill(); $p.WaitForExit() }
    if (Test-Path $log) { Move-Item -LiteralPath $log -Destination "$dir/console.log" }
    if (Test-Path "$dir/previous.log") { Move-Item -LiteralPath "$dir/previous.log" -Destination $log }
    Remove-Item -LiteralPath $scenario
    Assert-RuntimeFiles $root $files $sentinels
}
$after=@(Get-SaveInventory)
$after | Set-Content "$dir/after.txt"
if (Compare-Object $before $after -CaseSensitive) { throw 'Save directory changed' }
& node "$PSScriptRoot/../tests/runtime/c2-save-rejection.cjs" "$dir/console.log"
if ($LASTEXITCODE -ne 0) { throw 'Missing native save/load rejection evidence' }
Write-Output 'Native multiplayer save and load rejected, save directory unchanged'
