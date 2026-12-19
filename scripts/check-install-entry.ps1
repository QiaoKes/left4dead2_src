param([Parameter(Mandatory)][ValidatePattern('^[a-z0-9][a-z0-9-]{0,39}$')][string]$Run)
$ErrorActionPreference = 'Stop'
$out = [IO.Path]::GetFullPath("$PSScriptRoot/../build/perf/install-$Run")
. "$PSScriptRoot/runtime-files.ps1"
$root = Get-RuntimeFixtureRoot $out
$files = (Get-Content -Raw -LiteralPath "$out/install.json" | ConvertFrom-Json).files
$sentinels = Get-Content -Raw -LiteralPath "$out/sentinels.json" | ConvertFrom-Json
Assert-RuntimeFiles $root $files $sentinels
# Keep the source ASCII for Windows PowerShell 5.1. Build a separate Unicode
# fixture so even an interrupted check leaves the game installation intact.
$probe = Join-Path $out (([string][char]0x6e38) + [char]0x620f + ' Root')
if (Test-Path -LiteralPath $probe) { $probe += '-' + [Guid]::NewGuid().ToString('N') }
$entry = "$probe/left4dead2_x64.exe"
if (![Text.Encoding]::ASCII.GetString([IO.File]::ReadAllBytes("$root/left4dead2_x64.exe")).Contains("-checkinstall")) {
    throw 'Rebuild launcher_install with -checkinstall support'
}
function Copy-EntryFixture([string]$Relative) {
    if ($Relative -cne 'bin64/shaders/dx11_sm5.bin' -and
        $Relative -cnotmatch '^(left4dead2_x64[.]exe|(?:left4dead2/)?bin(?:64)?/[a-zA-Z0-9_]+[.]dll|dxgi[.]dll)$') {
        throw "Unexpected fixture path $Relative"
    }
    [void][IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName("$probe/$Relative"))
    [IO.File]::Copy("$root/$Relative", "$probe/$Relative")
}
function Test-EntryExit([int]$Expected, [string]$Label) {
    # PowerShell 5 Start-Process appends a space to the raw WinMain command
    # line. Pass the single literal argument unchanged on both PS5 and PS7.
    $start = New-Object Diagnostics.ProcessStartInfo
    $start.FileName = $entry
    $start.Arguments = '-checkinstall'
    $start.WorkingDirectory = $out
    $start.UseShellExecute = $false
    $start.WindowStyle = 'Hidden'
    $process = [Diagnostics.Process]::Start($start)
    if (!$process.WaitForExit(10000)) {
        $process.Kill()
        $process.WaitForExit()
        throw "$Label timed out"
    }
    if ($process.ExitCode -ne $Expected) { throw "$Label returned $($process.ExitCode), expected $Expected" }
    Write-Output "$Label returned $Expected"
}
foreach ($name in 'bin/launcher.dll','bin/engine.dll','left4dead2/bin/client.dll','left4dead2/bin/server.dll','dxgi.dll') {
    Copy-EntryFixture $name
}
$client = 'left4dead2/bin64/client.dll'
$engine = 'bin64/engine.dll'
foreach ($file in $files) {
    if ($file.path -cnotmatch '[.](exe|dll|bin)$') { continue }
    if ($file.path -ne $client -and $file.path -ne $engine) { Copy-EntryFixture $file.path }
}
Copy-EntryFixture $client
Test-EntryExit 126 'Missing x64 engine'
[IO.File]::Move("$probe/$client", "$probe/held-client.dll")
Copy-EntryFixture $engine
Test-EntryExit 126 'Missing x64 client'
[IO.File]::Move("$probe/held-client.dll", "$probe/$client")
Test-EntryExit 0 'Complete x64 installation'
Assert-RuntimeFiles $root $files $sentinels
