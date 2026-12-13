#requires -Version 7.0
param(
    [Parameter(Mandatory)][ValidatePattern('^[a-z0-9][a-z0-9-]{0,39}$')][string]$Run,
    [ValidateSet('enhanced','stock')][string]$Variant='enhanced'
)
$ErrorActionPreference='Stop'
. "$PSScriptRoot/runtime-files.ps1"
if (Get-Process left4dead2 -ErrorAction SilentlyContinue) { throw 'Client already running' }
$out=[IO.Path]::GetFullPath("$PSScriptRoot/../build/perf/install-$Run")
$root=Get-RuntimeFixtureRoot $out
$mod="$root/left4dead2"
$files=(Get-Content -Raw "$out/install.json" | ConvertFrom-Json).files
$sentinels=Get-Content -Raw "$out/sentinels.json" | ConvertFrom-Json
Assert-RuntimeFiles $root $files $sentinels
$local="$root/enhanced/packs/local"
$manifest=(Get-Content -Raw "$out/sources.json" | ConvertFrom-Json).manifest
if ((Get-FileHash "$local/materials.kv").Hash -ne $manifest) { throw 'Changed preview pack' }
$pack=if ($Variant -eq 'stock') { "$root/empty-packs" } else { "$root/enhanced/packs" }
if (!(Test-Path "$root/empty-packs") -or (Get-ChildItem "$root/empty-packs" -Force)) { throw 'Invalid stock root' }
$id='c1_'+[guid]::NewGuid().ToString('N').Substring(0,10)
$dir=(New-Item -ItemType Directory "$out/$Variant-$id").FullName
$log="$mod/console.log"
$script="$mod/testscripts/$id.txt"
$source=Get-Content -Raw "$PSScriptRoot/../tests/runtime/c1quick.txt"
$shots=[regex]::Matches($source,'(?m)^jpeg (\w+) ')
$command="-game left4dead2 -localbaseline -insecure -windowed -noborder -w 1280 -h 720 -novid -nojoy -nomouse -nobreakpad -testscript $id.txt -condebug -perfbackground -dx11stats -dx11quality 3 -pbrpackroot `"$pack`" -tracevpk materials\concrete\concrete_floor_02.vtf +sv_lan 1"
$command | Set-Content "$dir/args.txt"
$source.Replace('jpeg ',"jpeg ${id}_") | Set-Content $script -Encoding ascii
Copy-Item $script "$dir/scenario.txt"
Get-FileHash "$out/runtime.zip","$local/materials.kv","$local/report.json","$dir/scenario.txt" | Export-Csv "$dir/hashes.csv"
Write-Output $dir
$p=$null
if (Test-Path $log) { Move-Item $log "$dir/previous.log" }
try {
    $p=Start-Process "$root/left4dead2.exe" -WorkingDirectory $root -WindowStyle Hidden -ArgumentList $command -PassThru -RedirectStandardOutput "$dir/game.log" -RedirectStandardError "$dir/game.err"
    $null=$p.Handle
    if (!$p.WaitForExit(360000)) { throw 'C1 timed out' }
    $p.ExitCode | Set-Content "$dir/exit.txt"
    if ($p.ExitCode -ne 0) { throw "Client exit $($p.ExitCode)" }
} finally {
    if ($p -and !$p.HasExited) { $p.Kill(); $p.WaitForExit() }
    if (Test-Path $log) { Move-Item $log "$dir/console.log" }
    if (Test-Path "$dir/previous.log") { Move-Item "$dir/previous.log" $log }
    Remove-Item -LiteralPath $script
    foreach ($shot in $shots) {
        $name=$shot.Groups[1].Value
        $file="$mod/screenshots/${id}_$name.jpg"
        if (Test-Path $file) { Move-Item $file "$dir/$name.jpg" }
    }
    Assert-RuntimeFiles $root $files $sentinels
}
if (!(Select-String -LiteralPath "$dir/game.log" -SimpleMatch -Pattern 'ShaderAPI: connected shaderapidx11.dll' -Quiet)) { throw 'Unexpected backend' }
if (!(Select-String -LiteralPath "$dir/game.log" -SimpleMatch -Pattern 'DX11: quality=3 pbr=1 ibl=1 gtao=1 ssgi=1 ssr=1' -Quiet)) { throw 'Unexpected effective DX11 settings' }
foreach ($shot in $shots) {
    if (!(Get-Item "$dir/$($shot.Groups[1].Value).jpg").Length) { throw 'Missing screenshot' }
}
$lines=Get-Content "$dir/console.log"
$aa=@($lines -match '^DX11_SMAA ')
if (!$aa.Count -or ($aa -cne 'DX11_SMAA mode=2 size=1280x720 passes=3')) {
    throw "Expected Ultra SMAA on every reported C1 output, saw $aa"
}
$markers=($lines -match '^(Map: |C1_)').Trim() -join ','
$expected=foreach ($map in 'c1m1_hotel','c1m2_streets','c1m3_mall','c1m4_atrium') { "Map: $map"; "C1_$map" }
if ($markers -cne (($expected + 'C1_QUICK_END') -join ',')) { throw "Unexpected sequence $markers" }
if ($lines -match 'AN ERROR HAS OCCURR?ED|column = \(\d+\) : error |DX11: cannot upload texture|^Unknown command: ') { throw 'Script or upload failure' }
if (!($lines -match '^VPK_SOURCE file=materials\\concrete\\concrete_floor_02.vtf winner=".*\\left4dead2\\pak01_dir.vpk"')) { throw 'Missing original concrete source' }
if ($Variant -eq 'stock') {
    if ($lines -match '^PBR_(PACK|DDS) ') { throw 'Unexpected enhancement' }
} else {
    node "$PSScriptRoot/c1-materials.cjs" --match $local "$dir/console.log" > "$dir/bindings.json"
    if ($LASTEXITCODE) { throw 'Material evidence failed' }
    $result=Get-Content -Raw "$dir/bindings.json" | ConvertFrom-Json
    Write-Output "$($result.selected) selected, $($result.drawn) drawn, $($result.uploads) uploads"
}
Write-Output "$Variant verified $($shots.Count) screenshots, four maps"
