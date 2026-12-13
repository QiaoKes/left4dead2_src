#requires -Version 7.0
param([ValidatePattern('^[a-z0-9][a-z0-9-]{0,39}$')][string]$Run='c1preview07', [switch]$Stock)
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
$pack=if ($Stock) { "$root/empty-packs" } else { "$root/enhanced/packs" }
if ($Stock -and (!(Test-Path -LiteralPath $pack -PathType Container) -or (Get-ChildItem -LiteralPath $pack -Force))) {
    throw 'Expected an empty stock root'
}
if ((Get-FileHash "$out/runtime.zip").Hash -ne (Get-Content -Raw "$out/runtime.zip.sha256").Trim()) { throw 'Changed runtime ZIP' }
if ($manifest -notin @('cbe684087a7e06aed22dcf51876733c605425785237e9c6a51380bc52cecdc30','7e657696c821fab6e72b987b62045a575b9162521f1cebba3b0bce5c1dfa32d7',
    'dd1762fb3338b04720749ab0de528e0f9f729de2f8a92dd82a8a6ca1f51e8d36')) { throw 'Expected a reviewed C1 tile pack' }
$id='tile_'+[guid]::NewGuid().ToString('N').Substring(0,10)
$dir=(New-Item -ItemType Directory "$out/$id").FullName
$(if ($Stock) { 'stock' } else { 'enhanced' }) | Set-Content "$dir/variant.txt"
$log="$mod/console.log"
$script="$mod/testscripts/$id.txt"
$source=Get-Content -Raw "$PSScriptRoot/../tests/runtime/c1_tile_route.txt"
$shots=[regex]::Matches($source,'(?m)^jpeg (\w+) ')
$command="-game left4dead2 -localbaseline -insecure -windowed -noborder -w 1280 -h 720 -novid -nojoy -nomouse -nobreakpad -testscript $id.txt -condebug -perfbackground -dx11stats -dx11quality 3 -pbrpackroot `"$pack`" -tracevpk materials\tile\tile_mall_floor00.vtf +sv_lan 1"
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
foreach ($shot in $shots) {
    if (!(Get-Item "$dir/$($shot.Groups[1].Value).jpg").Length) { throw 'Missing screenshot' }
}
$lines=Get-Content "$dir/console.log"
$aa=@($lines -match '^DX11_SMAA ')
if (!$aa.Count -or ($aa -cne 'DX11_SMAA mode=2 size=1280x720 passes=3')) {
    throw "Expected Ultra SMAA on every reported C1 output, saw $aa"
}
if ($lines -match 'AN ERROR HAS OCCURR?ED|column = \(\d+\) : error |DX11: cannot upload texture|^Unknown command: ') { throw 'Script or upload failure' }
$mode=if ($Stock) { '--stock' } else { $local }
node "$PSScriptRoot/c1-tile-route.cjs" $mode "$dir/console.log" > "$dir/route.json"
if ($LASTEXITCODE) { throw "Tile evidence incomplete, see $dir/route.json" }
$report=Get-Content -Raw "$dir/route.json" | ConvertFrom-Json
Write-Output "$($report.drawn) Patch draws, $($report.verified) bindings, $($shots.Count) screenshots"
