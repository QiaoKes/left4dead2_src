param(
    [Parameter(Mandatory)][ValidatePattern('^[a-z0-9][a-z0-9-]{0,39}$')][string]$Run,
    [switch]$PrepareGame
)
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.IO.Compression.FileSystem
$stage = Join-Path $PSScriptRoot '../build/windows/x64/release'
$options = @()
if ($PrepareGame) { $options += '--game' }
$out = & node "$PSScriptRoot/prepare-runtime.cjs" $Run @options
if ($LASTEXITCODE -ne 0) { throw 'Runtime preflight failed' }
$files = (Get-Content -Raw -LiteralPath "$out/install.json" | ConvertFrom-Json).files
$zip = "$out/runtime.zip"
$archive = [IO.Compression.ZipFile]::Open($zip, 'Create')
try {
    foreach ($file in $files) {
        $source = if ($file.path -ceq 'left4dead2.exe') { "$stage/launcher_install.exe" }
                  else { "$stage/game/" + $file.path.Replace('bin64/', 'bin/') }
        [void][IO.Compression.ZipFileExtensions]::CreateEntryFromFile($archive, $source, $file.path, 'Fastest')
    }
} finally { $archive.Dispose() }
$archive = [IO.Compression.ZipFile]::OpenRead($zip)
try {
    $remaining = @{}
    foreach ($file in $files) { $remaining.Add($file.path, $file) }
    foreach ($entry in $archive.Entries) {
        $file = $remaining[$entry.FullName]
        if (!$file -or $file.path -cne $entry.FullName -or $entry.Length -ne $file.bytes) {
            throw "Unexpected ZIP entry $($entry.FullName)"
        }
        $stream = $entry.Open()
        try { $hash = (Get-FileHash -InputStream $stream -Algorithm SHA256).Hash }
        finally { $stream.Dispose() }
        if ($hash -ne $file.sha256) { throw "Corrupt ZIP entry $($file.path)" }
        $remaining.Remove($entry.FullName)
    }
    if ($remaining.Count) { throw "Missing ZIP entries $($remaining.Keys)" }
    if ($PrepareGame) {
        . "$PSScriptRoot/runtime-files.ps1"
        $root = "$out/Game Root"
        $sentinels = Get-Content -Raw -LiteralPath "$out/sentinels.json" | ConvertFrom-Json
        $config = "$root/left4dead2/cfg/config.cfg"
        $configHash = if (Test-Path -LiteralPath $config) { (Get-FileHash -LiteralPath $config).Hash }
        [IO.File]::WriteAllText("$root/left4dead2.exe", 'Inert original entry')
        foreach ($pass in 'install','upgrade') {
            foreach ($entry in $archive.Entries) {
                $target = "$root/$($entry.FullName)"
                [void][IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($target))
                [IO.Compression.ZipFileExtensions]::ExtractToFile($entry, $target, $true)
            }
            Assert-RuntimeFiles $root $files $sentinels
            if ($configHash -and (Get-FileHash -LiteralPath $config).Hash -ne $configHash) { throw 'Changed configuration' }
            if ($pass -eq 'install') {
                # Test the exact same gate used before starting the game. An
                # incomplete tree must never reach a modal launcher error.
                $client = 'left4dead2/bin64/client.dll'
                [IO.File]::Move("$root/$client", "$out/previous-client.dll")
                foreach ($kind in 'Missing','Changed') {
                    try {
                        Assert-RuntimeFiles $root $files $sentinels
                        throw 'Accepted incomplete installation'
                    } catch {
                        if ($_.Exception.Message -cne "$kind installed file $client") { throw }
                    }
                    if ($kind -eq 'Missing') { [IO.File]::WriteAllText("$root/$client", 'Outdated client') }
                }
            }
        }
        Write-Output 'Verified install, missing and corrupt client rejection, upgrade and preserved fixtures.'
    }
} finally { $archive.Dispose() }
(Get-FileHash -LiteralPath $zip).Hash | Set-Content "$zip.sha256" -Encoding ascii
Write-Output "$zip ($($files.Count) verified entries)"
