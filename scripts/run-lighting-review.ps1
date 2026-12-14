#requires -Version 7.0
[CmdletBinding()]
param(
    [Parameter(Mandatory)][ValidatePattern('^[a-z0-9][a-z0-9-]{0,39}$')][string]$Run,
    [ValidateSet(0,3)][int[]]$Quality=@(0,3),
    [string]$Python='python',
    [switch]$CaptureOnly,
    [switch]$PlanOnly
)
$ErrorActionPreference='Stop'
$root=[IO.Path]::GetFullPath("$PSScriptRoot/..")
$driver="$PSScriptRoot/lighting-review.cjs"
$stage="$root/build/windows/x64/release/game"
$mod="$stage/left4dead2"
$cfg="$mod/cfg/config.cfg"
$log="$mod/console.log"
function Assert-IsolatedPath([string]$path) {
    $current=[IO.Path]::GetFullPath($path)
    while ($current -ne $root) {
        if (!$current.StartsWith("$root\",[StringComparison]::OrdinalIgnoreCase)) { throw "Outside workspace: $path" }
        if ((Test-Path -LiteralPath $current) -and ([IO.File]::GetAttributes($current) -band [IO.FileAttributes]::ReparsePoint)) {
            throw "Linked path: $current"
        }
        $current=[IO.Path]::GetDirectoryName($current)
    }
}

if (!$PlanOnly -and !$CaptureOnly -and 0 -in $Quality -and 3 -in $Quality) {
    & $Python -B -c "import numpy, PIL"
    if ($LASTEXITCODE) { throw 'Use -Python with a Python interpreter containing NumPy and Pillow.' }
}
foreach ($q in $Quality) {
    $id='lr_'+[guid]::NewGuid().ToString('N').Substring(0,10)
    $json=& node $driver plan $id $q
    if ($LASTEXITCODE) { throw 'Invalid capture plan.' }
    $batch=$json | ConvertFrom-Json
    if ($PlanOnly) { Write-Output $batch.scenario; continue }
    $out="$root/build/perf/lighting-review-$Run/q$q"
    $scriptPath="$mod/testscripts/$id.txt"
    $Maps=$batch.route
    $modules="$stage/bin/engine.dll","$stage/bin/shaderapidx11.dll","$stage/bin/materialsystem.dll",
             "$mod/bin/client.dll","$mod/bin/server.dll","$stage/bin/stdshader_dx9.dll"
    foreach ($path in $modules + @("$stage/left4dead2.exe","$mod/gameinfo.txt")) {
        Assert-IsolatedPath $path
        if (!(Test-Path -LiteralPath $path -PathType Leaf)) { throw "Missing staged file: $path" }
    }
    foreach ($path in $out,$cfg,$log,$scriptPath,"$mod/screenshots") { Assert-IsolatedPath $path }
    foreach ($map in $Maps) {
        foreach ($ext in 'bsp','nav') {
            $found=$false
            foreach ($folder in 'update','left4dead2_dlc3','left4dead2_dlc2','left4dead2_dlc1','left4dead2') {
                $path="$stage/$folder/maps/$map.$ext"
                Assert-IsolatedPath $path
                if (Test-Path -LiteralPath $path -PathType Leaf) { $found=$true; break }
            }
            if (!$found) { throw "Not staged: $map.$ext" }
        }
    }
    if (Get-Process left4dead2 -ErrorAction SilentlyContinue) { throw 'A game client is already running.' }
    if ((Test-Path -LiteralPath $out) -or (Test-Path -LiteralPath $scriptPath) -or
        (Get-ChildItem -LiteralPath "$mod/screenshots" -Filter "${id}_*.jpg")) { throw 'Use a fresh capture directory and ID.' }
    [void](New-Item -ItemType Directory -Path $out)

    $empty=(New-Item -ItemType Directory -Path "$out/empty").FullName
    foreach ($map in $Maps) { [void](New-Item -ItemType Directory -Path "$out/$map") }
    $test=if ($q) { ' -dx11test' } else { '' }
    $command="-game left4dead2 -localbaseline -insecure -windowed -noborder -w 1280 -h 720 -novid -nojoy -nomouse -nobreakpad -testscript $id.txt -condebug -perfbackground -dx11stats$test -dx11testnograin -dx11quality $q -dx11smaa 0 -pbrpackroot `"$empty`" +gpu_level 3 +gpu_mem_level 2 +mat_bumpmap 1 +mat_specular 1 +r_flashlightdepthtexture 1 +sv_lan 1"
    $command | Set-Content -LiteralPath "$out/args.txt"
    $batch.scenario | Set-Content -LiteralPath "$out/scenario.txt" -Encoding ascii
    Get-FileHash -LiteralPath $modules | Export-Csv "$out/hashes.csv"
    if (Test-Path -LiteralPath $cfg) { Copy-Item -LiteralPath $cfg -Destination "$out/before.cfg" }
    Write-Output "Evidence: $out"
    $p=$null
    if (Test-Path -LiteralPath $log) { Move-Item -LiteralPath $log -Destination "$out/previous.log" }
    try {
        Copy-Item -LiteralPath "$out/scenario.txt" -Destination $scriptPath
        $p=Start-Process "$stage/left4dead2.exe" -WindowStyle Hidden -WorkingDirectory $stage -ArgumentList $command -PassThru -RedirectStandardOutput "$out/game.log" -RedirectStandardError "$out/game.err"
        if (!$p.WaitForExit(360000)) { throw 'Lighting capture timed out.' }
        $p.ExitCode | Set-Content -LiteralPath "$out/exit.txt"
        if ($p.ExitCode) { throw "Client exit $($p.ExitCode)" }
    } finally {
        if ($p -and !$p.HasExited) { $p.Kill(); [void]$p.WaitForExit(5000) }
        if (Test-Path -LiteralPath "$out/before.cfg") { Copy-Item -LiteralPath "$out/before.cfg" -Destination $cfg -Force }
        elseif (Test-Path -LiteralPath $cfg) { Remove-Item -LiteralPath $cfg }
        if (Test-Path -LiteralPath $scriptPath) { Remove-Item -LiteralPath $scriptPath }
        if (Test-Path -LiteralPath $log) { Move-Item -LiteralPath $log -Destination "$out/console.log" }
        if (Test-Path -LiteralPath "$out/previous.log") { Move-Item -LiteralPath "$out/previous.log" -Destination $log }
        foreach ($map in $Maps) {
            foreach ($frame in $batch.frames) {
                $shot="$mod/screenshots/${id}_${map}_$frame.jpg"
                if (Test-Path -LiteralPath $shot) { Move-Item -LiteralPath $shot -Destination "$out/$map/$frame.jpg" }
            }
        }
    }
    Get-FileHash -LiteralPath $modules | Export-Csv "$out/after.csv"
    $report=& node $driver verify $id $q $out
    if ($LASTEXITCODE) { throw "Lighting capture validation failed: $out" }
    $report | Set-Content -LiteralPath "$out/review.json"
}

if (!$PlanOnly -and !$CaptureOnly -and 0 -in $Quality -and 3 -in $Quality) {
    $base="$root/build/perf/lighting-review-$Run"
    $dest="$root/build/test-results/lighting-$Run"
    Assert-IsolatedPath $dest
    & $Python "$PSScriptRoot/review-lighting.py" "$base/q0" "$base/q3" --out $dest
    if ($LASTEXITCODE) { throw "Lighting review failed ($LASTEXITCODE). See $base and $dest" }
}
