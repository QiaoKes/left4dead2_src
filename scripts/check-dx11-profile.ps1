#requires -Version 7.0
param([Parameter(Mandatory)][ValidatePattern('^[a-z0-9][a-z0-9-]{0,39}$')][string]$Run)
$ErrorActionPreference='Stop'
. "$PSScriptRoot/runtime-files.ps1"
if (Get-Process left4dead2 -ErrorAction SilentlyContinue) { throw 'Client already running' }
$out=[IO.Path]::GetFullPath("$PSScriptRoot/../build/perf/install-$Run")
$root=Get-RuntimeFixtureRoot $out
$mod="$root/left4dead2"
$files=(Get-Content -Raw "$out/install.json" | ConvertFrom-Json).files
$sentinels=Get-Content -Raw "$out/sentinels.json" | ConvertFrom-Json
Assert-RuntimeFiles $root $files $sentinels
$id='profile_'+[guid]::NewGuid().ToString('N').Substring(0,10)
$dir=(New-Item -ItemType Directory "$out/$id").FullName
$profile="$mod/cfg/dx11_quality.txt"
$scenario="$mod/testscripts/$id.txt"
if ((Test-Path $profile) -or (Test-Path $scenario)) { throw 'Use a fresh isolated fixture' }
Write-Output $dir
try {
    "Test_Wait 4`nquit" | Set-Content $scenario -Encoding ascii
    foreach ($test in @(
        @('default','','','0 pbr=0 ibl=0 gtao=0 ssgi=0 ssr=0 smaa=0'),
        @('saved','v1 311011','','3 pbr=1 ibl=1 gtao=0 ssgi=1 ssr=1 smaa=2'),
        @('saved-high','v1 211110','','2 pbr=1 ibl=1 gtao=1 ssgi=1 ssr=0 smaa=1'),
        @('saved-v2','v2 3110110','','3 pbr=1 ibl=1 gtao=0 ssgi=1 ssr=1 smaa=0'),
        @('switch','v1 311011','-dx11pbr 0','3 pbr=0 ibl=0 gtao=0 ssgi=1 ssr=0 smaa=2'),
        @('smaa','v2 3110110','-dx11smaa 1','3 pbr=1 ibl=1 gtao=0 ssgi=1 ssr=1 smaa=1'),
        @('preset','v2 3110112','-dx11quality 1','1 pbr=1 ibl=1 gtao=0 ssgi=0 ssr=0 smaa=0'),
        @('explicit-off','v2 3111112','-dx11quality 0','0 pbr=0 ibl=0 gtao=0 ssgi=0 ssr=0 smaa=0'),
        @('invalid','v1 301111','','0 pbr=0 ibl=0 gtao=0 ssgi=0 ssr=0 smaa=0'),
        @('invalid-smaa','v2 3110113','','0 pbr=0 ibl=0 gtao=0 ssgi=0 ssr=0 smaa=0')
    )) {
        $name,$value,$flags,$expected=$test
        if ($value) { [IO.File]::WriteAllText($profile,"$value`n") }
        $command="-game left4dead2 -localbaseline -insecure -windowed -w 1280 -h 720 -novid -nojoy -nomouse -nobreakpad -testscript $id.txt -perfbackground $flags"
        $command | Set-Content "$dir/$name.args"
        $p=Start-Process "$root/left4dead2.exe" -WorkingDirectory $out -WindowStyle Hidden -ArgumentList $command -PassThru -RedirectStandardOutput "$dir/$name.log" -RedirectStandardError "$dir/$name.err"
        $null=$p.Handle
        if (!$p.WaitForExit(60000)) { $p.Kill(); $p.WaitForExit(); throw "$name timeout" }
        if ($p.ExitCode -ne 0 -or !(Select-String -Path "$dir/$name.log" -SimpleMatch "DX11: quality=$expected" -Quiet)) { throw "$name quality mismatch" }
        if ($value -and [IO.File]::ReadAllText($profile) -cne "$value`n") { throw 'Launch rewrote saved settings' }
        if (!$value -and (Test-Path $profile)) { throw 'Unexpected default write' }
        Write-Output "$name verified"
    }
} finally {
    foreach ($file in $profile,$scenario) { if (Test-Path $file) { Remove-Item -LiteralPath $file } }
    Assert-RuntimeFiles $root $files $sentinels
}
