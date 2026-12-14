#requires -Version 7.0
param([ValidateSet('street_lighting')][string]$Scene='street_lighting', [switch]$Dx9,
      [ValidateSet(1280,2560)][int]$Width=1280, [ValidateSet(720,1440)][int]$Height=720)
$ErrorActionPreference='Stop'
if (Get-Process left4dead2 -ErrorAction SilentlyContinue) { throw 'A game client is already running.' }
$root=Split-Path $PSScriptRoot
$stage=(Resolve-Path "$root/build/windows/x64/release/game").Path
$mod="$stage/left4dead2"
$id='vis_'+[guid]::NewGuid().ToString('N').Substring(0,10)
$out=(New-Item -ItemType Directory "$root/build/perf/$Scene-$id").FullName
$flags=if ($Dx9) { '-shaderapi shaderapidx9.dll' } else { '-shaderapi shaderapidx11.dll' }
$source=Get-Content -LiteralPath "$root/tests/runtime/$Scene.txt" -Raw
$source=$source.Replace('director_stop',"director_stop`nmat_force_tonemap_scale 1`nmat_grain_scale_override 0")
$scriptPath="$mod/testscripts/$id.txt"
$expected=[regex]::Matches($source,'(?m)^jpeg (\w+) ')
$end=[regex]::Match($source,'(?m)^echo (\w+_END)\s*$').Groups[1].Value
if (!$expected.Count -or !$end) { throw 'The test needs named screenshots and an end marker.' }
$cfg="$mod/cfg/config.cfg"
$log="$mod/console.log"
$command="-game left4dead2 -localbaseline -insecure -windowed -noborder -w $Width -h $Height -novid -nojoy -nobreakpad -testscript $id.txt -condebug -perfbackground -dx11stats -nomouse $flags +sv_lan 1"
$command | Set-Content "$out/args.txt"
Get-FileHash -LiteralPath "$stage/bin/engine.dll","$stage/bin/shaderapidx11.dll","$stage/bin/shaderapidx9.dll","$stage/bin/materialsystem.dll","$mod/bin/client.dll","$mod/bin/server.dll","$stage/bin/stdshader_dx9.dll" | Export-Csv "$out/hashes.csv"
if (Test-Path $cfg) { Copy-Item $cfg "$out/before.cfg" }
$p=$null
Write-Host "Evidence: $out"
try {
    if (Test-Path $log) { Move-Item $log "$out/previous.log" }
    $source.Replace('jpeg ',"jpeg ${id}_") | Set-Content -LiteralPath $scriptPath -Encoding ascii
    Copy-Item $scriptPath "$out/scenario.txt"
    $p=Start-Process "$stage/left4dead2.exe" -WindowStyle Hidden -WorkingDirectory $stage -ArgumentList $command -PassThru -RedirectStandardOutput "$out/game.log" -RedirectStandardError "$out/game.err"
    if (!$p.WaitForExit(210000)) { throw 'Isolated visual test timed out.' }
    $p.ExitCode | Set-Content "$out/exit.txt"
    if ($p.ExitCode -ne 0) { throw "Client exit $($p.ExitCode)" }
    if (!(Select-String -LiteralPath $log -SimpleMatch $end -Quiet)) { throw "Missing $end" }
    if ($Scene -eq 'street_lighting') {
        $backend=if ($Dx9) { 'shaderapidx9.dll' } else { 'shaderapidx11.dll' }
        if (!(Select-String -LiteralPath "$out/game.log" -SimpleMatch "ShaderAPI: connected $backend" -Quiet)) { throw 'Unexpected backend' }
        $poses=@(Select-String -LiteralPath $log -Pattern '^setpos .*;setang ')
        if ($poses.Count -ne $expected.Count -or (Select-String -LiteralPath $log -Pattern 'AN ERROR HAS OCCURR?ED|column = \(\d+\) : error |^Unknown command: ' -Quiet)) {
            throw 'Incomplete street camera or script evidence'
        }
        $expectedPoses=@('260 3050 582','2300 4890 512','2300 4890 512','2010 3705 617','815 3210 639')
        foreach ($i in 0..($poses.Count-1)) {
            $xyz=[double[]](($poses[$i].Line -split ' ')[1..3] -replace ';setang','')
            if (($xyz -join ' ') -ne $expectedPoses[$i]) { throw "Unexpected street camera at capture $i" }
        }
    }
    foreach ($match in $expected) {
        $name=$match.Groups[1].Value
        if (!(Test-Path -LiteralPath "$mod/screenshots/${id}_$name.jpg")) { throw "Missing $name" }
    }
} finally {
    if ($p -and !$p.HasExited) { $p.Kill(); $p.WaitForExit() }
    if (Test-Path "$out/before.cfg") { Copy-Item "$out/before.cfg" $cfg -Force }
    if (Test-Path $scriptPath) { Remove-Item -LiteralPath $scriptPath }
    if (Test-Path $log) { Move-Item $log "$out/console.log" }
    if (Test-Path "$out/previous.log") { Move-Item "$out/previous.log" $log }
    foreach ($shot in Get-ChildItem "$mod/screenshots/${id}_*.jpg") {
        Move-Item -LiteralPath $shot.FullName -Destination "$out/$($shot.Name.Substring($id.Length+1))"
    }
}
