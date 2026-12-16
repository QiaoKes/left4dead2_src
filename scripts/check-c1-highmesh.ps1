#requires -Version 7.0
param([Parameter(Mandatory)][ValidatePattern('^[a-z0-9][a-z0-9-]{0,39}$')][string]$Run, [switch]$ForceBatch)
$ErrorActionPreference='Stop'
. "$PSScriptRoot/runtime-files.ps1"
if (Get-Process left4dead2,left4dead2_x64 -ErrorAction SilentlyContinue) { throw 'Client already running' }
$out=[IO.Path]::GetFullPath("$PSScriptRoot/../build/perf/install-$Run")
$root=Get-RuntimeFixtureRoot $out
$mod="$root/left4dead2"
$files=(Get-Content -Raw "$out/install.json" | ConvertFrom-Json).files
$sentinels=Get-Content -Raw "$out/sentinels.json" | ConvertFrom-Json
Assert-RuntimeFiles $root $files $sentinels
$id='density_'+[guid]::NewGuid().ToString('N').Substring(0,10)
$dir=(New-Item -ItemType Directory "$out/$id").FullName
$log="$mod/console.log"
$scenario="$mod/testscripts/$id.txt"
$nut="$mod/scripts/vscripts/$id.nut"
$template=Get-Content -Raw "$PSScriptRoot/../tests/runtime/c1_highmesh.txt"
$template=$template.Trim().Replace('SCRIPT_NAME',$id).Replace('jpeg ',"jpeg $($id)_")
$command="-game left4dead2 -localbaseline -insecure -windowed -noborder -w 1280 -h 720 -novid -nojoy -nomouse -nobreakpad -testscript $id.txt -condebug -perfbackground -dx11stats +sv_lan 1"
if ($ForceBatch) {
    $command += ' -testbatchlimit 512'
    $template = $template.Replace('r_lod 0', 'mat_softwareskin 1' + [Environment]::NewLine + 'r_lod 0')
}
$command | Set-Content "$dir/args.txt"
Write-Output $dir
if ((Test-Path $scenario) -or (Test-Path $nut)) { throw 'Scenario name collision' }
Copy-Item "$PSScriptRoot/../tests/runtime/c1_highmesh.nut" $nut
Copy-Item $nut "$dir/fixture.nut"
if (Test-Path $log) { Move-Item $log "$dir/previous.log" }
try {
    foreach ($phase in 'highmesh') {
        $pass=(New-Item -ItemType Directory "$dir/$phase").FullName
        $source=@('Test_Wait 6','Test_SendKey \r','Test_Wait 2','map c1m2_streets coop')
        $source+=$template.Replace('VISIT','highmesh')
        $source+="echo DENSITY_DONE_$phase",'disconnect','Test_Wait 1','quit'
        $source | Set-Content $scenario -Encoding ascii
        Copy-Item $scenario "$pass/scenario.txt"
        Assert-RuntimeFiles $root $files $sentinels
        Get-FileHash "$out/runtime.zip",$nut | Export-Csv "$pass/hashes.csv"
        $p=$null
        try {
            $p=Start-Process "$root/left4dead2_x64.exe" -WorkingDirectory $root -WindowStyle Hidden -ArgumentList $command -PassThru -RedirectStandardOutput "$pass/game.log" -RedirectStandardError "$pass/game.err"
            $null=$p.Handle
            $p.Id | Set-Content "$pass/pid.txt"
            if (!$p.WaitForExit(300000)) { throw 'Density test timed out' }
            $p.ExitCode | Set-Content "$pass/exit.txt"
            if ($p.ExitCode -ne 0) { throw "Client exit $($p.ExitCode)" }
        } finally {
            if ($p -and !$p.HasExited) { $p.Kill(); $p.WaitForExit() }
            if (Test-Path $log) { Move-Item $log "$pass/console.log" }
            foreach ($shot in Get-ChildItem "$mod/screenshots/$($id)_*.jpg") {
                Move-Item -LiteralPath $shot.FullName -Destination "$pass/$($shot.Name.Substring($id.Length+1))"
            }
            Assert-RuntimeFiles $root $files $sentinels
        }
        if (!(Select-String -LiteralPath "$pass/console.log" -Pattern "DENSITY_DONE_$phase" -SimpleMatch -Quiet)) { throw 'Missing end marker' }
    }
} finally {
    if (Test-Path "$dir/previous.log") { Move-Item "$dir/previous.log" $log }
    if (Test-Path $scenario) { Remove-Item -LiteralPath $scenario }
    Remove-Item -LiteralPath $nut
}
$counts = (Select-String -Path "$pass/console.log" -Pattern '^HIGHMESH (\d+)' | ForEach-Object { $_.Matches[0].Groups[1].Value }) -join ','
if ($counts -ne '0,96,96,0') { throw "Unexpected high mesh counts: $counts" }
if (!(Select-String -Path "$pass/game.log" -Pattern 'device stopped, .*rejected batches 0\.' -Quiet)) { throw 'Missing shutdown or rejected batches' }
if ($ForceBatch -and !(Select-String -Path "$pass/console.log","$pass/game.log" -Pattern 'STUDIO_BATCH .*batches=([2-9]|[1-9]\d+) limit=512' -Quiet)) { throw 'No split observed' }
if (Select-String -Path "$pass/console.log","$pass/game.log" -Pattern 'DX11: failed engine/preloadtexture' -Quiet) { throw 'DX11 texture preload failed' }
Write-Output "High mesh counts $counts"
