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
$id='audit_'+[guid]::NewGuid().ToString('N').Substring(0,10)
$dir=(New-Item -ItemType Directory "$out/$id").FullName
$log="$mod/console.log"
$scenario="$mod/testscripts/$id.txt"
if (Test-Path $scenario) { throw 'Scenario name collision' }
$command="-game left4dead2 -localbaseline -insecure -c1audit -windowed -noborder -w 1280 -h 720 -novid -nojoy -nomouse -nobreakpad -testscript $id.txt -perfbackground -condebug +sv_lan 1"
$command | Set-Content "$dir/args.txt"
Write-Output $dir
Copy-Item "$PSScriptRoot/../tests/runtime/c1_audit_probe.txt" "$dir/scenario.txt"
Get-FileHash "$out/runtime.zip","$dir/scenario.txt","$root/bin64/engine.dll","$mod/bin64/server.dll" | Export-Csv "$dir/hashes.csv"
Copy-Item "$dir/scenario.txt" $scenario
$p=$null
if (Test-Path $log) { Move-Item -LiteralPath $log -Destination "$dir/previous.log" }
try {
    $p=Start-Process "$root/left4dead2_x64.exe" -WorkingDirectory $root -WindowStyle Hidden -ArgumentList $command -PassThru -RedirectStandardOutput "$dir/game.log" -RedirectStandardError "$dir/game.err"
    $null=$p.Handle
    if (!$p.WaitForExit(150000)) { throw 'Campaign probe timed out' }
    $p.ExitCode | Set-Content "$dir/exit.txt"
    if ($p.ExitCode -ne 0) { throw "Client exit $($p.ExitCode)" }
} finally {
    if ($p -and !$p.HasExited) { $p.Kill(); $p.WaitForExit() }
    if (Test-Path $log) { Move-Item -LiteralPath $log -Destination "$dir/console.log" }
    if (Test-Path "$dir/previous.log") { Move-Item -LiteralPath "$dir/previous.log" -Destination $log }
    Remove-Item -LiteralPath $scenario
    Assert-RuntimeFiles $root $files $sentinels
}
& node "$PSScriptRoot/c1-campaign-evidence.cjs" "$dir/console.log" --negative-control
if ($LASTEXITCODE -ne 0) { throw 'Invalid campaign negative control' }
