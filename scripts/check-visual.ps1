#requires -Version 7.0
# Run one isolated visual check. Screenshots are never performance samples.
[CmdletBinding()]
param(
    [ValidateSet('studio_decal','mall_glass','smoke_fire','smoke_occlusion','smoke_roof','smaa_edges','smaa_motion','pbr_temporal','pbr_lifecycle','pbr_swamp','street_lighting','survivor_motion','remix_batch','courtyard_light','dds_lifecycle','remix_floor','pbr_outdoor','pbr_world','lighting_sources','lighting_play')]
    [string]$Scene='smoke_fire',
    [ValidateRange(0,3)][int]$Quality=3,
    [ValidateSet('stock','coverage','gray','legacy-props','world','world-gray','world-vtf',
                 'world-1k-base','world-1k-pbr','world-2k-base','world-2k-pbr','world-4k-base','world-4k-pbr')]
    [string]$Pack='stock',
    [ValidateSet('preset','gi','ao','ssr','off')][string]$Effect='preset',
    [switch]$StockLighting,
    [ValidateRange(0,14)][int]$SceneView=0,
    [ValidateSet('gtao','ssgi','ssr','pbr','shadowfilter')][string]$Omit,
    [switch]$HighInputs,
    [switch]$NoGrain,
    [switch]$Swamp,
    [switch]$ReadOnlyFixture,
    [switch]$ConflictFixture,
    [switch]$PrecacheTrace,
    [switch]$ParticleTrace,
    [switch]$SmokeOblique,
    [switch]$StudioSurvivor,
    [switch]$StudioMotion,
    [switch]$SmokeSweep,
    [switch]$SmokeFast,
    [switch]$SmokeSun,
    [ValidateSet('off','probe','full','confidence')][string]$ShelfReflection,
    [switch]$SmokeLegacy,
    [ValidateSet('12','24')][string]$SmokeFade,
    [switch]$NoSoundPrecache,
    [string]$ReferenceRoot,
    [string]$PbrPackRoot,
    [string]$SurvivorPackRoot,
    [ValidateSet('orm','roughness','flat','constant','fallback','native','original','props')][string]$DdsExpected,
    [ValidateSet('base','detail','full')][string]$Surface,
    [switch]$CourtyardMotion,
    [switch]$CourtyardOblique,
    [switch]$ExpectPackRetry,
    [switch]$PackReload,
    [ValidatePattern("^[a-zA-Z0-9_/-]+$")][string]$FloorTexture="concrete/concrete_floor_02",
    [switch]$Dx9,
    [switch]$Parity,
    [ValidateSet(0,1,2)][int]$Smaa=0,
    [ValidateSet(1280,2560)][int]$Width=1280,
    [ValidateSet(720,1440)][int]$Height=720
)
$ErrorActionPreference='Stop'
if ($Parity) {
    $allowed='Scene','Parity','Dx9','Width','Height'
    if ($Scene -ne 'street_lighting' -or ($PSBoundParameters.Keys | Where-Object { $_ -notin $allowed })) {
        throw 'Use -Scene street_lighting -Parity with optional -Dx9, -Width and -Height.'
    }
    $Quality=0
}
if ($ConflictFixture) { $ReadOnlyFixture=$true }
if ($StockLighting) {
    # Only accept options which cannot add a fixture or replace the lighting overrides.
    $allowed='Scene','Quality','StockLighting','SceneView','Omit','Width','Height','HighInputs','Swamp','NoGrain'
    if (($PSBoundParameters.Keys | Where-Object { $_ -notin $allowed }) -or
        $Scene -notin 'pbr_temporal','pbr_swamp','street_lighting','pbr_outdoor','pbr_world','lighting_sources','lighting_play' -or
        ($Swamp -and $Scene -notin 'lighting_sources','lighting_play') -or
        ($NoGrain -and $Scene -ne 'lighting_sources') -or
        ($Scene -eq 'pbr_swamp' -and ($Width -ne 1280 -or $Height -ne 720)) -or
        ($Omit -and $Quality -ne 3)) { throw 'Invalid stock lighting comparison.' }
} elseif ($SceneView -or $Omit -or $HighInputs -or $Swamp -or $NoGrain -or $Scene -in 'lighting_sources','lighting_play') {
    throw 'Use StockLighting for stock lighting cases.'
}
$root=Split-Path $PSScriptRoot
$stage=(Resolve-Path "$root/build/windows/x64/release/game").Path
$mod="$stage/left4dead2"
if ($Surface -and (!$ReferenceRoot -or $Dx9 -or $Effect -ne 'preset' -or ($Surface -eq 'full' -and !$Quality))) {
    throw 'Surface verification requires DX11 reference packs and an enabled preset for full PBR.'
}
if ($CourtyardOblique) { $CourtyardMotion=$true }
if ($CourtyardMotion -and ($Scene -ne 'pbr_world' -or $Pack -ne 'stock' -or $Dx9)) { throw 'Use pbr_world with DX11 and optional ReferenceRoot.' }
if (Get-Process left4dead2 -ErrorAction SilentlyContinue) { throw 'A game client is already running.' }
if ($Dx9 -and ($Quality -ne 0 -or $Effect -ne 'preset')) { throw 'DX9 comparison requires -Quality 0 -Effect preset.' }
$flags=switch ($Effect) {
    'gi'  { '-dx11gtao 0 -dx11ssgi 1 -dx11ssr 0 -dx11scene 12' }
    'ao'  { '-dx11gtao 1 -dx11ssgi 0 -dx11ssr 0 -dx11scene 11' }
    'ssr' { '-dx11pbr 1 -dx11ibl 1 -dx11gtao 0 -dx11ssgi 0 -dx11ssr 1 -dx11scene 13' }
    'off' { '-dx11pbr 0 -dx11gtao 0 -dx11ssgi 0' }
}
if ($Scene -in 'smaa_edges','smaa_motion') {
    if ($Dx9 -or $Quality -ne 3 -or $Pack -ne 'stock' -or $Effect -ne 'preset') { throw 'SMAA requires DX11 quality 3 stock preset.' }
    if ($Scene -eq 'smaa_motion' -and ($Width -ne 1280 -or $Height -ne 720)) { throw 'The SMAA resize sequence starts at 1280x720.' }
    $flags = "-nomouse -dx11smaa $Smaa"
} elseif ($Scene -eq 'survivor_motion') {
    if ($Width -ne 1280 -or $Height -ne 720) { throw 'Clothing motion requires 1280x720.' }
    if (!$PSBoundParameters.ContainsKey('Smaa')) { $Smaa=2 }
    $flags+=" -dx11smaa $Smaa"
} elseif ($PSBoundParameters.ContainsKey('Smaa')) {
    throw 'Use -Scene smaa_edges or smaa_motion or survivor_motion for the SMAA comparison.'
}
if ($Dx9) { $flags='-shaderapi shaderapidx9.dll' }
if ($Parity) {
    $flags+=' -nomouse'
    if (!$Dx9) { $flags+=' -dx11parity' }
}
if ($StudioMotion) { $StudioSurvivor=$true }
if ($StudioSurvivor -and $Scene -ne 'studio_decal') { throw 'Use -Scene studio_decal for model decals.' }
if ($Scene -eq 'studio_decal') {
    if ($Pack -ne 'stock' -or $Effect -ne 'preset' -or $Width -ne 1280 -or $Height -ne 720 -or $Dx9 -or $Quality -ne 3) { throw 'Use stock DX11 Ultra model decals at 1280x720.' }
    $flags+=' -nomouse -tracestudiodecals -tracevpk materials\decals\graffiti_helpfood.vmt'
}
if ($Scene -eq 'mall_glass') {
    if ($Dx9 -or $Quality -ne 3 -or $Pack -ne 'stock' -or $Effect -ne 'preset' -or $Width -ne 1280 -or $Height -ne 720) { throw 'Use the isolated Ultra glass scene at 1280x720.' }
    $flags+=' -nomouse -dx11order -dx11tracetexture glass/hotel_glass001 -tracevpk materials\glass\hotel_glass001.vmt'
}
if ($SmokeSun -and $Scene -ne 'smoke_roof') { throw 'Use -Scene smoke_roof for the sun control.' }
if ($Scene -eq 'smoke_roof') {
    if ($Dx9 -or $Quality -ne 3 -or $Pack -ne 'stock' -or $Effect -ne 'preset' -or $Width -ne 1280 -or $Height -ne 720) { throw 'Use isolated Ultra rooftop smoke at 1280x720.' }
    $ParticleTrace=$true
    $flags+=' -nomouse'
    if (!$SmokeFade) { $flags+=' -tracevpk materials\particle\smoke1\smoke1.vmt' }
}
if ($SmokeSweep) { $SmokeOblique=$true }
if ($SmokeOblique -or $SmokeLegacy -or $SmokeFast) {
    if ($Scene -ne 'smoke_occlusion' -or $Dx9 -or $Quality -ne 3 -or $Width -ne 1280 -or $Height -ne 720) {
        throw 'Use the 1280x720 DX11 quality 3 smoke occlusion fixture.'
    }
    if ($SmokeLegacy -and $SmokeFade -ne '24') { throw 'Use -SmokeFade 24 for the legacy smoke comparison.' }
    $ParticleTrace=$true
    if (!$SmokeFade) { $flags+=' -tracevpk materials\particle\smoke1\smoke1.vmt' }
}
if ($SmokeFade) {
    if ($Scene -notin 'smoke_occlusion','smoke_roof' -or $Dx9 -or $Quality -ne 3) { throw 'Smoke fade requires the DX11 quality 3 occlusion fixture.' }
    $ParticleTrace=$true
    $smokePack="$root/build/perf/fixtures/smoke-fade-$SmokeFade/pak01"
    $hash=if ($SmokeFade -eq '12') { 'fb647577b21862c52bc0dc7c6b282755108a824068c682310f832ce665fce22c' }
          else { '519d58e529f9791ce1299ab74c17167e61cf06724b2c7a497e9c9221d8a26ae3' }
    if ((Get-FileHash -LiteralPath "${smokePack}_dir.vpk").Hash -ne $hash) { throw 'Unexpected smoke fixture' }
    if (!$SmokeLegacy) { $flags+=' -vpk "'+$smokePack+'"' }
    $flags+=' -tracevpk materials\particle\smoke1\smoke1.vmt'
}
if ($ParticleTrace) {
    if ($Dx9 -or $Scene -notin 'smoke_fire','smoke_occlusion','smoke_roof') { throw 'Use a DX11 smoke scene to trace particles.' }
    $flags+=' -dx11traceparticles'
}
if ($Scene -eq 'smoke_occlusion') {
    if ($Pack -ne 'stock' -or $Effect -ne 'preset') { throw 'Use the stock smoke occlusion scene and preset.' }
    $flags+=' -nomouse'
}
if ($SurvivorPackRoot) {
    if ($Scene -notin 'street_lighting','survivor_motion' -or $Pack -ne 'stock' -or $Dx9 -or !$Quality -or $Effect -ne 'preset' -or
        $PbrPackRoot -or $DdsExpected -or $ReadOnlyFixture -or $ReferenceRoot) { throw 'Use the isolated DX11 street preset for survivor PBR.' }
    $SurvivorPackRoot=(Resolve-Path -LiteralPath $SurvivorPackRoot).Path
    $survivorBc5=(Get-FileHash -LiteralPath "$SurvivorPackRoot/local/materials.kv").Hash -ne 'D5178242B2A2070F947432C8E014457114BBDDE4CEA9430C184A1CFD2B3FE073'
    if ($survivorBc5) {
        node "$PSScriptRoot/survivor-normal.cjs" --verify "$SurvivorPackRoot/local"
        if ($LASTEXITCODE) { throw 'Unexpected survivor BC5 pack' }
    }
    $flags+=' -pbrpackroot "'+$SurvivorPackRoot+'" -tracevpk materials\models\survivors\gambler\gambler_body.vtf'
}
if ($DdsExpected -in 'original','props' -and $Scene -ne 'remix_batch') { throw 'Original albedo requires the hotel batch.' }
if ($ShelfReflection) {
    if ($DdsExpected -ne 'props' -or $Quality -ne 3 -or $Width -ne 1280 -or $Height -ne 720 -or
        (Split-Path -Leaf $PbrPackRoot) -ne 'remix-props-m2-xy') { throw 'Use the original m2-xy hotel props at Ultra 1280x720.' }
    $probe=[int]($ShelfReflection -ne 'off')
    $ssr=[int]($ShelfReflection -in 'full','confidence')
    $flags+=" -dx11ibl $probe -dx11ssr $ssr"
    if ($ShelfReflection -eq 'confidence') { $flags+=' -dx11scene 13' }
}
$sample=if ($DdsExpected -eq 'props') { 'models/props_equipment/sleeping_bag1' } elseif ($DdsExpected -eq 'original') { 'buildings/carpet004' } elseif ($Scene -in 'remix_floor','remix_batch') { 'concrete/concrete_floor_10' } else { 'concrete/concrete_floor_02' }
if ($ExpectPackRetry -and (!$PbrPackRoot -or $DdsExpected -notin 'roughness','orm')) { throw 'Retry requires a valid lower-priority DDS fixture.' }
if ($Scene -eq 'remix_floor' -and ($Pack -ne 'stock' -or $DdsExpected -in 'native','orm','flat','constant')) { throw 'Remix floor uses stock or a standalone roughness pack.' }
if ($PbrPackRoot -or $DdsExpected) {
    if (!$PbrPackRoot -or !$DdsExpected -or $Scene -notin 'pbr_world','remix_floor','dds_lifecycle','courtyard_light','remix_batch' -or $Dx9 -or $Surface -or
        $Effect -ne 'preset' -or (!$Quality -and $DdsExpected -ne 'fallback')) {
        throw 'DDS comparison requires a pack root, an expected result and the DX11 courtyard preset.'
    }
    $PbrPackRoot=(Resolve-Path -LiteralPath $PbrPackRoot).Path
    if (!(Test-Path -LiteralPath "$PbrPackRoot/local/materials.kv" -PathType Leaf)) { throw 'Missing local manifest' }
    $flags+=' -pbrpackroot "'+$PbrPackRoot+'"'
    $flags+=' -tracevpk materials\'+$sample.Replace('/','\')+'.vtf'
}
$tier=[regex]::Match($Pack,'^world-([124])k-(base|pbr)$','IgnoreCase')
if ($tier.Success -and ($Dx9 -or ($Quality -eq 0 -and $Pack.EndsWith('pbr')) -or $Effect -ne 'preset')) { throw 'Use DX11 preset and enable PBR for PBR variants.' }
if ($ReferenceRoot) {
    if ($ReadOnlyFixture -or $Scene -ne 'pbr_world' -or $Pack -ne 'stock') { throw 'Reference requires an isolated stock courtyard run.' }
    $ReferenceRoot=(Resolve-Path -LiteralPath $ReferenceRoot).Path
    if (!(Test-Path -LiteralPath "$ReferenceRoot/addonlist.txt")) { throw 'Missing reference addon list' }
} elseif ($FloorTexture -ne 'concrete/concrete_floor_02') { throw 'Custom floor requires ReferenceRoot.' }
if ($Scene -eq 'dds_lifecycle') {
    if (!$PbrPackRoot -or $DdsExpected -notin 'roughness','orm') { throw 'Lifecycle needs an active courtyard DDS pack.' }
    $flags+=" -dx11tracetexture $sample"
}
if ($Scene -eq 'remix_batch') { $flags+=" -dx11tracetexture $sample" }
if ($Scene -eq 'courtyard_light') { $flags+=" -dx11tracetexture $sample" }
if ($Scene -eq 'pbr_world') {
    if (!$Dx9) { $flags+=" -dx11tracetexture $FloorTexture" }
    if (!$CourtyardMotion) { $flags+=" -testfullmip $FloorTexture" }
}
if ($Pack -like 'world*' -and $Scene -ne 'pbr_world') { throw 'World fixtures are specific to c1m2_streets.' }
if ($Pack -ne 'stock') {
    $folder=if ($Pack -eq 'legacy-props') { $Pack } else { "pbr-$Pack" }
    $base="$root/build/perf/fixtures/$folder/pak01"
    if (!(Test-Path -LiteralPath "${base}_dir.vpk")) { throw "Generate the $Pack fixture first." }
    $flags+=" -vpk `"$base`""
}
if ($PrecacheTrace) { $flags+=" -precachetrace" }
if ($NoSoundPrecache) {
    if (!$PrecacheTrace -or $Scene -ne 'pbr_world' -or $Pack -ne 'stock') {
        throw 'NoSoundPrecache requires pbr_world, stock and PrecacheTrace.'
    }
    $flags+=' -nosound -preload'
}
$id='vis_'+[guid]::NewGuid().ToString('N').Substring(0,10)
$out=(New-Item -ItemType Directory "$root/build/perf/$Scene-$id").FullName
if ($StockLighting) {
    $empty=(New-Item -ItemType Directory "$out/empty").FullName
    if ([Text.Encoding]::Default.GetByteCount($empty) -ge 260) { throw 'Pack root too long.' }
    $flags+=' -nomouse -dx11smaa 0 -pbrpackroot "'+$empty+'"'
    if ($SceneView) { $flags+=" -dx11scene $SceneView" }
    if ($Omit -eq 'shadowfilter') { $flags+=' -dx11legacyshadowfilter' }
    elseif ($Omit) { $flags+=" -dx11$Omit 0" }
    if ($HighInputs) { $flags+=' +gpu_level 3 +gpu_mem_level 2 +mat_bumpmap 1 +mat_specular 1 +r_flashlightdepthtexture 1' }
}
$source=Get-Content -LiteralPath "$root/tests/runtime/$Scene.txt" -Raw
if ($Parity) {
    $source=$source.Replace('director_stop',"director_stop`nmat_force_tonemap_scale 1`nmat_grain_scale_override 0")
}
if ($Swamp) {
    $source=$source.Replace('c1m1_hotel','c3m2_swamp').Replace('c1m2_streets','c3m2_swamp').Replace('2300 4890 444','-8192 7104 40').Replace('2300,4770,448','-8192,6984,44').Replace('2300,4840,502','-8192,7054,98')
}
if ($StockLighting) {
    if ($Scene -eq 'lighting_sources') {
        if ($NoGrain) { $source=$source.Replace('mat_force_tonemap_scale 1',"mat_grain_scale_override 0`nmat_force_tonemap_scale 1") }
        $motion=foreach ($i in 0..12) {
            $yaw=-90+[math]::Min($i,12-$i)
            "setang_exact 6 $yaw 0`nTest_Wait 0.18`njpeg light_turn_$($i.ToString('D2')) 100`nTest_RunFrame"
        }
        $source=$source.Replace('// MOTION',"Test_Wait 2`n"+($motion -join "`n")+"`nTest_Wait 0.5")
    }
    # Capture the actual camera at each exposure. Do not change the simulation tick.
    $source=$source -replace '(?m)^jpeg ', "getpos`njpeg "
    $source=$source -replace '(?m)^getpos\r?\ngetpos\r?$', 'getpos'
}
if ($SmokeSun) {
    $sun=(Get-Content -LiteralPath "$root/tests/runtime/smoke_sun.txt" -Raw).TrimEnd()
    $source=$source.Replace('echo SMOKE_ROOF_END',$sun+"`necho SMOKE_ROOF_END")
}
if ($StudioSurvivor) {
    $source=$source.Replace('props_doors/checkpoint_door_02.mdl','survivors/survivor_gambler.mdl').Replace('2326,4770,501','2300,4770,448').Replace('distance=48','distance=60')
    $source=$source.Replace('solid=6','solid=6,DefaultAnim="Heal_Self_Standing_06"')
    $freeze=@'
script NetProps.SetPropInt(panel,"m_bClientSideAnimation",0)
ent_fire panel SetPlaybackRate 0
script NetProps.SetPropInt(panel,"m_fEffects",NetProps.GetPropInt(panel,"m_fEffects") | 8)
script NetProps.SetPropFloat(panel,"m_flCycle",0.125)
script NetProps.SetPropInt(panel,"m_nNewSequenceParity",(NetProps.GetPropInt(panel,"m_nNewSequenceParity")+1)%8)
Test_Wait 1
'@
    $source=$source.Replace('script printl("PANEL ', $freeze+"`n"+'script printl("PANEL ')
    if ($StudioMotion) {
        $motion=foreach ($pass in 'clean','marked','removed') {
            "echo SKIN_BEGIN_$pass"
            if ($pass -eq 'marked') { "script Mark()`nTest_Wait 0.5`nent_fire mark Activate`nTest_Wait 1" }
            if ($pass -eq 'removed') { "r_cleardecals`nTest_Wait 1" }
            $index=0
            foreach ($frame in 8,12,16,20,24,20,16,12,8) {
                $cycle=($frame/64.0).ToString('0.000000',[cultureinfo]::InvariantCulture)
                'script NetProps.SetPropFloat(panel,"m_flCycle",'+$cycle+')'
                'script NetProps.SetPropInt(panel,"m_nNewSequenceParity",(NetProps.GetPropInt(panel,"m_nNewSequenceParity")+1)%8)'
                'Test_Wait 0.35'
                'script printl("SKIN_POSE "+panel.GetSequenceName(panel.GetSequence())+" "+NetProps.GetPropFloat(panel,"m_flCycle"))'
                "getpos`njpeg skin_${pass}_$index 100`nTest_Wait 0.15"
                ++$index
            }
            'r_printdecalinfo detail'
        }
        $source=$source.Replace('r_drawparticles 1',($motion -join "`n")+"`necho SKIN_DONE`nr_drawparticles 1")
    }
}
if ($SmokeFast) {
    $fast=(Get-Content -Raw "$root/tests/runtime/smoke_fast.txt").TrimEnd()
    $samples=foreach ($pass in 'out','back') {
        if ($pass -eq 'out') { 'script ::fastMove = {start=Time(),y=5092,dir=-1}' }
        else { 'script ::fastMove = {start=Time(),y=5012,dir=1}' }
        foreach ($i in 0..47) {
            $frame=$i.ToString('D2')
            'script printl("FAST_SCREEN '+$pass+' '+$i+' "+(Time()-fastMove.start)+" "+fastScreen.GetOrigin().y)'
            "getpos`njpeg fast_${pass}_$frame 100`nTest_RunFrame`nTest_RunFrame`nTest_RunFrame"
        }
        'Test_Wait 0.5'
    }
    $fast=$fast.Replace('// FAST_SAMPLES',($samples -join "`n"))
    $source=$source.Replace('ent_fire smoke_screen Kill',$fast+"`nent_fire smoke_screen Kill")
}
if ($SmokeOblique) {
    $side=(Get-Content -Raw "$root/tests/runtime/smoke_side.txt").TrimEnd()
    if ($SmokeSweep) {
        $sweep=foreach ($pass in 'off','on','back') {
            if ($pass -eq 'off') { 'r_drawparticles 0'; 'Test_Wait 0.6' }
            if ($pass -eq 'on') { 'r_drawparticles 1'; 'Test_Wait 1' }
            $range=if ($pass -eq 'back') { 12..0 } else { 0..12 }
            foreach ($i in $range) {
                "setpos_exact 2278 $(5152-3*$i) 448"
                "setang_exact -1 $(-14+$i) 0"
                'Test_Wait 0.15'
                'getpos'
                "jpeg sweep_${pass}_$i 100"
                'Test_Wait 0.1'
            }
        }
        $side+="`n"+($sweep -join "`n")
    }
    $source=$source.Replace('echo SMOKE_OCCLUSION_END', $side+"`necho SMOKE_OCCLUSION_END")
}
if ($Scene -eq 'survivor_motion') {
    if (!$SurvivorPackRoot -or $Quality -ne 3) { throw 'Supply a reviewed clothing pack and DX11 preset 3.' }
    $flags+=' -nomouse'
    # Hold each pose for all three samples so the light is the only intervention.
    $poses=foreach ($i in 0..7) {
        $cycle=($i/8.0).ToString('0.000',[cultureinfo]::InvariantCulture)
        "script SetPose($cycle)"
        'script foreach(a in cloth) NetProps.SetPropInt(a,"m_nNewSequenceParity",(NetProps.GetPropInt(a,"m_nNewSequenceParity")+1)%8)'
        'Test_Wait 1'
        foreach ($light in 'ambient','lit','return') {
            if ($light -eq 'lit') { "ent_fire fabric_light TurnOn`nTest_Wait 0.5" }
            if ($light -eq 'return') { "ent_fire fabric_light TurnOff`nTest_Wait 0.5" }
            "script ReadPose()`ngetpos`njpeg cloth_${light}_$i 100`nTest_Wait 0.15"
        }
    }
    if ($PSBoundParameters.ContainsKey('Smaa')) {
        $poses+='ent_fire fabric_light TurnOn'
        $poses+='Test_Wait 0.5'
        # Trace the same short arc in both directions under a constant projector.
        $index=0
        foreach ($frame in (8..24 + 23..8)) {
            $cycle=($frame/64.0).ToString('0.000000',[cultureinfo]::InvariantCulture)
            $name=$index.ToString('D2')
            $poses+="script SetPose($cycle)"
            $poses+='script foreach(a in cloth) NetProps.SetPropInt(a,"m_nNewSequenceParity",(NetProps.GetPropInt(a,"m_nNewSequenceParity")+1)%8)'
            $poses+="Test_Wait 0.2`nscript ReadPose()`ngetpos`njpeg cloth_arc_$name 100`nTest_Wait 0.1"
            ++$index
        }
        $poses+='ent_fire fabric_light TurnOff'
    }
    $source=$source.Replace('// POSES',($poses -join "`n"))
}
if ($Scene -eq 'smaa_motion') {
    # The rendered sequence is archived in scenario.txt. Pair each outward
    # angle with its return sample, independent of local frame rate.
    $angles=@(90) + @(91..102) + @(101..90) + @(90,90,90)
    $sweep=foreach ($i in 1..24) {
        $frame=$i.ToString('D2')
        "setang_exact -10 $($angles[$i]) 0`nTest_Wait 0.15`ngetpos`njpeg hedge_turn_$frame 100`nTest_RunFrame"
    }
    $source=$source.Replace('// SWEEP',($sweep -join "`n"))
}
if ($DdsExpected -eq 'props') {
    $flags+=' -nomouse'
    if ($ShelfReflection) {
        $idx=0
        $angles=foreach ($offset in -16,-8,0,8,16,8,0,-8,-16) {
            $x=2210+$offset
            "setpos_exact $x 6280 2666`nsetang_exact 17 90 0`nTest_Wait 0.6`ngetpos`njpeg shelf_$idx 100`nTest_Wait 0.2"
            ++$idx
        }
        $source=$source.Replace('setpos_exact 2168 5784 2650',($angles -join "`n")+"`nsetpos_exact 2168 5784 2650")
    }
    $source=($source -split 'echo REMIX_BATCH_STREETS')[0]+"echo REMIX_BATCH_END`ndisconnect`nTest_Wait 1`nquit`n"
}
if ($Scene -eq 'courtyard_light') {
    foreach ($i in 0..31) {
        $frame=$i.ToString('D2')
        $source+="Test_RunFrame`nTest_RunFrame`ngetpos`njpeg sweep_$frame 100`nTest_RunFrame`n"
    }
    $source+="-moveright`necho COURTYARD_LIGHT_END`ndisconnect`nTest_Wait 1`nquit`n"
}
if ($PackReload) {
    if ($Scene -ne 'pbr_world' -or $Pack -ne 'stock' -or $CourtyardMotion -or $ExpectPackRetry -or
        $ReferenceRoot -or $ReadOnlyFixture -or $DdsExpected -notin 'roughness','orm') { throw 'Reload needs an isolated courtyard DDS fixture.' }
    # Only rename our private copy. Do not operate on the source or any installed pack.
    $scratch=(New-Item -ItemType Directory "$out/packs/local").FullName
    Copy-Item -LiteralPath "$PbrPackRoot/local/materials.kv" -Destination $scratch
    Get-ChildItem -LiteralPath "$PbrPackRoot/local" -Filter '*.dds' -File | Copy-Item -Destination $scratch
    $flags=$flags.Replace('"'+$PbrPackRoot+'"','"'+$out+'/packs"')
    $PbrPackRoot="$out/packs"
    $source=$source.Substring(0,$source.IndexOf('jpeg pbr_world_floor'))+@'
jpeg dds_enabled 100
Test_Wait 1
echo DDS_DISABLE_REQUEST
Test_Wait 3
mat_reloadmaterial concrete/concrete_floor_02
Test_Wait 2
getpos
jpeg dds_disabled 100
Test_Wait 1
echo DDS_ENABLE_REQUEST
Test_Wait 3
mat_reloadmaterial concrete/concrete_floor_02
Test_Wait 2
getpos
jpeg dds_enabled_again 100
Test_Wait 1
echo DDS_RELOAD_END
disconnect
Test_Wait 1
quit
'@
}
if ($CourtyardMotion) {
    $source=$source.Substring(0,$source.IndexOf('mat_force_tonemap_scale 1'))
    $source+="mat_force_tonemap_scale 0`nnoclip`nsetpos_exact 2300 4760 464`nsetang_exact 37 115 0`nTest_Wait 3`n"
    if ($CourtyardOblique) {
        $source+="setpos_exact 2300 4760 438`nsetang_exact 19 115 0`nTest_Wait 3`n"
    }
    # Keep the fast approach and a separate settled lateral sweep.
    foreach ($i in 0..31) {
        $frame=$i.ToString('D2')
        if ($CourtyardOblique) {
            $source+="setpos_exact $(2300+2*$i) $(4760+$i) 438`nTest_Wait 0.25`ngetpos`njpeg pbr_world_move_$frame 100`nTest_RunFrame`n"
            continue
        }
        $source+="setpos_exact $(2300-$i) $(4760+2*$i) $(464-2*$i)`nsetang_exact $(37+$i) 115 0`nTest_RunFrame`nTest_RunFrame`ngetpos`njpeg pbr_world_move_$frame 100`nTest_RunFrame`n"
    }
    $source+="echo PBR_WORLD_END`ndisconnect`nTest_Wait 1`nquit`n"
}
$scriptPath="$mod/testscripts/$id.txt"
$expected=[regex]::Matches($source,'(?m)^jpeg (\w+) ')
$end=[regex]::Match($source,'(?m)^echo (\w+_END)\s*$').Groups[1].Value
if (!$expected.Count -or !$end) { throw 'The test needs named screenshots and an end marker.' }
$cfg="$mod/cfg/config.cfg"
$log="$mod/console.log"
$command="-game left4dead2 -localbaseline -insecure -windowed -noborder -w $Width -h $Height -novid -nojoy -nobreakpad -testscript $id.txt -condebug -perfbackground -dx11stats -dx11quality $Quality $flags +sv_lan 1"
if ($SmokeLegacy) {
    # Command-line VPKs load before addons. Put both independent test VMTs in native addon order.
    $fixture="$out/source"
    New-Item -ItemType Directory "$fixture/addons" | Out-Null
    Copy-Item "$root/build/perf/fixtures/smoke-fade-12/pak01_dir.vpk" "$fixture/addons/legacy.vpk"
    Copy-Item "${smokePack}_dir.vpk" "$fixture/addons/candidate.vpk"
    if ((Get-FileHash "$fixture/addons/legacy.vpk").Hash -ne 'fb647577b21862c52bc0dc7c6b282755108a824068c682310f832ce665fce22c') {
        throw 'Unexpected legacy VMT fixture'
    }
    '"AddonList" { "legacy.vpk" "1" "candidate.vpk" "1" }' | Set-Content "$fixture/addonlist.txt" -Encoding ascii
    $command=$command.Replace('-localbaseline','-readonlyaddons "'+$fixture+'"')
    Get-ChildItem $fixture -File -Recurse | Get-FileHash | Export-Csv "$out/source-before.csv"
}
if ($ReferenceRoot) {
    $command=$command.Replace('-localbaseline',('-readonlyaddons "'+$ReferenceRoot+'"'))
}
if ($ReadOnlyFixture) {
    if ($Pack -ne 'stock' -or $Scene -ne 'pbr_world') { throw 'ReadOnlyFixture requires pbr_world and stock.' }
    $fixture="$out/source"
    New-Item -ItemType Directory "$fixture/addons/workshop" -Force | Out-Null
    Copy-Item "$root/build/perf/fixtures/pbr-world-vtf/pak01_dir.vpk" "$fixture/addons/workshop/123.vpk"
    $entries='"workshop\123.vpk" "1" "disabled.vpk" "0"'
    if ($ConflictFixture) {
        Copy-Item "$root/build/perf/fixtures/pbr-world-1k-base/pak01_dir.vpk" "$fixture/addons/manual.vpk"
        $bytes=[IO.File]::ReadAllBytes("$fixture/addons/workshop/123.vpk")
        [IO.File]::WriteAllBytes("$fixture/addons/broken.vpk", $bytes[0..($bytes.Length-2)])
        $entries+=' "missing.vpk" "1" "broken.vpk" "1" "manual.vpk" "1"'
        if (!$PbrPackRoot) { $command+=' -tracevpk materials\concrete\concrete_floor_02.vtf' }
    }
    ('"AddonList" { '+$entries+' }') | Set-Content "$fixture/addonlist.txt" -Encoding ascii
    $command=$command.Replace('-localbaseline',"-readonlyaddons `"$fixture`"")
    Get-ChildItem $fixture -File -Recurse | Get-FileHash | Export-Csv "$out/source-before.csv"
}
if ($Pack -like 'world*') {
    $manifest=Get-Content "$root/build/perf/fixtures/$folder/manifest.json" -Raw | ConvertFrom-Json
    if ((Get-FileHash "${base}_dir.vpk").Hash -ne $manifest.sha256) { throw 'Fixture hash mismatch' }
    if ($tier.Success) {
        $size=1024 * [int]$tier.Groups[1].Value
        if ($manifest.texture.uvScale.Count -ne 2 -or $manifest.texture.uvScale[0] -ne $size / 512 -or $manifest.texture.uvScale[1] -ne $size / 512) {
            throw 'Regenerate courtyard fixtures with the original 512 px mapping scale.'
        }
        if ($manifest.variant -ne $Pack -or $manifest.texture.width -ne $size -or $manifest.texture.height -ne $size) {
            throw 'Unexpected concrete fixture variant or dimensions'
        }
    }
    Copy-Item "$root/build/perf/fixtures/$folder/manifest.json" "$out/manifest.json"
}
$command | Set-Content "$out/args.txt"
if ($Scene -eq 'studio_decal') {
    Get-FileHash -LiteralPath "$stage/bin/studiorender.dll" | Export-Csv "$out/studio-hash.csv"
}
Get-FileHash -LiteralPath "$stage/bin/engine.dll","$stage/bin/shaderapidx11.dll","$stage/bin/materialsystem.dll","$mod/bin/client.dll","$mod/bin/server.dll","$stage/bin/stdshader_dx9.dll" | Export-Csv "$out/hashes.csv"
if (Test-Path $cfg) { Copy-Item $cfg "$out/before.cfg" }
$p=$null
Write-Host "Evidence: $out"
try {
    if (Test-Path $log) { Move-Item $log "$out/previous.log" }
    $source.Replace('jpeg ',"jpeg ${id}_") | Set-Content -LiteralPath $scriptPath -Encoding ascii
    Copy-Item $scriptPath "$out/scenario.txt"
    $p=Start-Process "$stage/left4dead2.exe" -WindowStyle Hidden -WorkingDirectory $stage -ArgumentList $command -PassThru -RedirectStandardOutput "$out/game.log" -RedirectStandardError "$out/game.err"
    if ($PackReload) {
        foreach ($action in 'DISABLE','ENABLE') {
            $timer=[Diagnostics.Stopwatch]::StartNew()
            while (!(Test-Path -LiteralPath $log) -or !(Select-String -LiteralPath $log -Pattern "^DDS_${action}_REQUEST" -Quiet)) {
                if ($timer.Elapsed.TotalSeconds -gt 120 -or $p.WaitForExit(100)) { throw "Missing pack switch $action" }
            }
            if ($action -eq 'DISABLE') { Rename-Item -LiteralPath "$scratch/materials.kv" -NewName 'disabled.kv' }
            else { Rename-Item -LiteralPath "$scratch/disabled.kv" -NewName 'materials.kv' }
        }
    }
    if (!$p.WaitForExit(210000)) { throw 'Isolated visual test timed out.' }
    $p.ExitCode | Set-Content "$out/exit.txt"
    if ($p.ExitCode -ne 0) { throw "Client exit $($p.ExitCode)" }
    if (!(Select-String -LiteralPath $log -SimpleMatch $end -Quiet)) { throw "Missing $end" }
    if ($StockLighting) {
        $lines=Get-Content -LiteralPath $log
        if (!(Select-String -LiteralPath "$out/game.log" -SimpleMatch 'ShaderAPI: connected shaderapidx11.dll' -Quiet) -or
            $lines -match '^DX11_PBR draw=|^Unknown command: |DX11: cannot upload texture|AN ERROR HAS OCCURR?ED' -or
            (Get-ChildItem -LiteralPath $empty -Force)) { throw 'Unexpected backend, material or script failure in stock run.' }
        $pbr=[int]($Quality -ge 1 -and $Omit -ne 'pbr')
        $ao=[int]($Quality -ge 2 -and $Omit -ne 'gtao')
        $gi=[int]($Quality -ge 2 -and $Omit -ne 'ssgi')
        $ssr=[int]($Quality -eq 3 -and $pbr -and $Omit -ne 'ssr')
        $settings="DX11: quality=$Quality pbr=$pbr ibl=$pbr gtao=$ao ssgi=$gi ssr=$ssr smaa=0"
        if (!(Select-String -LiteralPath $log,"$out/game.log" -SimpleMatch $settings -Quiet)) { throw "Missing $settings" }
        if (($SceneView -or $ao -or $gi -or $ssr) -and
            !($lines -match "^DX11_SCENE frame=\d+ size=${Width}x${Height} mode=$SceneView ")) { throw 'Missing scene buffer pass.' }
        if ($Scene -eq 'lighting_play') {
            $poses=@($lines -match '^setpos .*;setang ')
            if ($poses.Count -ne 5) { throw 'Incomplete movement trace' }
            $start=[double[]]($poses[0].Replace(';setang','').Split(' ')[1..6])
            $walk=[double[]]($poses[1].Replace(';setang','').Split(' ')[1..6])
            $turn=[double[]]($poses[3].Replace(';setang','').Split(' ')[1..6])
            $distance=[math]::Sqrt([math]::Pow($walk[0]-$start[0],2)+[math]::Pow($walk[1]-$start[1],2))
            $yaw=[math]::Abs([math]::IEEERemainder($turn[4]-$walk[4],360))
            if ($distance -lt 8 -or $yaw -lt 60) { throw "Insufficient movement distance=$distance angle=$yaw" }
            Write-Output "Movement distance=$distance angle=$yaw"
        }
        if ($Scene -eq 'lighting_sources') {
            if (!($lines -match '^RECEIVER models/survivors/survivor_gambler\.mdl') -or
                !($lines -match '^POINT_SOURCE true') -or @($lines -match '^setpos .*;setang ').Count -ne $expected.Count) {
                throw 'Missing model, light or camera evidence.'
            }
            if ($HighInputs) {
                $area=[int]($Quality -ge 2 -and $Omit -ne 'shadowfilter')
                if (!($lines -match "^DX11: sampled flashlight shadow depth .* area=$area$")) { throw 'Missing requested shadow mode.' }
            }
        }
    }
    if ($ParticleTrace -and !(Select-String -LiteralPath $log -Pattern '^DX11_PARTICLE material=' -Quiet)) { throw 'Missing particle binding trace' }
    if ($Scene -eq 'smoke_roof') {
        $lines=Get-Content $log
        if (!($lines -match '^ROOF_PLUME true') -or !($lines -match '^DX11_SMAA mode=2 size=1280x720 passes=3$') -or
            $lines -match 'AN ERROR HAS OCCURR?ED|^Unknown command: |column = .* : error ' -or
            @($lines -match '^setpos .*;setang ').Count -ne $expected.Count) { throw 'Incomplete rooftop smoke' }
    }
    if ($Scene -eq 'smoke_occlusion') {
        $backend=if ($Dx9) { 'shaderapidx9.dll' } else { 'shaderapidx11.dll' }
        if (!(Select-String -LiteralPath "$out/game.log" -SimpleMatch "ShaderAPI: connected $backend" -Quiet)) { throw 'Unexpected backend' }
        $lines=Get-Content -LiteralPath $log
        if ($lines -match 'AN ERROR HAS OCCURR?ED|column = \(\d+\) : error |^Unknown command: |DX11: cannot upload texture' -or
            !($lines -match '^SCREEN_READY models/props/cs_office/vending_machine\.mdl\s*$') -or
            !($lines -match '^PLUME_READY true\s*$') -or !($lines -match '^FLAME_READY true\s*$')) { throw 'Incomplete smoke fixture' }
        if (!$Dx9 -and !($lines -match '^DX11: first particle depth fade ')) { throw 'Missing particle depth fade' }
        if ($SmokeFast -and (@($lines -match '^FAST_SCREEN (out|back) \d+ [\d.eE+-]+ [\d.]+\s*$').Count -ne 96 -or
            $lines -match 'FAILED to call script think function')) { throw 'Incomplete fast smoke screen movement' }
        if ($SmokeOblique -or $SmokeLegacy -or $SmokeFast) {
            if (!($lines -match '^DX11_SMAA mode=2 size=1280x720 passes=3$')) { throw 'Missing Ultra SMAA' }
            if (!$SmokeFade -and !($lines -match '^VPK_SOURCE file=materials\\particle\\smoke1\\smoke1\.vmt winner=".*\\left4dead2\\pak01_dir\.vpk"')) {
                throw 'Missing stock smoke source'
            }
        }
        if ($SmokeLegacy) {
            Get-ChildItem $fixture -File -Recurse | Get-FileHash | Export-Csv "$out/source-after.csv"
            if (Compare-Object (Get-Content "$out/source-before.csv") (Get-Content "$out/source-after.csv")) { throw 'Smoke fixture changed' }
            # The pre-mount startup probes see the base game. Check all subsequent reads.
            $mount=Select-String -LiteralPath $log -Pattern '^Addons: read-only list .*accepted=2 skipped=0$' | Select-Object -First 1
            if (!$mount) { throw 'Missing legacy smoke mount' }
            $mounted=$lines[$mount.LineNumber..($lines.Count-1)]
            $winner=@($mounted -match '^VPK_SOURCE file=materials\\particle\\smoke1\\smoke1\.vmt winner=')
            if (!$winner.Count -or
                ($winner -notmatch '\\addons\\legacy\.vpk"$') -or
                !($mounted -match '^VPK_SOURCE file=materials\\particle\\smoke1\\smoke1\.vmt shadowed=".*\\addons\\candidate\.vpk"') -or
                !($lines -match '^DX11_PARTICLE material=particle/smoke1/smoke1 shader=Spritecard readonly=1 depthblend=1 scale=12 snapshot=1 fade=12 inverse=0 dual=0 frames=0\s*$')) {
                throw 'Legacy smoke VMT did not win over candidate'
            }
        } elseif ($SmokeFade) {
            if (!($lines -match "^DX11_PARTICLE material=particle/smoke1/smoke1 shader=Spritecard readonly=1 depthblend=1 scale=$SmokeFade snapshot=1 fade=$SmokeFade inverse=0 dual=0 frames=0\s*$")) {
                throw 'Unexpected smoke depth binding'
            }
            if (!($lines -match "^VPK_SOURCE file=materials\\particle\\smoke1\\smoke1.vmt winner=.*[\\/]smoke-fade-$SmokeFade[\\/]pak01_dir.vpk")) { throw 'Missing smoke VMT override' }
        }
        $poses=@($lines -match '^setpos .*;setang ')
        if ($poses.Count -ne $expected.Count) { throw 'Missing smoke camera' }
        $target=2270.051514,5111.726562,510.03125,5,0,0
        for ($j=0; $j -lt $poses.Count; ++$j) {
            $pose=$poses[$j]
            if ($expected[$j].Groups[1].Value.StartsWith('side_')) { $target=2278,5152,510,-1,-14,0 }
            if ($expected[$j].Groups[1].Value -match '^sweep_(off|on|back)_(\d+)$') {
                $step=[int]$Matches[2]
                $target=2278,(5152-3*$step),510,-1,(-14+$step),0
            }
            $actual=[double[]](($pose -replace '^setpos |;setang','').Trim() -split '\s+')
            if ($actual.Count -ne 6) { throw 'Invalid smoke camera' }
            foreach ($i in 0..5) {
                if ([math]::Abs($target[$i]-$actual[$i]) -gt .01) { throw "Unsettled smoke camera $pose" }
            }
        }
    }
    if ($Scene -eq 'smaa_edges') {
        $lines=Get-Content -LiteralPath $log
        if (!(Select-String -LiteralPath "$out/game.log" -SimpleMatch 'ShaderAPI: connected shaderapidx11.dll' -Quiet)) { throw 'Unexpected backend' }
        if (!($lines -match '^Map: c1m2_streets\s*$') -or $lines -match 'AN ERROR HAS OCCURR?ED|column = \(\d+\) : error |^Unknown command: ') { throw 'Incomplete SMAA street scene' }
        $passes=if ($Smaa) { 3 } else { 0 }
        $reports=@($lines -match '^DX11_SMAA ')
        if (!$reports.Count -or ($reports -notmatch "^DX11_SMAA mode=$Smaa size=${Width}x${Height} passes=$passes\s*$")) {
            throw "Unexpected SMAA diagnostic for mode $Smaa"
        }
        foreach ($shot in $expected) {
            $filename="${id}_$($shot.Groups[1].Value).jpg"
            if (!($lines -match ([regex]::Escape($filename)+".*\(${Width}x${Height}\)"))) { throw "Missing $filename at requested resolution" }
        }
        $poses=@($lines -match '^setpos .*;setang ')
        if ($poses.Count -ne $expected.Count) { throw 'Missing SMAA camera evidence' }
        $target=815,3210,639,8,2,0
        foreach ($pose in $poses) {
            $actual=[double[]](($pose -replace '^setpos |;setang','').Trim() -split '\s+')
            if ($actual.Count -ne 6) { throw 'Invalid SMAA camera' }
            foreach ($i in 0..5) { if ([math]::Abs($target[$i]-$actual[$i]) -gt .01) { throw 'Unsettled SMAA camera' } }
        }
    }
    if ($Scene -eq 'smaa_motion') {
        if (!(Select-String -LiteralPath "$out/game.log" -SimpleMatch 'ShaderAPI: connected shaderapidx11.dll' -Quiet)) { throw 'Unexpected backend' }
        $lines=Get-Content -LiteralPath $log
        if (!($lines -match '^Map: c1m2_streets\s*$') -or $lines -match 'AN ERROR HAS OCCURR?ED|column = \(\d+\) : error |^Unknown command: ') { throw 'Incomplete SMAA motion scene' }
        $passes=if ($Smaa) { 3 } else { 0 }
        $phases=($lines -join "`n") -split '(?m)^SMAA_MOTION_(?:SMALL|RESTORE)\s*$'
        if ($phases.Count -ne 3) { throw 'Missing SMAA window transitions' }
        $poses=@($lines -match '^setpos .*;setang ')
        if ($poses.Count -ne $angles.Count -or $expected.Count -ne $angles.Count) { throw 'Incomplete SMAA camera sequence' }
        foreach ($i in 0..($angles.Count-1)) {
            $actual=[double[]](($poses[$i] -replace '^setpos |;setang','').Trim() -split '\s+')
            $target=260,3050,582,-10,$angles[$i],0
            if ($actual.Count -ne 6) { throw "Invalid SMAA camera at $i" }
            foreach ($j in 0..5) {
                if ([math]::Abs($actual[$j]-$target[$j]) -gt .01) { throw "SMAA camera drift at $i, $($poses[$i])" }
            }
            $name=$expected[$i].Groups[1].Value
            $phase=switch ($name) { 'hedge_small' {1} 'hedge_restored' {2} default {0} }
            $size=if ($phase -eq 1) { '1024x768' } else { '1280x720' }
            if ($phases[$phase] -notmatch "(?m)^DX11_SMAA mode=$Smaa size=$size passes=$passes\s*$" -or
                $phases[$phase] -notmatch "${id}_${name}\.jpg.*\($size\)") {
                throw "Missing SMAA pass or screenshot evidence for $name at $size"
            }
        }
    }
    if ($SurvivorPackRoot) {
        if ($survivorBc5) {
            node "$PSScriptRoot/survivor-normal.cjs" --check "$SurvivorPackRoot/local" $log > "$out/survivors.json"
        } else {
            node "$PSScriptRoot/survivor-pbr.cjs" --check $log > "$out/survivors.json"
        }
        if ($LASTEXITCODE) { throw 'Incomplete survivor PBR evidence' }
    }
    if ($Scene -eq 'survivor_motion') {
        $passes=if ($Smaa) { 3 } else { 0 }
        $reports=@(Get-Content $log | Where-Object { $_ -match '^DX11_SMAA ' })
        if ((Select-String -LiteralPath $log -Pattern 'AN ERROR HAS OCCURR?ED|^Unknown command: |column = .* : error ' -Quiet) -or
            !$reports.Count -or ($reports -cne "DX11_SMAA mode=$Smaa size=1280x720 passes=$passes") -or
            @((Get-Content "$out/survivors.json" -Raw | ConvertFrom-Json).drawn).Count -ne 4) {
            throw 'Incomplete clothing motion or SMAA evidence'
        }
    }
    if ($Scene -eq 'street_lighting') {
        if ($Parity -and !$Dx9) {
            foreach ($marker in 'DX11: parity active','DX11: quality=0 pbr=0 ibl=0 gtao=0 ssgi=0 ssr=0 smaa=0') {
                if (!(Select-String -LiteralPath $log,"$out/game.log" -SimpleMatch $marker -Quiet)) { throw "Missing $marker" }
            }
            if (Select-String -LiteralPath $log -Pattern '^DX11_PBR draw=|DX11: cannot upload texture' -Quiet) {
                throw 'Unexpected enhanced draw or texture upload failure in parity run.'
            }
        }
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
    if ($ReadOnlyFixture) {
        Get-ChildItem $fixture -File -Recurse | Get-FileHash | Export-Csv "$out/source-after.csv"
        if (Compare-Object (Get-Content "$out/source-before.csv") (Get-Content "$out/source-after.csv")) { throw 'Fixture changed' }
        $checks=if ($ConflictFixture) {
            'Addons: read-only list .*accepted=2 skipped=2'
            'Addons: skipped VPK reason=missing path=".*[/\\]missing\.vpk"'
            'Addons: skipped VPK reason=invalid_tree_or_payload path=".*[/\\]broken\.vpk"'
            'VPK_SOURCE file=materials[/\\]concrete[/\\]concrete_floor_02\.vtf winner=".*[/\\]workshop[/\\]123\.vpk"'
            'VPK_SOURCE file=materials[/\\]concrete[/\\]concrete_floor_02\.vtf shadowed=".*[/\\]manual\.vpk"'
        } else { 'Addons: read-only list .*accepted=1 skipped=0' }
        foreach ($check in $checks) {
            if (!(Select-String -LiteralPath "$out/game.log",$log -Pattern $check -Quiet)) { throw "Missing read-only evidence: $check" }
        }
    }
    if ($Scene -in 'pbr_world','remix_floor','dds_lifecycle','courtyard_light','remix_batch') {
        if ($Scene -eq 'remix_floor') {
            $poses=@(Select-String -LiteralPath $log -Pattern '^setpos .*;setang ')
            if ($poses.Count -ne 4) { throw 'Missing Remix floor cameras' }
            $targetPose=-4990,1100,454,35,90,0,-4990,1100,454,35,90,0,-4990,1180,412,70,90,0,-1152,2660,326,35,90,0
            $actualPose=foreach ($pose in $poses) {
                [double[]](($pose.Line -replace '^setpos |;setang','').Trim() -split '\s+')
            }
            if ($actualPose.Count -ne 24) { throw 'Invalid Remix floor cameras' }
            foreach ($i in 0..23) {
                if ([math]::Abs($targetPose[$i]-$actualPose[$i]) -gt .01) { throw 'Unsettled Remix floor camera' }
            }
        } elseif ($Scene -eq 'remix_batch') {
            $events=Get-Content -LiteralPath $log -Raw
            if ($events -notmatch '(?m)^Map: c1m1_hotel\s*$' -or ($DdsExpected -ne 'props' -and $events -notmatch '(?m)^Map: c1m2_streets\s*$') -or
                @(Select-String -LiteralPath $log -Pattern '^setpos .*;setang ').Count -ne $expected.Count) { throw 'Missing batch map or camera' }
            $poses=@(Select-String -LiteralPath $log -Pattern '^setpos .*;setang ')
            $views=[regex]::Matches($source,'(?m)^setpos_exact (.+)\r?\nsetang_exact (.+)')
            $index=0
            for ($i=0; $i -lt $poses.Count; $i++) {
                # The material reload repeats the previous view.
                if ($expected[$i].Groups[1].Value -eq 'hotel_original_reload') { $index-- }
                $view=$views[$index++]
                $target=[double[]](($view.Groups[1].Value.Trim()+' '+$view.Groups[2].Value.Trim()) -split '\s+')
                $target[2]+=62
                $actual=[double[]](($poses[$i].Line -replace '^setpos |;setang','').Trim() -split '\s+')
                foreach ($j in 0..5) {
                    if ([math]::Abs($target[$j]-$actual[$j]) -gt .01) { throw "Unsettled batch camera $i" }
                }
            }
        } elseif ($Scene -eq 'courtyard_light') {
            $poses=@(Select-String -LiteralPath $log -Pattern '^setpos .*;setang ')
            if ($poses.Count -ne 40 -or (Select-String -LiteralPath $log -Pattern 'AN ERROR HAS OCCURR?ED|column = \(\d+\) : error |^Unknown command: ' -Quiet)) { throw 'Incomplete light sweep' }
            $phases=@(Select-String -LiteralPath $log -Pattern '^COURTYARD_(DECAL|PROJECT)_(ON|OFF)\s*$' | ForEach-Object { $_.Line.Trim() })
            if (($phases -join ' ') -ne 'COURTYARD_DECAL_ON COURTYARD_DECAL_OFF COURTYARD_PROJECT_ON COURTYARD_PROJECT_OFF') { throw 'Missing courtyard phase' }
            $counts=@(Select-String -LiteralPath $log -Pattern '^\d+ decals: \d+ permanent, (\d+) dynamic' | ForEach-Object { $_.Matches[0].Groups[1].Value })
            if (($counts -join ',') -ne '0,1,0') { throw 'Missing dynamic decal or cleanup' }
            if (!$Dx9) {
                $events=Get-Content -LiteralPath $log -Raw
                $active=[regex]::Match($events,'(?ms)^COURTYARD_DECAL_ON\s*(.*?)^COURTYARD_DECAL_OFF').Groups[1].Value
                if ($active -notmatch '(?m)^BSP_DECAL .* material=decals/bloodstain_002 surface=concrete/concrete_floor_02 face=\d+ vertices=(?:[3-9]|[1-9]\d+) cached=1 alpha=[1-9]\d* batch=1 draw=1 format=524293\s*$') {
                    throw 'Missing cached DX11 decal on the courtyard floor'
                }
            }
            $lastX=0
            for ($i=0; $i -lt $poses.Count; $i++) {
                $pose=[double[]](($poses[$i].Line -replace '^setpos |;setang','').Trim() -split '\s+')
                if ($pose.Count -ne 6) { throw "Invalid courtyard pose $i" }
                $goal=2300,4760,526,37,115,0
                if ($i -ge 8) {
                    if ($pose[0] -lt $lastX) { throw "Backwards sweep at $i" }
                    if ($i -eq 8) { $startX=$pose[0] }
                    $lastX=$pose[0]
                    $goal=@($pose[0],$pose[1],500,19,115,0)
                }
                foreach ($j in 0..5) {
                    if ([math]::Abs($goal[$j]-$pose[$j]) -gt .01) { throw "Unsettled courtyard pose $i" }
                }
            }
            if ($lastX-$startX -lt 10) { throw 'Courtyard sweep did not move' }
        } elseif ($Scene -eq 'dds_lifecycle') {
            $events=Get-Content -LiteralPath $log -Raw
            $parts=$events -split '(?m)^DDS_LIFE_(?:RESIZE|HOTEL|RETURN|RELOAD)\s*'
            if ($parts.Count -ne 5 -or $parts[2] -notmatch '(?m)^Map: c1m1_hotel\s*$' -or
                $parts[3] -notmatch '(?m)^Map: c1m2_streets\s*$' -or
                $parts[1] -notmatch 'dds_small.jpg.*1024x768' -or $parts[1] -notmatch 'dds_restored.jpg.*1280x720') {
                throw 'Incomplete DDS reload or map round trip'
            }
            foreach ($i in 0,3,4) {
                if ($parts[$i] -notmatch "PBR_PACK material=$sample .* digest=") { throw 'Missing DDS selection on load, return or reload' }
            }
            if (($events -split '(?m)^setpos 2300\.000000 4760\.000000 526\.000000;setang 3[67]\.').Count -ne 5) { throw 'Unsettled lifecycle cameras' }
        } elseif ($CourtyardOblique) {
            $poses=@(Select-String -LiteralPath $log -Pattern '^setpos .*;setang ')
            if ($poses.Count -ne 32) { throw 'Missing oblique sweep samples' }
            foreach ($i in 0..31) {
                $pose=[double[]](($poses[$i].Line -replace '^setpos |;setang','').Trim() -split '\s+')
                $goal=@((2300+2*$i),(4760+$i),500,19,115,0)
                foreach ($j in 0..5) {
                    if ([math]::Abs($pose[$j]-$goal[$j]) -gt .01) { throw "Unsettled oblique sample $i" }
                }
            }
        } elseif ($PackReload) {
            $parts=(Get-Content -LiteralPath $log -Raw) -split '(?m)^DDS_(?:DISABLE|ENABLE)_REQUEST'
            if ($parts.Count -ne 3 -or $parts[1] -match "PBR_PACK material=$sample .* digest=" -or
                $parts[1] -notmatch 'dds_disabled.jpg') { throw 'Unexpected binding while pack was absent' }
            foreach ($part in $parts) {
                if ($part -notmatch '(?m)^setpos 2300\.000000 4760\.000000 526\.000000;setang 3[67]\.') { throw 'Pack reload camera moved' }
            }
            foreach ($i in 0,2) {
                if ($parts[$i] -notmatch "PBR_PACK material=$sample .* digest=") { throw 'Missing pack before or after switch' }
            }
        } elseif (!$CourtyardMotion -and !$Dx9) {
            $poses=@(Select-String -LiteralPath $log -Pattern '^setpos .*;setang ')
            if ($poses.Count -lt 2) { throw 'Missing courtyard camera positions' }
            $targetPose=2300,4760,526,37,115,0,2300,4760,464,78,115,0
            $actualPose=foreach ($pose in $poses[0,1]) {
                [double[]](($pose.Line -replace '^setpos |;setang','').Trim() -split '\s+')
            }
            if ($actualPose.Count -ne 12) { throw 'Invalid courtyard camera positions' }
            foreach ($i in 0..11) {
                if ([math]::Abs($targetPose[$i]-$actualPose[$i]) -gt .01) {
                    throw 'Courtyard camera was not settled. Discard this capture.'
                }
            }
        }
        if ($ReferenceRoot -and !(Select-String -LiteralPath $log -Pattern 'Addons: read-only list .*accepted=[1-9]\d* skipped=0' -Quiet)) { throw 'Incomplete reference mount' }
        if (!$Dx9 -and !(Select-String -LiteralPath "$out/game.log" -SimpleMatch 'ShaderAPI: connected shaderapidx11.dll' -Quiet)) { throw 'Unexpected backend' }
        $worldDraw=Select-String -LiteralPath $log -Pattern 'DX11_PBR draw=.*kind=world'
        if ($tier.Success) {
            $allocations=Select-String -LiteralPath $log -Pattern 'DX11_TEXTURE name=concrete/concrete_floor_02 size='
            if (!$allocations -or ($allocations.Line -notmatch "size=${size}x${size} ")) { throw "Expected a $size px courtyard texture. Check mip limits." }
        }
        if ($DdsExpected -eq 'props') {
            $report=node "$PSScriptRoot/remix-evidence.cjs" "$PbrPackRoot/local" $log | ConvertFrom-Json
            if ($LASTEXITCODE -or $report.materials -ne 4 -or $report.drawn -ne 4 -or
                $events -match '(?m)AN ERROR HAS OCCURR?ED|column = \(\d+\) : error |^Unknown command: ') {
                throw 'Incomplete hotel prop diagnostic'
            }
            if ($ShelfReflection) {
                $settings="DX11: quality=3 pbr=1 ibl=$probe gtao=1 ssgi=1 ssr=$ssr smaa=2"
                if ($expected.Count -ne 16 -or !(Select-String -LiteralPath "$out/game.log" -SimpleMatch $settings -Quiet) -or
                    @($report.rows | Where-Object { $probe -notin $_.ibl -or (!$probe -and 1 -in $_.ibl) }).Count) {
                    throw 'Unexpected reflection settings or missing probe comparison'
                }
            }
            if ((Split-Path -Leaf $PbrPackRoot) -match '^remix-(shelf-no-normal|shelf-no-orm)-m2-xy$') {
                $mode=$Matches[1]
                node "$PSScriptRoot/remix-props.cjs" --replay $mode $log > "$out/props.json"
                if ($LASTEXITCODE -or $report.uploads -ne 7) { throw 'Invalid isolated shelf channels' }
            } elseif ($report.uploads -notin 8,12) { throw 'Unexpected hotel prop uploads' }
        } elseif ($DdsExpected) {
            $draw=@($worldDraw.Line) -match "draw=$sample "
            if ($DdsExpected -eq 'fallback') {
                if ($draw -or (Select-String -LiteralPath $log -Pattern "PBR_PACK material=$sample .* digest=" -Quiet)) {
                    throw 'Unexpected courtyard binding after fallback'
                }
                if ($ConflictFixture -and !(Select-String -LiteralPath $log -Pattern 'PBR_PACK material=concrete/concrete_floor_02 .*reason=source_mismatch' -Quiet)) {
                    throw 'Missing conflict rejection'
                }
            } elseif ($DdsExpected -eq 'native') {
                if (!($draw -match 'normal=1 orm=1 ibl=1 .*bc5=0 roughness_map=0 kind=world') -or
                    (Select-String -LiteralPath $log -Pattern 'PBR_(PACK|DIGEST) material=concrete/concrete_floor_02 ' -Quiet)) {
                    throw 'Native PBR did not take precedence'
                }
            } else {
                $orm=[int]($DdsExpected -eq 'orm')
                $rough=[int]($DdsExpected -in 'roughness','flat','original')
                $normal=[int]($DdsExpected -ne 'flat')
                $binding=Select-String -LiteralPath $log -Pattern "^PBR_PACK material=$sample root=(.+) digest=(\S+)" | Select-Object -Last 1
                if (!$binding) { throw "Missing independent material binding for $sample" }
                $folder=Split-Path -Leaf $binding.Matches[0].Groups[1].Value
                $expectedFolder=if ($ExpectPackRetry) { 'base' } else { 'local' }
                if ($folder -ne $expectedFolder) { throw 'Unexpected pack folder' }
                if ($ExpectPackRetry -and !(Select-String -LiteralPath $log -Pattern "^PBR_PACK material=$sample root=.*[/\\]local reason=unavailable_channel" -Quiet)) {
                    throw 'Missing failed local channel before retry'
                }
                $manifest=Get-Content -LiteralPath "$PbrPackRoot/$folder/materials.kv" -Raw
                $entry=[regex]::Match($manifest,'"'+$sample+'"\s*\{([^{}]*)\}').Groups[1].Value
                if (!$entry.Contains('"'+$binding.Matches[0].Groups[2].Value+'"')) { throw 'Source digest mismatch' }
                if ($DdsExpected -eq 'constant') {
                    $value=[regex]::Match($entry,'"roughness"\s+"([0-9.]+)"')
                    if (!$value.Success) { throw 'Missing roughness constant' }
                    $literal=([double]$value.Groups[1].Value).ToString('F3',[Globalization.CultureInfo]::InvariantCulture)
                    if (!($draw -match ('roughness='+[regex]::Escape($literal)+' '))) { throw 'Incorrect roughness constant' }
                }
                $channels=[regex]::Matches($entry,'"(albedo|normal|roughness|orm|detail)"\s+"([a-f0-9]{64}\.dds)"')
                if ($DdsExpected -eq 'original') {
                    if ($entry -notmatch '"original_albedo"\s+"1"' -or $entry -match '"albedo"' -or
                        $channels.Count -ne 2 -or @($channels | ForEach-Object { $_.Groups[1].Value }) -notcontains 'normal' -or
                        @($channels | ForEach-Object { $_.Groups[1].Value }) -notcontains 'roughness' -or
                        @(Select-String -LiteralPath $log -Pattern "^PBR_PACK material=$sample .* digest=").Count -lt 2) {
                        throw 'Missing original-albedo inputs or reload'
                    }
                } elseif ($channels.Count -lt 3) { throw 'Missing fixture channels' }
                foreach ($channel in $channels) {
                    $file=$channel.Groups[2].Value
                    [byte[]]$header=Get-Content -LiteralPath "$PbrPackRoot/$folder/$file" -AsByteStream -TotalCount 32
                    $w=[BitConverter]::ToUInt32($header,16)
                    $h=[BitConverter]::ToUInt32($header,12)
                    $levels=[BitConverter]::ToUInt32($header,28)
                    # TextureManager deduplicates byte-identical uploads per channel across roots.
                    $path="$PbrPackRoot/$folder/$file"
                    if ((Get-FileHash -LiteralPath $path).Hash -ne $file.Substring(0,64)) { throw 'Fixture content changed' }
                    $key=(Get-FileHash -LiteralPath $path -Algorithm MD5).Hash
                    $slot=@{albedo=0;normal=1;roughness=2;orm=3;detail=4}[$channel.Groups[1].Value]
                    $pattern="PBR_DDS name=__dds/$slot/$key size=${w}x$h levels=$levels file=.*[/\\]"+[regex]::Escape($file)+'$'
                    if (!(Select-String -LiteralPath $log -Pattern $pattern -Quiet)) { throw "Missing DDS upload for $file" }
                }
                $detailHit=Select-String -LiteralPath $log -Pattern "DX11_DETAIL material=$sample .*mode=0 .*linear=1" -Quiet
                $probe=if ($Scene -eq 'remix_floor' -or $DdsExpected -eq 'original') { '[01]' } else { '1' }
                if (!($draw -match "normal=$normal orm=$orm ibl=$probe .*bc5=$normal roughness_map=$rough kind=world") -or
                    $detailHit -ne $entry.Contains('"detail"') -or
                    (Select-String -LiteralPath $log -Pattern 'DX11: cannot upload texture' -Quiet)) {
                    throw 'Missing DDS mip chain, channels, detail or probe, or failed texture upload'
                }
            }
        } elseif ($Surface) {
            $detailHit=Select-String -LiteralPath $log -Pattern 'DX11_DETAIL material=concrete/concrete_floor_02 .*mode=0 .*linear=1' -Quiet
            if ($detailHit -ne ($Surface -ne 'base')) { throw 'Unexpected courtyard detail state' }
            if ($Surface -eq 'full') {
                if (!($worldDraw.Line -match 'draw=concrete/concrete_floor_02 .*normal=1 orm=1 ibl=1 .*kind=world')) { throw 'Missing normal, ORM or probe' }
            } elseif ($worldDraw) { throw 'Unexpected world PBR draw' }
        } elseif (($Pack -in 'world','world-gray' -or $Pack -like 'world-*-pbr') -and $Quality -ge 1 -and $Effect -eq 'preset') {
            if (!($worldDraw.Line -match 'draw=concrete/concrete_floor_02 .*ibl=1 .*kind=world')) { throw 'Missing courtyard probe draw' }
        } elseif (($Pack -in 'stock','world-vtf' -or $Pack -like 'world-*-base') -and $worldDraw) { throw 'Unexpected world PBR draw' }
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
