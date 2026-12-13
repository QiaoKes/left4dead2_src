#requires -Version 7.0
param(
    [Parameter(Mandatory)][ValidatePattern('^[a-z0-9][a-z0-9-]{0,39}$')][string]$Run,
    [Parameter(Mandatory)][ValidatePattern('^[a-z0-9][a-z0-9-]{0,35}$')][string]$Pack
)
$ErrorActionPreference = 'Stop'
. "$PSScriptRoot/runtime-files.ps1"
$perf = [IO.Path]::GetFullPath("$PSScriptRoot/../build/perf")
$out = "$perf/install-$Run"
$source = "$perf/c1-materials-$Pack"
if (!(Test-Path "$source/local/materials.kv")) { throw 'Build the offline C1 pack first.' }
& "$PSScriptRoot/package-runtime.ps1" -Run $Run -PrepareGame
$root = Get-RuntimeFixtureRoot $out
$local = "$root/enhanced/packs/local"
$manifest = (Get-Content -Raw "$source/sources.json" | ConvertFrom-Json).manifest
foreach ($map in 'c1m1_hotel','c1m2_streets','c1m3_mall','c1m4_atrium') {
    foreach ($item in "left4dead2/maps/$map.bsp","left4dead2/maps/$map.nav","update/maps/${map}_l_0.lmp") {
        if (!(Test-Path -LiteralPath "$root/$item" -PathType Leaf)) { throw "Missing $item" }
    }
}
foreach ($file in Get-ChildItem -LiteralPath "$source/local" -File) {
    if ($file.Name -cnotmatch '^(?:[a-f0-9]{64}\.dds|materials\.kv|report\.json)$') { throw "Unexpected file $file" }
    [IO.File]::Copy($file.FullName,"$local/$($file.Name)")
    $hash = (Get-FileHash -LiteralPath "$local/$($file.Name)").Hash
    if ($hash -ne (Get-FileHash -LiteralPath $file.FullName).Hash) { throw "Copy mismatch $file" }
    if ($file.Extension -eq '.dds' -and $file.BaseName -ne $hash) { throw "DDS mismatch $file" }
}
if ((Get-FileHash "$local/materials.kv").Hash -ne $manifest) { throw 'Unexpected C1 manifest' }
[void][IO.Directory]::CreateDirectory("$root/empty-packs")
[IO.File]::Copy("$source/sources.json","$out/sources.json")
[IO.File]::Copy("$PSScriptRoot/../tests/runtime/Play-C1.cmd","$out/Play-C1.cmd")
Write-Output "$out/Play-C1.cmd"
