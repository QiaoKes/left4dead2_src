function Get-BuildProfile([string]$Name) {
    $name = $Name.ToLowerInvariant()
    if ($name -eq 'play') { $name = 'dev' }
    if ($name -notin 'dev','release','debug','performance','diagnostics','tests','tests-debug') {
        throw "Unknown build profile $name"
    }
    $mode = if ($name -in 'debug','tests-debug') { 'debug' } else { 'release' }
    $dir = "build/profiles/$name"
    $flags = [ordered]@{
        game = $true
        tests = $name -like 'tests*'
        sdk_checks = $name -like 'tests*'
        release_ltcg = $name -in 'release','diagnostics','performance','tests'
        dev_incremental = $name -eq 'dev'
        perf_symbols = $name -in 'performance','diagnostics'
        client_trace = $name -eq 'diagnostics'
        simulation_trace = $name -eq 'diagnostics'
        render_capture = $false
        perf_background = $false
        bone_probe = $false
        ccache = $true
    }
    $options = foreach ($item in $flags.GetEnumerator()) {
        "--$($item.Key)=" + $(if ($item.Value) { 'y' } else { 'n' })
    }
    [pscustomobject]@{Name=$name; Mode=$mode; Output=$dir; Flags=$flags
        Directory="$dir/windows/x64/$mode"; Options=$options}
}

function Resolve-BuildTools([string]$Xmake) {
    $tool = Get-Command $Xmake -CommandType Application -ErrorAction SilentlyContinue | Select-Object -First 1
    if (!$tool -and $Xmake -eq 'xmake') {
        $tool = Get-Command "$env:LOCALAPPDATA/l4d2-build/xmake/xmake/xmake.exe" -CommandType Application
    }
    if (!$tool) { throw "Cannot locate $Xmake" }
    $env:Path = "$(Split-Path $tool.Source);$env:Path"
    $candidates = @((Get-Command python.exe -All -ErrorAction SilentlyContinue).Source) +
        @("$env:USERPROFILE/.cache/codex-runtimes/codex-primary-runtime/dependencies/python/python.exe")
    foreach ($python in $candidates) {
        if (!$python -or $python -like '*\WindowsApps\*' -or !(Test-Path -LiteralPath $python)) { continue }
        & $python -c 'import sys,bz2; sys.exit(sys.version_info < (3,10))' 2>$null
        if (!$LASTEXITCODE) {
            $env:Path = "$(Split-Path $python);$env:Path"
            return $tool.Source
        }
    }
    throw 'Python 3.10+ with bz2 required on PATH'
}

function Assert-StageIdle([string]$Game, [bool]$Launching) {
    foreach ($p in Get-Process left4dead2,left4dead2_x64 -ErrorAction SilentlyContinue) {
        if ($Launching -or !$p.Path -or $p.Path -eq "$Game\left4dead2.exe") {
            throw "Close game PID $($p.Id) before deployment. No process was terminated."
        }
    }
}

function Start-VerifiedGame([string]$Game, $Files, [string]$Module) {
    Assert-StageIdle $Game $true
    $expected = @{}
    foreach ($row in $Files) {
        if ($row.path -match '\.(dll|exe)$') { $expected[[IO.Path]::GetFileName($row.path)] = $row }
    }
    $required = @('left4dead2.exe','launcher.dll','engine.dll','client.dll','shaderapidx11.dll','gameui.dll')
    if ($Module) { $required += "$Module.dll" }
    if ($expected.ContainsKey('client_tracy.dll')) { $required += 'client_tracy.dll' }
    $options = '-game left4dead2 -localbaseline -novid -windowed -noborder -w 2560 -h 1440 +fps_max 300'
    if ($Module -eq 'server') { $options += ' +map c1m1_hotel coop' }
    $p = Start-Process "$Game\left4dead2.exe" -WorkingDirectory $Game -PassThru -ArgumentList $options
    $timer = [Diagnostics.Stopwatch]::StartNew()
    do {
        Start-Sleep -Milliseconds 400
        $p.Refresh()
        if ($p.HasExited) { throw "Game exited before verification ($($p.ExitCode))" }
        $loaded = @{}
        foreach ($m in $p.Modules) {
            if ($expected.ContainsKey($m.ModuleName)) {
                $row = $expected[$m.ModuleName]
                $path = [IO.Path]::GetFullPath("$Game/" + $row.path.Replace('bin64/', 'bin/'))
                if ($path -ne $m.FileName) { throw "Unexpected loaded path: $($m.FileName)" }
                $loaded[$m.ModuleName] = $path
            }
        }
        $missing = @($required | Where-Object { !$loaded.ContainsKey($_) })
        if (!$missing.Count -and $p.MainWindowHandle) {
            foreach ($key in $loaded.Keys) {
                if ((Get-FileHash -LiteralPath $loaded[$key]).Hash -ne $expected[$key].sha256) {
                    throw "Loaded file mismatch: $key"
                }
            }
            Write-Host "Verified PID $($p.Id), $($loaded.Count) loaded files in $Game"
            return
        }
    } while ($timer.Elapsed.TotalSeconds -lt 90)
    throw "PID $($p.Id) startup unverified. Waiting for window or modules: $missing"
}

function Assert-BuildManifest($Plan, $Manifest, [string]$Invocation) {
    if ($Manifest.invocation -cne $Invocation -or $Manifest.mode -cne $Plan.Mode) {
        throw 'Stale runtime manifest or unexpected build mode'
    }
    foreach ($key in $Plan.Flags.Keys) {
        $actual = $Manifest.flags.$key
        if ($actual -isnot [bool] -or $actual -ne $Plan.Flags[$key]) {
            throw "Unexpected Xmake option $key for $($Plan.Name)"
        }
    }
}
