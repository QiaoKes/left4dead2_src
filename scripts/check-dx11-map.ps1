#requires -Version 7.0
[CmdletBinding()]
param([switch]$Trace, [switch]$Dx9, [ValidateRange(60,600)][int]$Timeout=180)

$ErrorActionPreference='Stop'
$root=Split-Path $PSScriptRoot
$stage=(Resolve-Path "$root/build/profiles/dev/windows/x64/release/game").Path
$mod="$stage/left4dead2"
if (Get-Process left4dead2 -ErrorAction SilentlyContinue) { throw 'A game client is already running.' }
foreach ($file in 'maps/c1m1_hotel.bsp','maps/c1m2_streets.bsp','scripts/vscripts/compatibility.nut') {
    if (!(Test-Path -LiteralPath "$mod/$file" -PathType Leaf)) { throw "Missing isolated resource $file" }
}
if ((Get-FileHash "$mod/scripts/vscripts/compatibility.nut").Hash -ne
    (Get-FileHash "$root/tests/runtime/compatibility.nut").Hash) { throw 'Update the isolated compatibility.nut first.' }

$id='map_'+[guid]::NewGuid().ToString('N').Substring(0,12)
$api=if ($Dx9) {'shaderapidx9'} else {'shaderapidx11'}
$out=(New-Item -ItemType Directory -Path "$root/build/test-results/$id-$api").FullName
Write-Output "Evidence $out"
$scriptPath="$mod/testscripts/$id.txt"
$log="$mod/console.log"
$source=Get-Content "$root/tests/runtime/dx11map.txt" -Raw
$expected=[regex]::Matches($source,'(?m)^jpeg (\w+) ')
$command="-game left4dead2 -localbaseline -windowed -w 960 -h 540 -novid -nojoy -nobreakpad -testscript $id.txt -condebug -conclearlog -nomouse +sv_lan 1"
if ($Dx9) { $command+=' -shaderapi shaderapidx9.dll' }
elseif ($Trace) { $command+=' -dx11tracepasses' }
$command | Set-Content "$out/args.txt"
Get-FileHash -LiteralPath "$stage/left4dead2.exe","$stage/bin/engine.dll","$stage/bin/$api.dll","$stage/bin/materialsystem.dll","$mod/bin/client.dll","$mod/bin/server.dll","$stage/bin/stdshader_dx9.dll" | Export-Csv "$out/hashes.csv"
$files='cfg/config_x64.cfg','cfg/video_x64.txt','console.log'
foreach ($file in $files) {
    if (Test-Path -LiteralPath "$mod/$file") { Copy-Item -LiteralPath "$mod/$file" -Destination "$out/before-$(Split-Path $file -Leaf)" }
}
try {
    $source.Replace('jpeg ',"jpeg $($id)_") | Set-Content -LiteralPath $scriptPath -Encoding ascii
    Copy-Item -LiteralPath $scriptPath -Destination "$out/scenario.txt"
    # -conclearlog alone can leave an older session in the file.
    [IO.File]::WriteAllText($log,'')
    $process=Start-Process -FilePath "$stage/left4dead2.exe" -WorkingDirectory $stage -WindowStyle Hidden -ArgumentList $command -PassThru -RedirectStandardOutput "$out/game.log" -RedirectStandardError "$out/game.err"
    if (!$process.WaitForExit($Timeout*1000)) {
        $process.Kill()
        $process.WaitForExit()
        throw "Game timed out after $Timeout seconds"
    }
    $process.ExitCode | Set-Content "$out/exit.txt"
    if ($process.ExitCode -ne 0) { throw "Game exited with $($process.ExitCode)" }
} finally {
    try {
        if (Test-Path -LiteralPath $log) { Copy-Item -LiteralPath $log -Destination "$out/console.log" }
        foreach ($shot in $expected) {
            $name=$shot.Groups[1].Value+'.jpg'
            $path="$mod/screenshots/$($id)_$name"
            if (Test-Path -LiteralPath $path) { Move-Item -LiteralPath $path -Destination "$out/$name" }
        }
    } finally {
        foreach ($file in $files) {
            $saved="$out/before-$(Split-Path $file -Leaf)"
            if (Test-Path -LiteralPath $saved) { Copy-Item -LiteralPath $saved -Destination "$mod/$file" -Force }
        }
        Remove-Item -LiteralPath $scriptPath -ErrorAction SilentlyContinue
    }
}
$startup=Get-Content "$out/game.log" -Raw
$session=Get-Content "$out/console.log" -Raw
if ($startup -notmatch "ShaderAPI: connected $api\.dll") { throw "Expected $api" }
if ($session -match 'AN ERROR HAS OCCURR?ED|column = \(\d+\) : error ') { throw 'VScript failed' }
if ($session -notmatch '(?s)COMPAT_PASS c1m1_hotel.*Host_Changelevel.*COMPAT_PASS c1m2_streets') { throw 'Missing map or changelevel evidence' }
$poses=[regex]::Matches($session,'(?m)^setpos ([-.\d]+) ([-.\d]+) ([-.\d]+);setang')
if ($poses.Count -ne 3) { throw 'Missing player positions' }
$distance=0
foreach ($i in 1..3) { $distance+=[math]::Pow(([double]$poses[0].Groups[$i].Value-[double]$poses[1].Groups[$i].Value),2) }
if ($distance -lt 1) { throw 'Player did not move' }
foreach ($shot in $expected) {
    $name=$shot.Groups[1].Value+'.jpg'
    if ((Get-Item -LiteralPath "$out/$name").Length -lt 1) { throw "Missing image $name" }
}
if (!$Dx9) {
    $stats=[regex]::Matches($startup,'DX11: device stopped, frames \d+, submitted [1-9]\d*, failed (\d+), distinct failures \d+, rejected batches (\d+)\.')
    if (!$stats.Count -or $startup -notmatch 'DX11: first Present succeeded') { throw 'Missing DX11 presentation or shutdown evidence' }
    foreach ($entry in $stats) {
        Write-Output $entry.Value
        if ($entry.Groups[1].Value -ne '0' -or $entry.Groups[2].Value -ne '0') { throw 'DX11 draw failures' }
    }
}
Write-Output "$api menu, hotel, movement, streets and exit checks passed. Review the three screenshots in $out."
