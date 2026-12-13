#requires -Version 7.0
# Replay the existing common infected pose, burn and particle sequence.
[CmdletBinding()]
param([ValidateSet('ultra','off','dx9')][string]$Mode='ultra')
$ErrorActionPreference='Stop'
$root=Split-Path $PSScriptRoot
$stage=(Resolve-Path "$root/build/windows/x64/release/game").Path
$mod="$stage/left4dead2"
if (Get-Process left4dead2 -ErrorAction SilentlyContinue) { throw 'Client is already running' }
$nut="$mod/scripts/vscripts/animation.nut"
if ((Get-FileHash $nut).Hash -ne (Get-FileHash "$root/tests/runtime/animation.nut").Hash) { throw 'Stage animation.nut first' }
$id='infected_'+[guid]::NewGuid().ToString('N').Substring(0,10)
$out="$root/build/perf/$id"
New-Item -ItemType Directory -Path $out | Out-Null
$source=Get-Content "$root/tests/runtime/animation.txt" -Raw
$scriptPath="$mod/testscripts/$id.txt"
$log="$mod/console.log"
$cfg="$mod/cfg/config.cfg"
$quality=if ($Mode -eq 'ultra') { 3 } else { 0 }
$backend=if ($Mode -eq 'dx9') { 'shaderapidx9.dll' } else { 'shaderapidx11.dll' }
$command="-game left4dead2 -localbaseline -insecure -windowed -noborder -w 1280 -h 720 -nomouse -novid -nojoy -nobreakpad -testscript $id.txt -condebug -perfbackground -dx11stats -dx11quality $quality +sv_lan 1"
if ($Mode -eq 'dx9') { $command+=" -shaderapi $backend" }
$command | Set-Content "$out/args.txt"
Get-FileHash -LiteralPath "$stage/bin/engine.dll","$stage/bin/shaderapidx11.dll","$stage/bin/shaderapidx9.dll","$stage/bin/materialsystem.dll","$mod/bin/client.dll","$mod/bin/server.dll","$stage/bin/stdshader_dx9.dll",$nut | Export-Csv "$out/hashes.csv"
if (Test-Path $cfg) { Copy-Item $cfg "$out/before.cfg" }
Write-Host "Evidence $out"
$p=$null
try {
    if (Test-Path $log) { Move-Item $log "$out/previous.log" }
    $source.Replace('jpeg ',"jpeg ${id}_") | Set-Content -LiteralPath $scriptPath -Encoding ascii
    Copy-Item $scriptPath "$out/scenario.txt"
    $p=Start-Process "$stage/left4dead2.exe" -WindowStyle Hidden -WorkingDirectory $stage -ArgumentList $command -PassThru -RedirectStandardOutput "$out/game.log" -RedirectStandardError "$out/game.err"
    if (!$p.WaitForExit(85000)) { throw 'Infected capture timed out' }
    $p.ExitCode | Set-Content "$out/exit.txt"
    if ($p.ExitCode -or !(Select-String -LiteralPath "$out/game.log" -SimpleMatch "ShaderAPI: connected $backend" -Quiet)) { throw 'Exit or backend mismatch' }
    $lines=Get-Content $log
    if (!($lines -match '^ANIMATION_CAPTURE_END') -or ($lines -match 'ANIMATION_SUBJECT_MISSING|AN ERROR HAS OCCURRED|^Unknown command: |DX11: cannot upload texture')) { throw 'Incomplete animation' }
    foreach ($match in [regex]::Matches($source,'(?m)^jpeg (\w+) ')) {
        if (!(Test-Path "$mod/screenshots/${id}_$($match.Groups[1].Value).jpg")) { throw "Missing $match" }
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
