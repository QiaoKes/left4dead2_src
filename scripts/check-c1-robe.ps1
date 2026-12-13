#requires -Version 7.0
# Independent hotel framing study. Keep map particles and automatic exposure enabled.
param(
    [Parameter(Mandatory)][ValidatePattern('^[a-z0-9][a-z0-9-]{0,39}$')][string]$Run,
    [ValidateSet('enhanced','stock','scalar','dielectric','cloth')][string]$Variant='enhanced',
    [switch]$CheckOnly
)
$ErrorActionPreference='Stop'
. "$PSScriptRoot/runtime-files.ps1"
$out=[IO.Path]::GetFullPath("$PSScriptRoot/../build/perf/install-$Run")
$root=Get-RuntimeFixtureRoot $out
$mod="$root/left4dead2"
$files=(Get-Content -Raw "$out/install.json" | ConvertFrom-Json).files
$sentinels=Get-Content -Raw "$out/sentinels.json" | ConvertFrom-Json
Assert-RuntimeFiles $root $files $sentinels
if ((Get-FileHash "$mod/maps/c1m1_hotel.bsp").Hash -ne 'a3a9053692a1aa45787dfd25de9bce8144c7dde76681994402070710d1337172') {
    throw 'Unreviewed hotel geometry'
}
$local="$root/enhanced/packs/local"
if ((Get-FileHash "$local/materials.kv").Hash -ne (Get-Content -Raw "$out/sources.json" | ConvertFrom-Json).manifest) {
    throw 'Changed preview pack'
}
$zip=(Get-FileHash "$out/runtime.zip").Hash
if ($zip -ne (Get-Content -Raw "$out/runtime.zip.sha256").Trim()) { throw 'Changed runtime ZIP' }
$pack=if ($Variant -eq 'stock') { "$root/empty-packs" } else { "$root/enhanced/packs" }
if ($Variant -eq 'stock' -and (Get-ChildItem -LiteralPath $pack -Force)) { throw 'Expected empty stock root' }

