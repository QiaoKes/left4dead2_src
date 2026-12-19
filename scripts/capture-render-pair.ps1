#requires -Version 7.0
[CmdletBinding()]
param([ValidatePattern('^[a-z0-9_-]{1,36}$')][string]$Run=(Get-Date -Format yyyyMMdd-HHmmss),
      [ValidateRange(1,1000000)][int]$Start=30, [ValidateRange(1,120)][int]$Frames=2,
      [switch]$Inputs,
      [ValidatePattern('^[a-zA-Z0-9_./-]+$')][string]$Material,
      [ValidateSet('menu','installed_world','street_lighting','lighthouse_brick','effects_water','effects','dynamic_fx')][string]$Scene='menu',
      [switch]$Sweep,
      [ValidatePattern('^[a-z0-9_]+$')][string]$Shot,
      [switch]$High,
      [switch]$Dx11Only,
      [switch]$Gpu)
$ErrorActionPreference='Stop'
if ($Sweep -and ($Inputs -or $Frames -lt 3 -or
    !(($Scene -eq 'effects_water' -and $Shot -eq 'effects_water_shore') -or
      ($Scene -eq 'installed_world' -and $Shot -eq 'installed_world_floor')))) {
    throw 'Sweep needs a supported camera and 3 to 8 frames'
}
if ($Scene -eq 'dynamic_fx') {
    if ($Inputs -or ($Shot -and $Shot -ne 'dynamic_fx')) {throw 'Expected dynamic_fx sequence'}
    $Shot='dynamic_fx'
}
if ($Inputs -and ($Dx11Only -or $Gpu)) {throw 'Input recording requires DX9 alone'}
if (!$Inputs -and $Frames -gt 8) {throw 'Ordinary capture supports up to 8 frames'}
$root=Split-Path $PSScriptRoot
$stage=(Resolve-Path "$root/build/windows/x64/release/game").Path
$mod="$stage/left4dead2"
if (Get-Process left4dead2 -ErrorAction SilentlyContinue) {throw 'Client already running'}
if (Get-ChildItem -LiteralPath $stage -File | Where-Object Name -match '^(render-dx(9|11)\.jsonl|renderlab.*\.rdc)$') {throw 'Move earlier capture files out of staging first'}
$out=(New-Item -ItemType Directory "$root/build/test-results/pair-$Run").FullName
Write-Output $out
$id='pair_'+[guid]::NewGuid().ToString('N').Substring(0,12)
$scenario=if ($Scene -eq 'menu') {"Test_Wait 4`nTest_SendKey \r`nTest_Wait 2`njpeg main 100`nTest_WaitForCheckPoint screenshot`nTest_Wait 0.2`nquit`n"}
          else {Get-Content -Raw "$root/tests/runtime/$Scene.txt"}
