#requires -Version 7.0
# One isolated client per batch. Map loading and spawn views do not prove campaign completion.
[CmdletBinding(DefaultParameterSetName='Route')]
param(
    [Parameter(Mandatory)][ValidatePattern('^[a-z0-9][a-z0-9-]{0,39}$')][string]$Run,
    [Parameter(ParameterSetName='Route',Mandatory)][ValidateNotNullOrEmpty()][string[]]$Maps,
    [Parameter(ParameterSetName='Route')][switch]$Quick,
    [ValidateRange(0,3)][int]$Quality=3,
    [ValidateSet(720,1440)][int]$Height=720,
    [switch]$PlanOnly,
    [Parameter(ParameterSetName='Smoke')][ValidateNotNullOrEmpty()][string]$Fixture,
    [Parameter(ParameterSetName='Smoke',Mandatory)][switch]$Smoke
)
$ErrorActionPreference='Stop'
$root=[IO.Path]::GetFullPath("$PSScriptRoot/..")
if ($Quick -and $Run -match '^(.+)-c[0-9]+$' -and (Test-Path -LiteralPath "$root/build/perf/campaign-$($Matches[1]).pause")) {
    throw "Paused before $Run. Completed campaigns are preserved."
}
$driver="$PSScriptRoot/campaign-visual.cjs"
$id='cv_'+[guid]::NewGuid().ToString('N').Substring(0,10)
if ($Fixture) {
    if (!$Smoke) { throw 'Fixture runs require -Smoke.' }
    $json=& node $driver fixture $id
} elseif ($Smoke) {
    $json=& node $driver smoke $id
} elseif ($Quick) {
    $json=& node $driver quick $id @Maps
} else {
    $json=& node $driver plan $id @Maps
}
if ($LASTEXITCODE) { throw 'Invalid campaign route.' }
$batch=$json | ConvertFrom-Json
$Maps=$batch.route
$width=[int]($Height*16/9)
$stage="$root/build/windows/x64/release/game"
$mod="$stage/left4dead2"
$out="$root/build/perf/campaign-visual-$Run"
$scriptPath="$mod/testscripts/$id.txt"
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
$source='-localbaseline'
if ($Fixture) {
    $Fixture=[IO.Path]::TrimEndingDirectorySeparator([IO.Path]::GetFullPath($Fixture,$root))
    $build=[IO.Path]::GetFullPath("$root/build")
    $gameDir=[IO.Path]::GetFullPath($stage)
    if (!$Fixture.StartsWith("$build\",[StringComparison]::OrdinalIgnoreCase) -or
        $Fixture -eq $gameDir -or $Fixture.StartsWith("$gameDir\",[StringComparison]::OrdinalIgnoreCase) -or
        $gameDir.StartsWith("$Fixture\",[StringComparison]::OrdinalIgnoreCase) -or $Fixture -match '["\r\n]') {
        throw 'Fixture must be an independent directory under build/.'
    }
    foreach ($path in $Fixture,"$Fixture/addonlist.txt","$Fixture/addons") { Assert-IsolatedPath $path }
    if (!(Test-Path -LiteralPath "$Fixture/addonlist.txt" -PathType Leaf) -or
        !(Test-Path -LiteralPath "$Fixture/addons" -PathType Container)) { throw 'Incomplete fixture.' }
    foreach ($entry in Get-ChildItem -LiteralPath "$Fixture/addons" -Recurse -Force) {
        if ($entry.Attributes -band [IO.FileAttributes]::ReparsePoint) { throw "Linked addon: $($entry.FullName)" }
    }
    $source='-readonlyaddons "'+$Fixture+'"'
}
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
if ($PlanOnly) { Write-Output $batch.scenario; return }
if (Get-Process left4dead2 -ErrorAction SilentlyContinue) { throw 'A game client is already running.' }
if ((Test-Path -LiteralPath $out) -or (Test-Path -LiteralPath $scriptPath) -or
    (Get-ChildItem -LiteralPath "$mod/screenshots" -Filter "${id}_*.jpg")) { throw 'Use a fresh capture directory and ID.' }
[void](New-Item -ItemType Directory -Path $out)
function Save-FixtureState([string]$name) {
    $snapshot=& node "$PSScriptRoot/audit-addon-state.cjs" --root $Fixture
    if ($LASTEXITCODE) { throw "Invalid addon inventory: $name" }
    $snapshot=$snapshot | ConvertFrom-Json
    if (!@($snapshot.entries | Where-Object enabled).Count) { throw 'No enabled fixture packages' }
    [ordered]@{root=$snapshot.root; pass=$snapshot.pass; entries=$snapshot.entries
        listSha256=(Get-FileHash -LiteralPath "$Fixture/addonlist.txt").Hash
        files=@($snapshot.files | Select-Object name,bytes,sha256)
    } | ConvertTo-Json -Depth 8 | Set-Content -LiteralPath "$out/$name.json"
    $snapshot | ConvertTo-Json -Depth 12 | Set-Content -LiteralPath "$out/$name-audit.json"
    return (Get-FileHash -LiteralPath "$out/$name.json").Hash
}
if ($Fixture) { $before=Save-FixtureState 'addons-before' }
$empty=(New-Item -ItemType Directory -Path "$out/empty").FullName
foreach ($map in $Maps) { [void](New-Item -ItemType Directory -Path "$out/$map") }
$aa=if ($Quick -and $Quality -eq 3) { 2 } else { 0 }
$command="-game left4dead2 $source -insecure -windowed -noborder -w $width -h $Height -novid -nojoy -nomouse -nobreakpad -testscript $id.txt -condebug -perfbackground -dx11stats -dx11quality $Quality -dx11smaa $aa -pbrpackroot `"$empty`" +sv_lan 1"
$command | Set-Content -LiteralPath "$out/args.txt"
$batch.scenario | Set-Content -LiteralPath "$out/scenario.txt" -Encoding ascii
Get-FileHash -LiteralPath $modules | Export-Csv "$out/hashes.csv"
if (Test-Path -LiteralPath $cfg) { Copy-Item -LiteralPath $cfg -Destination "$out/before.cfg" }
Write-Output "Evidence: $out"
$p=$null
$sampler=$null
if (Test-Path -LiteralPath $log) { Move-Item -LiteralPath $log -Destination "$out/previous.log" }
try {
    Copy-Item -LiteralPath "$out/scenario.txt" -Destination $scriptPath
    $p=Start-Process "$stage/left4dead2.exe" -WindowStyle Hidden -WorkingDirectory $stage -ArgumentList $command -PassThru -RedirectStandardOutput "$out/game.log" -RedirectStandardError "$out/game.err"
    if ($Fixture -or $Quick) {
        $p.Id | Set-Content -LiteralPath "$out/pid.txt" -Encoding ascii
        $samplingArgs="-NoProfile -NonInteractive -File `"$PSScriptRoot/sample-render-load.ps1`" -ProcessId $($p.Id) -OutputFile `"$out/load.csv`" -Samples 330"
        $sampler=Start-Process "$PSHOME/pwsh.exe" -ArgumentList $samplingArgs -WindowStyle Hidden -PassThru -RedirectStandardOutput "$out/sample.log" -RedirectStandardError "$out/sample.err"
    }
    if (!$p.WaitForExit(90000+120000*$Maps.Count)) { throw 'Campaign visual batch timed out.' }
    $p.ExitCode | Set-Content -LiteralPath "$out/exit.txt"
    if ($p.ExitCode) { throw "Client exit $($p.ExitCode)" }
    if ($Fixture -or $Quick) {
        if (!$sampler.WaitForExit(15000)) { throw 'Load sampler timed out after client exit.' }
        if ($sampler.ExitCode -or !(Test-Path -LiteralPath "$out/load.csv" -PathType Leaf)) { throw 'Load sampler failed. See sample.err.' }
        $samples=@(Import-Csv -LiteralPath "$out/load.csv")
        if (!$samples.Count -or @($samples | Where-Object { $_.ProcessId -ne [string]$p.Id }).Count) { throw 'Invalid sampler process identity.' }
    }
} finally {
    if ($p -and !$p.HasExited) { $p.Kill(); [void]$p.WaitForExit(5000) }
    if ($sampler -and !$sampler.HasExited) { $sampler.Kill(); [void]$sampler.WaitForExit(5000) }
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
    if ($Fixture -and (Save-FixtureState 'addons-after') -ne $before) { throw 'Addon inventory changed during capture.' }
}
Get-FileHash -LiteralPath $modules | Export-Csv "$out/after.csv"
if (Compare-Object (Get-Content "$out/hashes.csv") (Get-Content "$out/after.csv")) { throw 'Modules changed during capture.' }
$report=if ($Fixture) {
    & node $driver verifyFixture $out $id $Quality "${width}x$Height" $Fixture
} elseif ($Smoke) {
    & node $driver verifySmoke $out $id $Quality "${width}x$Height"
} elseif ($Quick) {
    & node $driver verifyQuick $out $id $Quality "${width}x$Height" @Maps
} else {
    & node $driver verify $out $id $Quality "${width}x$Height" @Maps
}
if ($LASTEXITCODE) { throw 'Campaign capture validation failed.' }
$report | Set-Content -LiteralPath "$out/report.json"
foreach ($result in ($report | ConvertFrom-Json).results) {
    $result | ConvertTo-Json -Depth 5 | Set-Content -LiteralPath "$out/$($result.map)/poses.json"
    if ($Smoke) { Write-Output "$($result.map) captured=$($result.captured)"; continue }
    Write-Output "$($result.map) movement=$($result.motionObserved) distance=$($result.distance) yaw=$($result.yaw)"
}
