#requires -Version 7.0
# Compare like-for-like map/menu transitions within one local client.
param([ValidateRange(1,5)][int]$Reloads=3)
$ErrorActionPreference='Stop'
if (Get-Process left4dead2 -ErrorAction SilentlyContinue) { throw 'Client already running' }
$root=Split-Path $PSScriptRoot
$stage=(Resolve-Path "$root/build/profiles/dev/windows/x64/release/game").Path
$mod="$stage/left4dead2"
$id='stability_'+[guid]::NewGuid().ToString('N').Substring(0,10)
$out=(New-Item -ItemType Directory "$root/build/test-results/$id").FullName
Write-Output $out
$scenario="$mod/testscripts/$id.txt"
$scriptFile="$mod/scripts/vscripts/$id.nut"
$command="-game left4dead2 -localbaseline -windowed -w 960 -h 540 -novid -nojoy -nomouse -nobreakpad -testscript $id.txt -condebug -dx11stats -perfbackground +sv_lan 1"
$command | Set-Content "$out/args.txt"
Get-FileHash "$stage/bin/shaderapidx11.dll","$stage/bin/engine.dll","$mod/bin/server.dll" | Export-Csv "$out/modules.csv"
$files='console.log','cfg/video_x64.txt','cfg/config_x64.cfg'
foreach ($f in $files) {
    if (Test-Path "$mod/$f") { Copy-Item "$mod/$f" "$out/previous-$(Split-Path $f -Leaf)" }
}
$samples=[Collections.Generic.List[object]]::new()
$p=$null
try {
    Copy-Item "$root/tests/runtime/stability.nut" $scriptFile
    $source=(Get-Content "$root/tests/runtime/stability.txt" -Raw).Replace('SCRIPT_NAME',$id)
    $loop=[regex]::Match($source,'(?s)// BEGIN_RELOAD\r?\n(.*?)// END_RELOAD')
    if (!$loop.Success) { throw 'Missing reload block' }
    $blocks=foreach ($i in 1..$Reloads) { $loop.Groups[1].Value.Replace('_INDEX',"_$i") }
    $source.Replace($loop.Value,($blocks -join "`n")).Replace('jpeg ',"jpeg $($id)_") |
        Set-Content $scenario -Encoding ascii
    Copy-Item $scenario,$scriptFile $out
    [IO.File]::WriteAllText("$mod/console.log",'')
    $p=Start-Process "$stage/left4dead2.exe" -WorkingDirectory $stage -WindowStyle Hidden -ArgumentList $command -PassThru -RedirectStandardOutput "$out/game.log" -RedirectStandardError "$out/game.err"
    $timer=[Diagnostics.Stopwatch]::StartNew()
    while (!$p.WaitForExit(500)) {
        if ($timer.Elapsed.TotalSeconds -gt 200+60*$Reloads) { throw 'Local stability scenario timed out' }
        $p.Refresh()
        $samples.Add([pscustomobject]@{utc=[datetime]::UtcNow.ToString('o'); privateMiB=[math]::Round($p.PrivateMemorySize64 / 1MB); handles=$p.HandleCount})
    }
    $p.ExitCode | Set-Content "$out/exit.txt"
    if ($p.ExitCode -ne 0) { throw "Client exit $($p.ExitCode)" }
} finally {
    if ($p -and !$p.HasExited) { $p.Kill(); $p.WaitForExit() }
    try {
        $samples | Export-Csv "$out/memory.csv"
        Copy-Item "$mod/console.log" $out
        foreach ($image in Get-ChildItem "$mod/screenshots/$($id)_*.jpg") {
            Move-Item -LiteralPath $image.FullName -Destination "$out/$($image.Name.Substring($id.Length+1))"
        }
    } finally {
        foreach ($f in $files) {
            $backup="$out/previous-$(Split-Path $f -Leaf)"
            if (Test-Path $backup) { Copy-Item -LiteralPath $backup -Destination "$mod/$f" -Force }
            elseif (Test-Path "$mod/$f") { Remove-Item -LiteralPath "$mod/$f" }
        }
        foreach ($file in $scenario,$scriptFile) {
            if (Test-Path $file) { Remove-Item -LiteralPath $file }
        }
    }
}
$logs="$out/console.log","$out/game.log","$out/game.err"
$vram=$null
$checkpoints=foreach ($line in Get-Content "$out/console.log") {
    if ($line -match '^Map: ') { $vram=$null }
    if ($line -match '^DX11: 300 Present intervals .*local VRAM=(\d+) MiB') { $vram=[int]$Matches[1] }
    if ($line -match "^Wrote 'screenshots/${id}_(\w+)\.jpg'") {
        $shot=$Matches[1]
        $time=(Get-Item "$out/$shot.jpg").LastWriteTimeUtc
        $point=$samples | Where-Object { [datetime]::Parse($_.utc).ToUniversalTime() -le $time } | Select-Object -Last 1
        [pscustomobject]@{shot=$shot; privateMiB=$point.privateMiB; handles=$point.handles; vramMiB=$vram}
        $vram=$null
    }
}
$checkpoints | Export-Csv "$out/checkpoints.csv"
if (!(Select-String -Path "$out/game.log" -Pattern 'ShaderAPI: connected shaderapidx11.dll' -SimpleMatch -Quiet)) { throw 'Unexpected backend' }
if (!(Select-String -Path "$out/game.log" -Pattern 'DX11: device stopped, frames [1-9]\d*, submitted [1-9]\d*, failed 0, distinct failures 0, rejected batches 0\.' -Quiet)) { throw 'Missing clean DX11 shutdown' }
if (Select-String -Path $logs -Quiet -Pattern 'fatal error|out of memory|unhandled exception|DXGI_ERROR_DEVICE_(REMOVED|HUNG|RESET)|AN ERROR HAS OCCURR?ED|column = \(\d+\) : error |DX11: cannot upload texture') {
    throw 'Runtime error in local stability scenario'
}
$actual=Get-Content "$out/console.log" | ForEach-Object { $_.Trim() } | Where-Object { $_ -match '^STABILITY_' }
$actual | Set-Content "$out/checkpoints.txt"
$street='c1m2_streets standing=4 down=0 dead=0'
$expected="FIRST $street",'HOTEL c1m1_hotel standing=4 down=0 dead=0',"RETURN $street","WIPE $street",
    'DEAD c1m2_streets standing=0 down=0 dead=4',"RESTART $street"
$shots='first','hotel','returned','restarted'
foreach ($i in 1..$Reloads) {
    $expected+="MENU_$i","RELOAD_$i $street"
    $shots+="menu_$i","reload_$i"
}
$expected+='DONE'
if (($actual -notmatch '^STABILITY_LOST$') -join '|' -ne 'STABILITY_'+($expected -join '|STABILITY_') -or
    ($actual -join '|') -notmatch 'STABILITY_WIPE.*STABILITY_LOST.*STABILITY_RESTART') { throw 'Unexpected map or wipe status' }
if (($checkpoints.shot -join '|') -ne ($shots -join '|')) { throw 'Incomplete resource checkpoints' }
foreach ($shot in $shots) {
    if (!(Get-Item "$out/$shot.jpg").Length) { throw "Missing screenshot $shot" }
}
Write-Output 'DX11 local cycle passed. Check menu images and memory samples separately.'
