# Copy only game data. Keep the installed game and its add-ons out of the test tree.
[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$Install,
    [ValidateSet('release','debug')][string]$Mode = 'release',
    [ValidateSet('dev','debug','release','performance','diagnostics','tests','tests-debug')][string]$Profile='dev'
)
$ErrorActionPreference = 'Stop'
$source = (Resolve-Path -LiteralPath $Install).Path
. "$PSScriptRoot/build-profiles.ps1"
$plan = Get-BuildProfile $Profile
if ($Mode -ne $plan.Mode) { throw "Mode must match the profile" }
$dest = (Resolve-Path -LiteralPath "$PSScriptRoot/../$($plan.Directory)/game").Path
foreach ($file in 'left4dead2/gameinfo.txt','left4dead2/pak01_dir.vpk','left4dead2/maps/c1m1_hotel.bsp','bin/dxsupport.cfg') {
    if (!(Test-Path -LiteralPath "$source/$file" -PathType Leaf)) { throw "Missing $source/$file" }
}
if (!(Test-Path -LiteralPath "$dest/left4dead2/bin/client.dll") -or $dest -eq $source) {
    throw 'Build game_runtime first and keep it separate from the Steam installation.'
}
function Copy-GameData([string]$Directory, [string[]]$Patterns, [switch]$Recursive) {
    if (!(Test-Path -LiteralPath "$source/$Directory")) { return }
    # Never let robocopy update a hard-linked asset in another profile.
    $options = @('/XC','/XN','/XO','/XJ','/R:1','/W:1','/NFL','/NDL','/NJH','/NJS','/NP')
    if ($Recursive) { $options += '/S' }
    & robocopy "$source/$Directory" "$dest/$Directory" @Patterns @options /XF *.dll *.exe *.asi *.bat *.cmd *.ps1 *.lnk *.bak autoexec* config.cfg config_x64.cfg video.txt videodefaults.txt video_x64.txt videodefaults_x64.txt
    if ($LASTEXITCODE -ge 8) { throw "Copy failed for $Directory ($LASTEXITCODE)" }
}
Copy-GameData bin @('dxsupport.cfg','vidcfg.bin')
foreach ($folder in 'left4dead2','update','left4dead2_dlc3','left4dead2_dlc2','left4dead2_dlc1','hl2','platform') {
    Write-Host "Preparing $folder"
    Copy-GameData $folder @('pak01*.vpk','gameinfo.txt','steam.inf','maplist.txt','mapcycle.txt','missioncycle.txt','dxsupport_override.cfg','*.cache','*.rad')
    foreach ($sub in 'cfg','scripts','resource','shaders','materials','models','sound','scenes','expressions','gfx','reslists','media','vgui','friends','servers','steam') {
        Copy-GameData "$folder/$sub" @('*') -Recursive
    }
    Copy-GameData "$folder/maps" @('c*.bsp','c*.nav','c*.lmp','c*_exclude.lst') -Recursive
}
Set-Content -LiteralPath "$dest/steam_appid.txt" -Value '550' -Encoding ascii

# Let the engine create the complete VideoConfig on first use.
New-Item -ItemType Directory -Force "$dest/left4dead2/testscripts" | Out-Null
Write-Host "Prepared $dest"
