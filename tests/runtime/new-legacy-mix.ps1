#requires -Version 7.0
# Local format smoke sample. Stock assets stay in build/ and must not be distributed.
param([Parameter(Mandatory)][ValidatePattern('^[a-z0-9-]{1,25}$')][string]$Run)
$ErrorActionPreference='Stop'
$root=[IO.Path]::GetFullPath("$PSScriptRoot/../..")
$out=(New-Item -ItemType Directory "$root/build/test-results/legacy-$Run").FullName
$mod="$root/build/windows/x64/release/game/left4dead2"
$source=(New-Item -ItemType Directory "$out/content").FullName
@'
const fs=require('node:fs'), path=require('node:path');
const [root, mod, source]=process.argv.slice(2);
const {indexVpk}=require(path.join(root,'scripts/vpk-index.cjs'));
const keys=['particles/fire_fx.pcf','materials/vgui/s_panel_gambler.vtf',
    'materials/models/survivors/gambler/gambler_body.vmt'];
for(const model of ['models/survivors/survivor_gambler','models/w_models/weapons/w_pistol_a'])
    for(const ext of ['mdl','phy','vvd','dx90.vtx']) keys.push(model+'.'+ext);
const contents=new Map();
indexVpk(path.join(mod,'pak01_dir.vpk'),new Set(keys),contents);
for(const key of keys) {
    const file=path.join(source,key);
    fs.mkdirSync(path.dirname(file),{recursive:true});
    fs.writeFileSync(file,contents.get(key).data,{flag:'wx'});
}
'@ | & node - $root $mod $source
if ($LASTEXITCODE) { throw 'Stock fixture extraction failed' }
[void](New-Item -ItemType Directory "$source/maps")
foreach ($ext in 'bsp','nav') {
    Copy-Item -LiteralPath "$mod/maps/c1m1_hotel.$ext" -Destination "$source/maps"
}
. "$root/scripts/addon-fixtures.ps1"
$fixture="$out/mount"
$null=New-LegacyAddonFixtures $out $fixture $Run
$mix=& "$PSScriptRoot/new-fixture-vpk.ps1" -Name "$Run-content" -Source $source -LegacyAssets
Copy-Item -LiteralPath $mix.Path -Destination "$fixture/addons/content.vpk"
[IO.File]::WriteAllText("$fixture/addonlist.txt",'"AddonList" { "workshop\123.vpk" "1" "manual.vpk" "1" "content.vpk" "1" }')
& node "$root/scripts/audit-addon-state.cjs" --root $fixture --out "$out/manifest.json" | Out-Null
if ($LASTEXITCODE) { throw 'Fixture inventory failed' }
Write-Output $fixture