if ($Scene -eq 'menu' -and $Inputs) {
    $scenario=$scenario.Replace('Test_SendKey', "mat_lab_capture_ready 1`nTest_RunFrame`nTest_RunFrame`nTest_SendKey")
}
if ($Scene -ne 'menu' -or $Shot) {
    if (!$Shot) { $Shot=if ($Scene -eq 'installed_world') {'installed_world_light'} elseif ($Scene -eq 'lighthouse_brick') {'brick'} else {'sign_west'} }
    $targets=[regex]::Matches($scenario,"(?m)^jpeg $Shot (?:100|[1-9][0-9]?)(?=\r?$)")
    if ($targets.Count -ne 1) {throw "Unknown shot $Shot"}
    $target=$targets[0].Value
    $motion=if ($Inputs) { "+left`nTest_Wait 0.15`n-left`n" + ("Test_RunFrame`n" * $Frames) } else { '' }
    # Keep screenshot readback outside the consecutive GPU capture window.
    if ($Gpu) { $motion = "Test_RunFrame`n" * ($Frames+2) }
    if ($Sweep) {
        $water=$Shot -eq 'effects_water_shore'
        $pitch=if ($water) {12} else {37}
        $yaw=if ($water) {270} else {115}
        $motion=($(
            for($i=1;$i -le $Frames;$i++){
                "setang_exact $pitch $($yaw+$i) 0"
                'getpos'
                "jpeg sweep_$i 100"
                'Test_RunFrame'
            }
        ) -join "`n") + "`nTest_RunFrame`nTest_RunFrame`n"
    }
    if ($Scene -eq 'dynamic_fx') {
        $motion=((1..$Frames | ForEach-Object {"jpeg fx_$_ 100`nTest_RunFrame"}) -join "`n") + "`nTest_RunFrame`n"
    }
    if ($Sweep -or $Scene -eq 'dynamic_fx') {
        $scenario=$scenario.Replace('sv_cheats 1',"sv_cheats 1`nhost_framerate 30`nmat_grain_scale_override 0`nmat_force_tonemap_scale 1")
    }
    $scenario=$scenario.Substring(0,$scenario.IndexOf($target)) + "mat_lab_capture_ready 1" + [char]10 + "Test_RunFrame" + [char]10 + $motion + $target + [char]10 +
              "Test_WaitForCheckPoint screenshot" + [char]10 + "Test_Wait 0.5" + [char]10 + "quit" + [char]10
}
$files='cfg/config_x64.cfg','cfg/video_x64.txt','console.log'
foreach($f in $files) {
    if(Test-Path "$mod/$f"){
        $entry=Get-Item -LiteralPath "$mod/$f"
        if ($entry.LinkType) {throw "Expected an independent file $entry"}
        Copy-Item -LiteralPath "$mod/$f" -Destination "$out/$(Split-Path $f -Leaf)"
    }
}
if ($High) {
    $preset=node "$PSScriptRoot/campaign-visual.cjs" highVideo "$out/video_x64.txt"
    if ($LASTEXITCODE) {throw 'Cannot prepare high preset'}
    [IO.File]::WriteAllBytes("$out/requested-video.txt",[Convert]::FromBase64String($preset))
}
Get-FileHash "$stage/bin/shaderapidx*.dll","$stage/bin/engine.dll","$stage/bin/stdshader_dx9.dll","$stage/bin/shaders/dx11_sm5.bin" | Export-Csv "$out/modules.csv"
$scenario | Set-Content "$out/scenario.txt" -Encoding ascii
$apis=if ($Inputs) { 'dx9' } elseif ($Dx11Only) { 'dx11' } else { 'dx9','dx11' }
foreach($api in $apis) {
    $dst=(New-Item -ItemType Directory "$out/$api").FullName
    $cmd="-game left4dead2 -localbaseline -insecure -windowed -w 960 -h 540 -novid -nojoy -nomouse -nobreakpad -testscript $id.txt -condebug -rendercapture -capturestart $Start -captureframes $Frames -capturedraws 4096 +sv_lan 1"
    # CL_GetCampaignStartupIndex otherwise chooses independently from the clock.
    if ($Scene -eq 'menu') { $cmd+=' -background 1' }
    if ($Inputs) { $cmd+=' -captureinputs' }
    if ($Shot -or $Inputs) { $cmd+=' -capturewait' }
    if ($Material) { $cmd+=" -capturematerial $Material" }
    if ($api -eq 'dx9') {$cmd+=' -shaderapi shaderapidx9.dll'} elseif($Gpu) {$cmd+=' -capturegpu'}
    $cmd | Set-Content "$dst/args.txt"
    $scriptPath="$mod/testscripts/$id.txt"
    try {
        if ($High) {Copy-Item "$out/requested-video.txt" "$mod/cfg/video_x64.txt" -Force}
        $scenario.Replace('jpeg ',"jpeg $($id)_") | Set-Content $scriptPath -Encoding ascii
        [IO.File]::WriteAllText("$mod/console.log",'')
        $p=Start-Process "$stage/left4dead2.exe" -WorkingDirectory $stage -WindowStyle Hidden -ArgumentList $cmd -PassThru -RedirectStandardOutput "$dst/game.log" -RedirectStandardError "$dst/game.err"
        if (!$p.WaitForExit(180000)) { $p.Kill(); $p.WaitForExit(); throw 'Timed out' }
        if ($p.ExitCode -ne 0) {throw "$api exit $($p.ExitCode)"}
    } finally {
        try {
            Copy-Item "$mod/console.log" "$dst/console.log"
            Get-ChildItem "$stage/render-$api.jsonl","$stage/renderlab*.rdc" -File -ErrorAction SilentlyContinue | Move-Item -Destination $dst
            foreach ($image in Get-ChildItem "$mod/screenshots/$($id)_*.jpg") {
                Move-Item -LiteralPath $image.FullName -Destination "$dst/$($image.Name.Substring($id.Length+1))"
            }
        } finally {
            foreach($f in $files) {
                $original="$out/$(Split-Path $f -Leaf)"
                if(Test-Path $original){Copy-Item -LiteralPath $original -Destination "$mod/$f" -Force}
                elseif (Test-Path -LiteralPath "$mod/$f") {Remove-Item -LiteralPath "$mod/$f"}
            }
            Remove-Item -LiteralPath $scriptPath -ErrorAction SilentlyContinue
        }
    }
    if (!(Select-String -SimpleMatch -Pattern "ShaderAPI: connected shaderapi$api.dll" -Path "$dst/game.log" -Quiet)) {throw 'Unexpected backend'}
    if (Select-String -SimpleMatch -Pattern 'Render capture: draw budget exceeded' -Path "$dst/game.log","$dst/console.log" -Quiet) {
        throw 'Incomplete capture. Narrow the material filter or reduce frame count.'
    }
    if ($Shot -and !(Test-Path "$dst/$Shot.jpg")) {throw "Missing camera shot $Shot"}
    if ($Scene -eq 'dynamic_fx') {
        if (!(Test-Path "$dst/before_burst.jpg") -or
            (Select-String -Path "$dst/console.log","$dst/game.log" -Pattern 'unknown particle system' -Quiet)) {
            throw "Invalid $api particle sequence"
        }
        foreach ($effect in 'PLUME','FLAME','BURST') {
            if (!(Select-String -Path "$dst/console.log" -Pattern "^\s*${effect}_READY true\s*$" -Quiet)) {
                throw "Missing $api $effect trigger"
            }
        }
    }
    if ($Sweep -or $Scene -eq 'dynamic_fx') {
        $prefix=if ($Sweep) {'sweep'} else {'fx'}
        foreach ($i in 1..$Frames) {
            if (!(Test-Path "$dst/${prefix}_$i.jpg")) {throw "Missing $api sequence image $i"}
        }
    }
    if (!(Get-Item "$dst/render-$api.jsonl").Length) {throw 'No draw trace'}
}
if ($Gpu -and @(Get-ChildItem "$out/dx11/*.rdc").Count -ne $Frames) {throw 'Incomplete GPU capture'}
if ($Dx11Only -or $Inputs) {return}
& python -B "$PSScriptRoot/compare-render-captures.py" "$out/dx9/render-dx9.jsonl" "$out/dx11/render-dx11.jsonl" --output "$out/diff.json"
if ($LASTEXITCODE -eq 2) {throw "Trace differences in $out/diff.json"}
if ($LASTEXITCODE) {throw 'Invalid traces'}
