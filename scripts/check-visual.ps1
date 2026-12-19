#requires -Version 7.0
param([ValidateSet('street_lighting','installed_world','flashlight_occlusion','specials_review','weapon_pose','weapon_menu')][string]$Scene='street_lighting', [switch]$Dx9,
      [string]$SmgAddon, [switch]$Mp5, [string]$UziSoundAddon,
      [switch]$ConflictFixture, [switch]$PrecacheTrace, [switch]$NoSoundPrecache,
      [ValidateSet(1280,2560)][int]$Width=1280, [ValidateSet(720,1440)][int]$Height=720)
$ErrorActionPreference='Stop'
if (Get-Process left4dead2 -ErrorAction SilentlyContinue) { throw 'A game client is already running.' }
if ($SmgAddon -and $Scene -ne 'weapon_pose') { throw 'SmgAddon requires the weapon_pose scene.' }
if ($Mp5 -and !$SmgAddon) { throw 'Mp5 requires an MP5 animation pack supplied via SmgAddon.' }
if ($UziSoundAddon -and (!$SmgAddon -or $Mp5)) { throw 'UziSoundAddon requires the Uzi model pack.' }
if ($NoSoundPrecache -and !$PrecacheTrace) { throw 'Use -PrecacheTrace with -NoSoundPrecache.' }
if (($ConflictFixture -or $PrecacheTrace) -and $Scene -ne 'installed_world') { throw 'Use -Scene installed_world for resource diagnostics.' }
$root=Split-Path $PSScriptRoot
$stage=(Resolve-Path "$root/build/profiles/dev/windows/x64/release/game").Path
$mod="$stage/left4dead2"
$id='vis_'+[guid]::NewGuid().ToString('N').Substring(0,10)
$out=(New-Item -ItemType Directory "$root/build/perf/$Scene-$id").FullName
$flags=if ($Dx9) { '-shaderapi shaderapidx9.dll' } else { '-shaderapi shaderapidx11.dll' }
$source=Get-Content -LiteralPath "$root/tests/runtime/$Scene.txt" -Raw
if ($Mp5) {
    $source=$source.Replace('give smg','give smg_mp5').Replace('Test_Wait 2.1','Test_Wait 0.8')
    $source=$source.Replace('// WEAPON_POSE_RELOAD',@'
Test_Wait 0.4
+reload
Test_Wait 0.2
-reload
Test_Wait 0.45
cl_weapon_pose_status
jpeg pose_reload 93
Test_Wait 3.5
cl_weapon_pose_status
'@)
} elseif ($Scene -eq 'weapon_pose') {
    $source=$source.Replace('// WEAPON_POSE_RELOAD','Test_Wait 1.0')
    if ($SmgAddon) {
        $source=$source.Replace('// WEAPON_POSE_UZI',@'
Test_Wait 6.34
cl_weapon_pose_status
jpeg pose_t2 95
-cl_weapon_inspect
Test_Wait 3.9
+cl_weapon_inspect
Test_Wait 4.09
cl_weapon_pose_status
jpeg pose_t1 95
-cl_weapon_inspect
Test_Wait 7.1
+cl_weapon_inspect
Test_Wait 1.0
cl_weapon_pose_status
jpeg pose_humming 95
Test_Wait 0.25
-cl_weapon_inspect
+cl_weapon_ads
Test_Wait 0.45
cl_weapon_pose_status
jpeg pose_from_inspect 95
Test_Wait 0.25
-cl_weapon_ads
Test_Wait 1.0
cl_righthand 0
+cl_weapon_inspect
Test_Wait 2.8
cl_weapon_pose_status
jpeg pose_left 95
Test_Wait 0.25
cl_righthand 1
'@)
    }
}
if ($Scene -eq 'street_lighting') {
    $source=$source.Replace('director_stop',"director_stop`nmat_force_tonemap_scale 1`nmat_grain_scale_override 0")
}
if ($PrecacheTrace) { $flags+=' -precachetrace' }
if ($NoSoundPrecache) { $flags+=' -nosound -preload' }
$scriptPath="$mod/testscripts/$id.txt"
$expected=[regex]::Matches($source,'(?m)^jpeg (\w+) ')
$end=[regex]::Match($source,'(?m)^echo (\w+_END)\s*$').Groups[1].Value
if (!$expected.Count -or !$end) { throw 'The test needs named screenshots and an end marker.' }
$cfg="$mod/cfg/config_x64.cfg"
$log="$mod/console.log"
$command="-game left4dead2 -localbaseline -windowed -noborder -w $Width -h $Height -novid -nojoy -nobreakpad -testscript $id.txt -condebug -perfbackground -dx11stats -nomouse $flags +sv_lan 1"
if ($SmgAddon) {
    $fixture="$out/source"
    $null=New-Item -ItemType Directory "$fixture/addons"
    Copy-Item -LiteralPath $SmgAddon -Destination "$fixture/addons/weapon_pose.vpk"
    '"AddonList" { "weapon_pose.vpk" "1" }' | Set-Content "$fixture/addonlist.txt" -Encoding ascii
    if ($UziSoundAddon) {
        Copy-Item -LiteralPath $UziSoundAddon -Destination "$fixture/addons/uzi_sound.vpk"
        '"AddonList" { "weapon_pose.vpk" "1" "uzi_sound.vpk" "1" }' | Set-Content "$fixture/addonlist.txt" -Encoding ascii
    }
    $command=$command.Replace('-localbaseline',"-readonlyaddons `"$fixture`"")
}
if ($ConflictFixture) {
    . "$PSScriptRoot/addon-fixtures.ps1"
    $fixture="$out/source"
    $null=New-LegacyAddonFixtures $out $fixture $id
    $bytes=[IO.File]::ReadAllBytes("$fixture/addons/workshop/123.vpk")
    [IO.File]::WriteAllBytes("$fixture/addons/broken.vpk", $bytes[0..($bytes.Length-2)])
    '"AddonList" { "workshop\123.vpk" "1" "disabled.vpk" "0" "missing.vpk" "1" "broken.vpk" "1" "manual.vpk" "1" }' | Set-Content "$fixture/addonlist.txt" -Encoding ascii
    $command=$command.Replace('-localbaseline',"-readonlyaddons `"$fixture`"")+' -tracevpk materials\concrete\concrete_floor_02.vtf'
    Get-ChildItem $fixture -File -Recurse | Get-FileHash | Export-Csv "$out/source-before.csv"
}
$command | Set-Content "$out/args.txt"
Get-FileHash -LiteralPath "$stage/bin/engine.dll","$stage/bin/shaderapidx11.dll","$stage/bin/shaderapidx9.dll","$stage/bin/materialsystem.dll","$mod/bin/client.dll","$mod/bin/server.dll","$stage/bin/stdshader_dx9.dll","$stage/bin/shaders/dx11_sm5.bin" | Export-Csv "$out/hashes.csv"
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
    $backend=if ($Dx9) { 'shaderapidx9.dll' } else { 'shaderapidx11.dll' }
    if (!(Select-String -LiteralPath "$out/game.log" -SimpleMatch "ShaderAPI: connected $backend" -Quiet)) { throw 'Unexpected backend' }
    if ($Scene -eq 'weapon_menu') {
        $effects=@(Select-String -LiteralPath $log -Pattern '^\[preview-effect\] (\d+)' |
            ForEach-Object { $_.Matches[0].Groups[1].Value })
        if (($effects -join ',') -ne '0,1,2,3,3,4,0') { throw "Unexpected preview selection: $effects" }
        # Full preset, each independent reset, and a live streak toggle.
        $actual=@(Select-String -LiteralPath $log -Pattern '^\[feedback-ui\]' |
            ForEach-Object { [regex]::Matches($_.Line,'-?\d+').Value -join ' ' })
        $expectedUi=@(
            '250 75 3 -1 -1 -1 -1'
            '250 66 4 -1 -1 -1 -1'
            '340 75 4 -1 -1 -1 1'
            '340 63 4 1 1 1 -1'
            '340 63 4 0 0 1 -1'
            '340 63 3 1 1 1 -1'
        )
        if (($actual -join ',') -ne ($expectedUi -join ',')) { throw "Unexpected feedback UI states: $actual" }
        $cues=@(Select-String -LiteralPath $log -Pattern '^\[combat\] (hit|kill) sample=.+ volume=0\.660 voices=1 ' |
            ForEach-Object { $_.Matches[0].Groups[1].Value })
        if (($cues -join ',') -ne 'hit,kill,kill,kill,kill,kill') { throw "Unexpected preview cues: $cues" }
    }
    if ($Scene -eq 'weapon_pose') {
        $states=@(Select-String -LiteralPath $log -Pattern '^WeaponPose stage=(\d+)' |
            ForEach-Object { $_.Matches[0].Groups[1].Value })
        $expectedStages=if ($Mp5) { '^10033067960$' } elseif ($SmgAddon) { '^10033333630670$' } else { '^100100000$' }
        if ($SmgAddon -and !$Mp5) {
            foreach ($clip in '20 cycle=0\.7[23]', '44 cycle=0\.3[78]', '46 cycle=0\.1[56]') {
                if (!(Select-String -LiteralPath $log -Pattern "^WeaponPose stage=3 .* layer=$clip" -Quiet)) {
                    throw "Missed Uzi inspection sample $clip"
                }
            }
            if ($UziSoundAddon -and !(Select-String -LiteralPath $log -Pattern '^WeaponPose stage=3 .* layer=44 .* cues=3$' -Quiet)) {
                throw 'Missing T2 or T1 mechanical sounds.'
            }
        }
        if (($states -join '') -notmatch $expectedStages) { throw "Unexpected weapon pose stages: $states" }
        if ($SmgAddon -and !(Select-String -LiteralPath $log -Pattern '^WeaponPose stage=7 .* shots=[1-9]' -Quiet)) {
            throw 'Missing predicted shot in ADS.'
        }
        if ($Mp5 -and !(Select-String -LiteralPath $log -Pattern '^WeaponPose stage=3 .* cues=[1-9]' -Quiet)) {
            throw 'Missing MP5 inspection sound cue.'
        }
    }
    if ($Scene -eq 'specials_review') {
        $types=Select-String -LiteralPath $log -Pattern '^SPECIAL_LIVE ([1-6])\s*$' |
            ForEach-Object { $_.Matches[0].Groups[1].Value } | Sort-Object -Unique
        if (($types -join '') -ne '123456') { throw "Incomplete special infected lineup: $types" }
    }
    if ($Scene -eq 'flashlight_occlusion' -and
        !(Select-String -LiteralPath $log -SimpleMatch 'SCREEN_READY models/props/cs_office/vending_machine.mdl' -Quiet)) {
        throw 'Missing shadow occluder'
    }
    if ($Scene -eq 'street_lighting') {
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
    if ($Scene -eq 'flashlight_occlusion') {
        $poses=@(Select-String -LiteralPath $log -Pattern '^setpos .*;setang ' | ForEach-Object Line)
        if ($poses.Count -ne $expected.Count -or ($poses | Sort-Object -Unique).Count -ne 1 -or
            !(Select-String -LiteralPath $log -SimpleMatch 'SCREEN_READY models/props/cs_office/vending_machine.mdl' -Quiet) -or
            (Select-String -LiteralPath $log -Pattern 'AN ERROR HAS OCCURR?ED|^Unknown command: r_flashlight' -Quiet)) {
            throw 'Incomplete flashlight occlusion evidence'
        }
    }
    if ($ConflictFixture) {
        Get-ChildItem $fixture -File -Recurse | Get-FileHash | Export-Csv "$out/source-after.csv"
        if (Compare-Object (Get-Content "$out/source-before.csv") (Get-Content "$out/source-after.csv")) { throw 'Fixture changed' }
        $checks=@(
            'Addons: read-only list .*accepted=2 skipped=2'
            'Addons: skipped VPK reason=missing path=".*[/\\]missing\.vpk"'
            'Addons: skipped VPK reason=invalid_tree_or_payload path=".*[/\\]broken\.vpk"'
            'VPK_SOURCE file=materials[/\\]concrete[/\\]concrete_floor_02\.vtf winner=".*[/\\]workshop[/\\]123\.vpk"'
            'VPK_SOURCE file=materials[/\\]concrete[/\\]concrete_floor_02\.vtf shadowed=".*[/\\]manual\.vpk"'
        )
        foreach ($check in $checks) {
            if (!(Select-String -LiteralPath "$out/game.log",$log -Pattern $check -Quiet)) { throw "Missing read-only evidence: $check" }
        }
    }
    if ($PrecacheTrace) {
        if ($NoSoundPrecache) {
            $failures=@(Select-String -LiteralPath $log -Pattern 'PrecacheTrace side=client .*table=soundprecache .*first_error=load_null ')
            if ($failures.Count -ne 1 -or $failures[0].Line -notmatch 'lookup_source=(vpk|loose|bsp|pack) lookup_path="(sound/[^"]+)" lookup_status=opened lookup_resolved="[^"]+/\2"') {
                throw 'Expected one client sound load failure with an independently opened source.'
            }
        }
        foreach ($side in 'server','client') {
            if (!(Select-String -LiteralPath $log -Pattern "PrecacheTrace side=$side map=c1m2_streets peak_models=[1-9]\d*/\d+ peak_sounds=[1-9]\d*/\d+" -Quiet)) { throw "Missing $side peaks" }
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
