#requires -Version 7.0
[CmdletBinding()]
param([ValidateSet('stock','full','flat','constant','plain','tail','soft')][string]$Variant='full', [switch]$Turn, [switch]$Motion,
      [switch]$Walk,
      [ValidatePattern('^[a-z0-9][a-z0-9-]{0,48}$')][string]$SoftRun='soft-v1',
      [ValidatePattern('^[a-z0-9][a-z0-9-]{0,39}$')][string]$Run)
$ErrorActionPreference='Stop'
if ($Walk) { $Motion=$true }
if ($Motion -and ($Turn -or $Variant -notin 'stock','soft' -or $SoftRun -ne 'soft-v1' -or !$Run)) {
    throw 'Motion requires an isolated -Run and -Variant stock or soft (soft-v1 only).'
}
$root=Split-Path $PSScriptRoot
if ($Run) {
    . "$PSScriptRoot/runtime-files.ps1"
    $fixture=[IO.Path]::GetFullPath("$root/build/perf/install-$Run")
    $stage=Get-RuntimeFixtureRoot $fixture
    $files=(Get-Content -Raw "$fixture/install.json" | ConvertFrom-Json).files
    $sentinels=Get-Content -Raw "$fixture/sentinels.json" | ConvertFrom-Json
    $zip=(Get-FileHash -LiteralPath "$fixture/runtime.zip").Hash
    if ($zip -ne (Get-Content -Raw "$fixture/runtime.zip.sha256").Trim()) { throw 'Changed runtime ZIP' }
    Assert-RuntimeFiles $stage $files $sentinels
    $bin='bin64'
} else {
    $stage=(Resolve-Path "$root/build/windows/x64/release/game").Path
    $bin='bin'
}
$mod="$stage/left4dead2"
if (Get-Process left4dead2 -ErrorAction SilentlyContinue) { throw 'A game client is already running.' }
$Scene=if ($Motion) { 'courtyard_motion' } elseif ($Turn) { 'courtyard_turn' } else { 'courtyard_reverse' }
$flags='-dx11tracetexture concrete/concrete_floor_02'
$pack=@{full='bc4-half';flat='flat-half';constant='constant-half';plain='2k-plain';tail='1k-plain';soft='soft'}[$Variant]
if ($pack) {
    if (!$Turn -and !$Motion -and $Variant -in 'plain','tail','soft') { throw 'Band controls require -Turn' }
    $series=if ($Variant -eq 'soft') { $SoftRun } else { 'channels-v1' }
    $path=(Resolve-Path "$root/build/perf/courtyard-packs/$series/$pack").Path
    if (!(Test-Path -LiteralPath "$path/local/materials.kv" -PathType Leaf)) { throw 'Missing local manifest' }
    $flags+=' -pbrpackroot "'+$path+'" -tracevpk materials\concrete\concrete_floor_02.vtf'
}
$id='vis_'+[guid]::NewGuid().ToString('N').Substring(0,10)
$out=(New-Item -ItemType Directory "$root/build/perf/$Scene-$id").FullName
if ($Run) {
    $zip | Set-Content "$out/runtime.zip.sha256"
    if (!$pack) {
        $empty=(New-Item -ItemType Directory "$out/empty-packs").FullName
        $flags+=' -pbrpackroot "'+$empty+'"'
    }
}
$source=Get-Content -LiteralPath "$root/tests/runtime/$Scene.txt" -Raw
$Variant | Set-Content "$out/variant.txt"
if ($pack) { Get-ChildItem "$path/local" -File -Recurse | Get-FileHash | Export-Csv "$out/pack.csv" }
if ($Turn) {
    # Ignore physical mouse deltas while the unattended camera is fixed.
    $flags+=' -nomouse'
    # Same angle sequence in both directions. Wait for several rendered frames
    # per step and retain the actual pose instead of assuming input timing.
    $turns=''
    $i=0
    foreach ($step in (1..8 + 7..-8 + -7..0)) {
        $frame=$i.ToString('D2')
        $turns+="setang_exact 37 $(115+5*$step) 0`nTest_Wait 0.12`ngetpos`njpeg turn_$frame 100`nTest_RunFrame`n"
        ++$i
    }
    $source=$source.Replace('// TURN_SEQUENCE', $turns)
} else {
    if ($Motion) { $flags+=' -nomouse -dx11poststats -dx11smaa 2' }
    if ($Walk) {
        # Return to ground collision before the origin capture and sample
        # server velocity independently of the client's getpos interpolation.
        $source=$source.Replace('2260 4760 438','2260 4760 452').Replace('sv_noclipspeed 0.2','noclip')
        $source=$source.Replace('+moveright',"+speed`n+moveright")
    }
    $last=if ($Walk) { 47 } else { 31 }
    foreach ($i in 0..$last) {
        $frame=$i.ToString('D2')
        if ($Walk) { $source+='script printl("WALK_VEL "+GetListenServerHost().GetVelocity())'+"`n" }
        $source+="Test_RunFrame`nTest_RunFrame`ngetpos`njpeg sweep_$frame 100`nTest_RunFrame`n"
    }
    $marker=$Scene.ToUpperInvariant()
    if ($Walk) { $source+="-speed`n" }
    $source+="-moveright`necho ${marker}_END`ndisconnect`nTest_Wait 1`nquit`n"
}
$scriptPath="$mod/testscripts/$id.txt"
$expected=[regex]::Matches($source,'(?m)^jpeg (\w+) ')
$end=[regex]::Match($source,'(?m)^echo (\w+_END)\s*$').Groups[1].Value
if (!$expected.Count -or !$end) { throw 'The test needs named screenshots and an end marker.' }
$cfg="$mod/cfg/config.cfg"
$log="$mod/console.log"
$command="-game left4dead2 -localbaseline -insecure -windowed -noborder -w 1280 -h 720 -novid -nojoy -nobreakpad -testscript $id.txt -condebug -perfbackground -dx11stats -dx11quality 3 $flags +sv_lan 1"
$command | Set-Content "$out/args.txt"
Get-FileHash -LiteralPath "$stage/$bin/engine.dll","$stage/$bin/shaderapidx11.dll","$stage/$bin/materialsystem.dll","$mod/$bin/client.dll","$mod/$bin/server.dll","$stage/$bin/stdshader_dx9.dll" | Export-Csv "$out/hashes.csv"
if (Test-Path $cfg) { Copy-Item $cfg "$out/before.cfg" }
$p=$null
Write-Host "Evidence: $out"
try {
    if (Test-Path $log) { Move-Item $log "$out/previous.log" }
    $source.Replace('jpeg ',"jpeg ${id}_") | Set-Content -LiteralPath $scriptPath -Encoding ascii
    Copy-Item $scriptPath "$out/scenario.txt"
    $p=Start-Process "$stage/left4dead2.exe" -WindowStyle Hidden -WorkingDirectory $stage -ArgumentList $command -PassThru -RedirectStandardOutput "$out/game.log" -RedirectStandardError "$out/game.err"
    $null=$p.Handle
    if (!$p.WaitForExit(210000)) { throw 'Isolated visual test timed out.' }
    $p.ExitCode | Set-Content "$out/exit.txt"
    if ($p.ExitCode -ne 0) { throw "Client exit $($p.ExitCode)" }
    if (!(Select-String -LiteralPath $log -SimpleMatch $end -Quiet)) { throw "Missing $end" }
    if (!(Select-String -LiteralPath "$out/game.log" -SimpleMatch 'ShaderAPI: connected shaderapidx11.dll' -Quiet)) { throw 'Unexpected backend' }
    if (@(Select-String -LiteralPath $log -Pattern '^setpos .*;setang ').Count -ne $expected.Count) { throw 'Incomplete camera sequence' }
    if (Select-String -LiteralPath $log -Pattern 'AN ERROR HAS OCCURR?ED|column = \(\d+\) : error |^Unknown command: |DX11: cannot upload texture' -Quiet) { throw 'Scenario or upload failure' }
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
    if ($Run) { Assert-RuntimeFiles $stage $files $sentinels }
}