# Eye coordinates, pitch and yaw. getpos reports 62 units above setpos_exact.
$views=[ordered]@{
    north  = @(1868,7600,2710,0,90,0)
    angle  = @(1844,7610,2710,0,69,0)
    middle = @(1868,6960,2709,0,90,0)
    shoulder = @(1868,6960,2709,-14,94,0)
    hem = @(1868,6960,2709,11,94,0)
    west   = @(1584,5763,2711,0,0,0)
}
$id='robe_'+[guid]::NewGuid().ToString('N').Substring(0,10)
$shots=[ordered]@{}
$scenario=@(
    'Test_Wait 6','Test_SendKey \r','Test_Wait 2','map c1m1_hotel coop',
    'Test_WaitForCheckPoint FinishedMapLoad once','Test_Wait 4','sv_cheats 1','unpause',
    'Test_Wait 18','director_stop','sb_stop 1','god 1','noclip','cl_drawhud 0','r_drawviewmodel 0','Test_Wait 1'
    foreach ($view in $views.Keys) {
        $x,$y,$z,$pitch,$yaw,$roll=$views[$view]
        "setpos_exact $x $y $($z-62)"
        "setang_exact $pitch $yaw $roll"
        'Test_Wait 3'
        foreach ($repeat in 'a','b') {
            $name="${view}_$repeat"
            $shots[$name]=$views[$view]
            'getpos'
            "jpeg ${id}_$name 100"
            'Test_Wait 1'
        }
    }
    'echo ROBE_CAMERA_END','disconnect','Test_Wait 1','quit'
)
if ($CheckOnly) { $scenario; return }
if (Get-Process left4dead2 -ErrorAction SilentlyContinue) { throw 'Client already running' }
$dir=(New-Item -ItemType Directory "$out/$Variant-$id").FullName
$control=$Variant -in 'scalar','dielectric','cloth'
if ($control) {
    $pack=(New-Item -ItemType Directory "$dir/packs").FullName
    node "$PSScriptRoot/c1-robe.cjs" $local "$pack/local" $Variant
    if ($LASTEXITCODE) { throw 'Failed to prepare robe control' }
    Get-FileHash "$pack/local/materials.kv","$pack/local/report.json" | Export-Csv "$dir/control.csv"
}
$log="$mod/console.log"
$script="$mod/testscripts/$id.txt"
$cfg="$mod/cfg/config.cfg"
$command="-game left4dead2 -localbaseline -insecure -windowed -noborder -w 1280 -h 720 -novid -nojoy -nomouse -nobreakpad -testscript $id.txt -condebug -perfbackground -dx11stats -dx11quality 3 -pbrpackroot `"$pack`" -tracevpk materials\models\props_downtown\hanging_robe.vmt +sv_lan 1"
$command | Set-Content "$dir/args.txt"
$scenario | Set-Content "$dir/scenario.txt" -Encoding ascii
Get-FileHash "$out/runtime.zip","$local/materials.kv","$dir/scenario.txt","$mod/maps/c1m1_hotel.bsp" | Export-Csv "$dir/hashes.csv"
Write-Output $dir
$p=$null
if (Test-Path $cfg) { Copy-Item $cfg "$dir/before.cfg" }
if (Test-Path $log) { Move-Item $log "$dir/previous.log" }
try {
    Copy-Item "$dir/scenario.txt" $script
    $p=Start-Process "$root/left4dead2.exe" -WorkingDirectory $root -WindowStyle Hidden -ArgumentList $command -PassThru -RedirectStandardOutput "$dir/game.log" -RedirectStandardError "$dir/game.err"
    $null=$p.Handle
    if (!$p.WaitForExit(180000)) { throw 'Hotel framing timed out' }
    $p.ExitCode | Set-Content "$dir/exit.txt"
    if ($p.ExitCode -ne 0) { throw "Client exit $($p.ExitCode)" }
} finally {
    if ($p -and !$p.HasExited) { $p.Kill(); $p.WaitForExit() }
    if (Test-Path "$dir/before.cfg") { Copy-Item "$dir/before.cfg" $cfg -Force }
    if (Test-Path $script) { Remove-Item -LiteralPath $script }
    if (Test-Path $log) { Move-Item $log "$dir/console.log" }
    if (Test-Path "$dir/previous.log") { Move-Item "$dir/previous.log" $log }
    foreach ($name in $shots.Keys) {
        $file="$mod/screenshots/${id}_$name.jpg"
        if (Test-Path $file) { Move-Item $file "$dir/$name.jpg" }
    }
    Assert-RuntimeFiles $root $files $sentinels
}
$game=Get-Content "$dir/game.log"
if (!($game -match 'ShaderAPI: connected shaderapidx11\.dll') -or !($game -match 'DX11: quality=3 pbr=1 ibl=1 gtao=1 ssgi=1 ssr=1')) { throw 'Unexpected backend or preset' }
$lines=Get-Content "$dir/console.log"
if ((($lines -match '^(Map: |ROBE_CAMERA_)').Trim() -join ',') -cne 'Map: c1m1_hotel,ROBE_CAMERA_END') { throw 'Incomplete hotel route' }
if ($lines -match 'AN ERROR HAS OCCURR?ED|column = \(\d+\) : error |DX11: cannot upload texture|^Unknown command: ') { throw 'Script or upload failure' }
$aa=@($lines -match '^DX11_SMAA ')
if (!$aa.Count -or ($aa -cne 'DX11_SMAA mode=2 size=1280x720 passes=3')) { throw 'Expected SMAA Ultra' }
if ($Variant -eq 'stock') {
    if ($lines -match '^PBR_(PACK|DDS) ') { throw 'Unexpected enhancement' }
} elseif ($control) {
    $report=node "$PSScriptRoot/remix-evidence.cjs" "$pack/local" "$dir/console.log" | ConvertFrom-Json
    if ($LASTEXITCODE -or $report.drawn -ne 1 -or $report.uploads -ne 0 -or
        $report.rows[0].ibl -notcontains 1 -or ($lines -match '^PBR_DDS ')) { throw 'Unexpected robe control' }
} else {
    $parameters=if ((Get-FileHash "$local/materials.kv").Hash -eq 'cbe684087a7e06aed22dcf51876733c605425785237e9c6a51380bc52cecdc30') {
        'roughness=0.720 metallic=0.000'
    } else { 'roughness=0.355 metallic=0.215' }
    if (!($lines -match '^PBR_PACK material=models/props_downtown/hanging_robe root=.+ digest=crc32:dc882bb2$') -or
        !($lines -match ('^DX11_PBR draw=models/props_downtown/hanging_robe ' + [regex]::Escape($parameters) + ' normal=0 orm=0 ibl=1 .* kind=model$'))) {
        throw 'Missing expected hanging robe binding or draw'
    }
}
$poses=@($lines -match '^setpos .*;setang ')
if ($poses.Count -ne $shots.Count) { throw 'Incomplete camera sequence' }
$i=0
foreach ($name in $shots.Keys) {
    if (!(Get-Item "$dir/$name.jpg").Length) { throw "Missing $name" }
    $pose=$poses[$i++] -replace '^setpos |;setang ',' '
    $actual=[double[]]($pose.Trim() -split '\s+')
    if ($actual.Count -ne 6) { throw "Invalid pose for $name" }
    foreach ($j in 0..5) {
        if (![double]::IsFinite($actual[$j]) -or [Math]::Abs($actual[$j]-$shots[$name][$j]) -gt 0.1) { throw "Pose drift at $name" }
    }
}
Write-Output 'Captured all views. Inspect both frames per view for smoke, clipping and flashlight coverage.'
