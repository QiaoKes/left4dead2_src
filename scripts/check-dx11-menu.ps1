#requires -Version 7.0
param(
    [Parameter(Mandatory)][ValidatePattern('^[a-z0-9][a-z0-9-]{0,39}$')][string]$Run,
    [ValidateSet(720,1440)][int]$Height=720
)
$Width=[int]($Height*16/9)
$ErrorActionPreference='Stop'
. "$PSScriptRoot/runtime-files.ps1"
if (Get-Process left4dead2 -ErrorAction SilentlyContinue) { throw 'Client already running' }
$out=[IO.Path]::GetFullPath("$PSScriptRoot/../build/perf/install-$Run")
$root=Get-RuntimeFixtureRoot $out
$mod="$root/left4dead2"
$files=(Get-Content -Raw "$out/install.json" | ConvertFrom-Json).files
$sentinels=Get-Content -Raw "$out/sentinels.json" | ConvertFrom-Json
Assert-RuntimeFiles $root $files $sentinels
foreach ($path in $mod,"$mod/cfg","$mod/testscripts") {
    if ([IO.File]::GetAttributes($path) -band [IO.FileAttributes]::ReparsePoint) { throw "Linked directory $path" }
}
$id='menu_'+[guid]::NewGuid().ToString('N').Substring(0,10)
$dir=(New-Item -ItemType Directory "$out/$id").FullName
$driver="$PSScriptRoot/../tests/runtime/dx11-menu.cjs"
$log="$mod/console.log"
$profile="$mod/cfg/dx11_quality.txt"
$scenario="$mod/testscripts/$id.txt"
if (Test-Path $scenario) { throw 'Scenario name collision' }
$command="-game left4dead2 -localbaseline -insecure -dx11menutest -windowed -noborder -w $Width -h $Height -novid -nojoy -nomouse -nobreakpad -testscript $id.txt -perfbackground -condebug +sv_lan 1"
$command | Set-Content "$dir/args.txt"
Get-FileHash "$out/runtime.zip",$driver,"$root/bin64/gameui.dll" | Export-Csv "$dir/hashes.csv"
Write-Output $dir
if (Test-Path $profile) { Move-Item -LiteralPath $profile -Destination "$dir/previous.txt" }
try {
    [IO.File]::WriteAllText($profile,'v1 211110'+[char]10)
    if (Test-Path $log) { Move-Item -LiteralPath $log -Destination "$dir/previous.log" }
    foreach ($phase in 'edit','restart') {
        $pass=(New-Item -ItemType Directory "$dir/$phase").FullName
        $plan=& node $driver $phase | ConvertFrom-Json
        if ($LASTEXITCODE -ne 0 -or !$plan.script) { throw 'Missing menu test plan' }
        $plan.script.Replace('SHOT_',"$($id)_") | Set-Content $scenario -Encoding ascii
        Copy-Item $scenario "$pass/scenario.txt"
        $p=$null
        try {
            $p=Start-Process "$root/left4dead2.exe" -WorkingDirectory $root -WindowStyle Hidden -ArgumentList $command -PassThru -RedirectStandardOutput "$pass/game.log" -RedirectStandardError "$pass/game.err"
            $null=$p.Handle
            $p.Id | Set-Content "$pass/pid.txt"
            if (!$p.WaitForExit(150000)) { throw 'Menu test timed out' }
            $p.ExitCode | Set-Content "$pass/exit.txt"
            if ($p.ExitCode -ne 0) { throw "Client exit $($p.ExitCode)" }
        } finally {
            if ($p -and !$p.HasExited) { $p.Kill(); $p.WaitForExit() }
            if (Test-Path $log) { Move-Item -LiteralPath $log -Destination "$pass/console.log" }
            if (Test-Path $profile) { Copy-Item $profile "$pass/profile.txt" }
            foreach ($shot in Get-ChildItem "$mod/screenshots/$($id)_*.jpg") {
                Move-Item -LiteralPath $shot.FullName -Destination "$pass/$($shot.Name.Substring($id.Length+1))"
            }
            Assert-RuntimeFiles $root $files $sentinels
        }
        & node $driver $phase $pass
        if ($LASTEXITCODE -ne 0) { throw "Menu evidence failed in $phase" }
        $expected=if ($phase -eq 'edit') { '2 pbr=1 ibl=1 gtao=1 ssgi=1 ssr=0 smaa=1' } else { '3 pbr=0 ibl=0 gtao=1 ssgi=1 ssr=0 smaa=0' }
        if (!(Select-String -LiteralPath "$pass/game.log" -Pattern "DX11: quality=$expected" -SimpleMatch -Quiet)) {
            throw "Renderer did not load expected quality in $phase"
        }
        foreach ($name in $plan.shots) {
            $bitmap=[Drawing.Bitmap]::new("$pass/$name.jpg")
            try {
                if ($bitmap.Width -ne $Width -or $bitmap.Height -ne $Height) { throw "Unexpected size for $name" }
            } finally { $bitmap.Dispose() }
        }
        Write-Output "$phase passed ($($plan.shots.Count) screenshots)"
    }
} finally {
    if (Test-Path $profile) { Remove-Item -LiteralPath $profile }
    if (Test-Path "$dir/previous.txt") { Move-Item -LiteralPath "$dir/previous.txt" -Destination $profile }
    if (Test-Path "$dir/previous.log") { Move-Item -LiteralPath "$dir/previous.log" -Destination $log }
    if (Test-Path $scenario) { Remove-Item -LiteralPath $scenario }
}
