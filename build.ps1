#requires -Version 7.0
[CmdletBinding()]
param(
    [Parameter(Position=0)][ValidateSet('play','dev','debug','release','performance','diagnostics','tests','tests-debug')]
    [string]$Profile='dev',
    [Parameter(Position=1)][ValidateSet('client','gameui','engine','server','materialsystem','shaderapidx11')]
    [string]$Module,
    [switch]$Run, [switch]$Package, [switch]$Refresh, [switch]$PrepareGame,
    [string]$PhysicsRepository, [string]$Install, [string]$Xmake='xmake', [string]$SoundPacks,
    [ValidateRange(1,128)][int]$Jobs=8
)
$ErrorActionPreference='Stop'
. "$PSScriptRoot/scripts/build-profiles.ps1"
$plan = Get-BuildProfile $Profile
if ($Profile -eq 'play') { $Run = $true }
if ($Package -and ($Profile -ne 'release' -or $Run -or $Module)) { throw 'Only release -Package can publish a ZIP' }
if ($plan.Flags.tests -and ($Run -or $Module)) { throw 'Tests runs the offline suites only' }
if ($SoundPacks) {
    if (!$Package) { throw 'Sound packs require release -Package' }
    . "$PSScriptRoot/scripts/soundpacks.ps1"
    $SoundPacks = (Resolve-Path -LiteralPath $SoundPacks).ProviderPath
    Assert-SoundPackHash $SoundPacks (Get-SoundPackPin)
}
function Invoke-BuildStep($Executable) {
    & $Executable @args
    if ($LASTEXITCODE) { throw "Failed ($LASTEXITCODE): $args" }
}
$oldPython=$env:L4D2_BUILD_PYTHON
$oldPath=$env:Path
$oldConfig=$env:XMAKE_CONFIGDIR
$oldId=$env:L4D2_BUILD_ID
$oldHit=$env:L4D2_CI_SM5_HIT
$lock=$null
Push-Location -LiteralPath $PSScriptRoot
try {
    $output = [IO.Path]::GetFullPath($plan.Directory)
    $game = Join-Path $output game
    $env:XMAKE_CONFIGDIR = [IO.Path]::GetFullPath($plan.Output)
    $env:L4D2_BUILD_ID = [guid]::NewGuid().ToString('N')
    if (!$Package -or $env:GITHUB_ACTIONS -ne 'true') { $env:L4D2_CI_SM5_HIT = $null }
    $xm = Resolve-BuildTools $Xmake
    $env:L4D2_BUILD_PYTHON=(Get-Command python.exe -CommandType Application | Select-Object -First 1).Source
    Assert-StageIdle $game $Run
    foreach ($leaf in 'bin/shaders','left4dead2/bin','left4dead2/cfg','left4dead2/sound/reborn') {
        for ($dir=[IO.Path]::GetFullPath("$game/$leaf"); $dir -and $dir -ne $PSScriptRoot; $dir=[IO.Path]::GetDirectoryName($dir)) {
            if ((Test-Path -LiteralPath $dir) -and ([IO.File]::GetAttributes($dir) -band [IO.FileAttributes]::ReparsePoint)) {
                throw "Refusing linked output: $dir"
            }
        }
    }
    [void][IO.Directory]::CreateDirectory($env:XMAKE_CONFIGDIR)
    $lock = [IO.File]::Open("$PSScriptRoot/build/profiles/build.lock",'OpenOrCreate','ReadWrite','None')
    [void][IO.Directory]::CreateDirectory($output)
    # An interrupted build must invalidate the previous capture/packaging receipt.
    @{state='building'; invocation=$env:L4D2_BUILD_ID} | ConvertTo-Json | Set-Content "$output/build-info.json"
    $stamp = "$PSScriptRoot/build/profiles/dependencies.txt"
    $inputs = 'scripts/prepare-build.ps1','scripts/prepare-video.ps1','src/ivp/prepare-physics.ps1','src/lib/prepare-win64.ps1'
    $signature = (Get-FileHash -LiteralPath $inputs -ErrorAction SilentlyContinue).Hash -join '-'
    if ($Refresh -or $PhysicsRepository -or !(Test-Path $stamp) -or (Get-Content $stamp -Raw).Trim() -ne $signature -or
        !(Test-Path src/lib/win64/bin/steam_api64.dll) -or !(Test-Path src/ivp/vendor/ivp/LICENSE)) {
        & ./scripts/prepare-build.ps1 -PhysicsRepository $PhysicsRepository
        ((Get-FileHash -LiteralPath $inputs).Hash -join '-') | Set-Content $stamp
    }
    if ($plan.Flags.client_trace -and !(Test-Path build/tools/tracy-0.12.2/public/TracyClient.cpp)) {
        throw 'Missing Tracy 0.12.2 sources. See docs/performance.md'
    }
    $options = $plan.Options
    Invoke-BuildStep $xm f -y -p windows -a x64 -m $plan.Mode -o $plan.Output @options
    if ($Package) {
        Invoke-BuildStep node --test tests/runtime/check-runtime-layout.test.cjs tests/runtime/build-profiles.test.cjs
        Invoke-BuildStep $xm build -j $Jobs launcher_install
    } elseif ($plan.Flags.tests) {
        Invoke-BuildStep $xm build -j $Jobs
        Invoke-BuildStep $xm test -v
        Invoke-BuildStep $env:L4D2_BUILD_PYTHON -B -m unittest discover -s tests/renderlab
        & ./scripts/check-analysis.ps1 -RenderLab -AfterXmakeTest
    } else {
        Invoke-BuildStep $xm build -j $Jobs game_runtime
    }
    $manifest = Get-Content "$output/runtime-layout.json" -Raw | ConvertFrom-Json
    Assert-BuildManifest $plan $manifest $env:L4D2_BUILD_ID
    Invoke-BuildStep node scripts/check-runtime-layout.cjs $plan.Name
    if ($Module) {
        $row = $manifest.files | Where-Object { [IO.Path]::GetFileName($_.path) -eq "$Module.dll" }
        if (!$row -or $row.sha256 -ne (Get-FileHash "$output/$Module.dll").Hash) { throw "Missing or stale $Module" }
        Write-Host "Verified $($row.path) $($row.sha256)"
    }
    $revision = git rev-parse HEAD
    if ($LASTEXITCODE) { throw 'Cannot identify build revision' }
    $dirty = [bool](git status --porcelain)
    if ($LASTEXITCODE) { throw 'Cannot check build working tree' }
    $metadata = [ordered]@{version=1; state='verified'; commit=$revision; dirty=$dirty
        profile=$plan.Name; mode=$plan.Mode; flags=$plan.Flags; invocation=$manifest.invocation; files=$manifest.files}
    $metadata | ConvertTo-Json -Depth 6 | Set-Content "$output/build-info.json"
    if ($Package) {
        $id = "pkg-$env:L4D2_BUILD_ID"
        & ./scripts/package-runtime.ps1 -Run $id -SoundPacks $SoundPacks
        if ($SoundPacks) { $metadata.soundpacks = Get-SoundPackPin }
        $folder = "build/perf/install-$id"
        $zip = "$folder/runtime.zip"
        $metadata.files = (Get-Content "$folder/install.json" -Raw | ConvertFrom-Json).files
        $metadata.sha256 = (Get-FileHash $zip).Hash
        if ($metadata.sha256 -ne (Get-Content "$zip.sha256" -Raw).Trim()) { throw 'ZIP digest mismatch' }
        [void][IO.Directory]::CreateDirectory("$PSScriptRoot/dist")
        Copy-Item $zip dist/left4dead2-x64.zip -Force
        Copy-Item "$zip.sha256" dist/left4dead2-x64.zip.sha256 -Force
        $metadata | ConvertTo-Json -Depth 6 | Set-Content dist/left4dead2-x64.build.json
        if ((Get-FileHash dist/left4dead2-x64.zip).Hash -ne $metadata.sha256) { throw 'Published bytes differ' }
        Write-Host "Verified dist/left4dead2-x64.zip $($metadata.sha256)"
    }
    if ($Install) {
        & ./scripts/prepare-runtime.ps1 -Install $Install -Mode $plan.Mode -Profile $plan.Name
    } elseif (($Run -or $PrepareGame) -and !(Test-Path "$game/steam_appid.txt")) {
        Invoke-BuildStep node scripts/seed-profile.cjs $plan.Name
    }
    Write-Host "Ready: $game"
    if ($Run) {
        foreach ($file in 'left4dead2/gameinfo.txt','left4dead2/pak01_dir.vpk','bin/dxsupport.cfg','steam_appid.txt') {
            if (!(Test-Path "$game/$file")) { throw "Missing $file. Prepare content with -Install." }
        }
        Start-VerifiedGame $game $manifest.files $Module
    }
} finally {
    if ($lock) { $lock.Dispose() }
    $env:L4D2_BUILD_PYTHON=$oldPython
    $env:Path=$oldPath
    $env:XMAKE_CONFIGDIR=$oldConfig
    $env:L4D2_BUILD_ID=$oldId
    $env:L4D2_CI_SM5_HIT=$oldHit
    Pop-Location
}
