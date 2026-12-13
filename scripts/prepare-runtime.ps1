# Copy only game data. Keep the installed game and its add-ons out of the test tree.
[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$Install,
    [ValidateSet('release','debug')][string]$Mode = 'release'
)
$ErrorActionPreference = 'Stop'
$source = (Resolve-Path -LiteralPath $Install).Path
$dest = (Resolve-Path -LiteralPath "$PSScriptRoot/../build/windows/x64/$Mode/game").Path
foreach ($file in 'left4dead2/gameinfo.txt','left4dead2/pak01_dir.vpk','left4dead2/maps/c1m1_hotel.bsp','bin/dxsupport.cfg') {
    if (!(Test-Path -LiteralPath "$source/$file" -PathType Leaf)) { throw "Missing $source/$file" }
}
if (!(Test-Path -LiteralPath "$dest/left4dead2/bin/client.dll") -or $dest -eq $source) {
    throw 'Build game_runtime first and keep it separate from the Steam installation.'
}
function Copy-GameData([string]$Directory, [string[]]$Patterns, [switch]$Recursive) {
    if (!(Test-Path -LiteralPath "$source/$Directory")) { return }
    $options = @('/XJ','/R:1','/W:1','/NFL','/NDL','/NJH','/NJS','/NP')
    if ($Recursive) { $options += '/S' }
    & robocopy "$source/$Directory" "$dest/$Directory" @Patterns @options /XF *.dll *.exe *.asi *.bat *.cmd *.ps1 *.lnk *.bak autoexec* config.cfg video.txt videodefaults.txt
    if ($LASTEXITCODE -ge 8) { throw "Copy failed for $Directory ($LASTEXITCODE)" }
}
Copy-GameData bin @('dxsupport.cfg','vidcfg.bin')
foreach ($folder in 'left4dead2','update','left4dead2_dlc3','left4dead2_dlc2','left4dead2_dlc1','hl2','platform') {
    Write-Host "Preparing $folder"
    Copy-GameData $folder @('pak01*.vpk','gameinfo.txt','steam.inf','maplist.txt','mapcycle.txt','missioncycle.txt','dxsupport_override.cfg','*.cache','*.rad')
    foreach ($sub in 'cfg','scripts','resource','shaders','materials','models','sound','scenes','expressions','gfx','reslists','media','vgui','friends','servers','steam') {
        Copy-GameData "$folder/$sub" @('*') -Recursive
    }
    Copy-GameData "$folder/maps" @('c1m1_hotel*','c1m2_streets*','c1m3_mall*','c1m4_atrium*') -Recursive
}
Set-Content -LiteralPath "$dest/steam_appid.txt" -Value '550' -Encoding ascii
Write-Host "Prepared $dest"
exit 0
