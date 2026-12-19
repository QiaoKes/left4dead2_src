param(
    [Parameter(Mandatory)][ValidatePattern('^[a-z0-9][a-z0-9-]{0,39}$')][string]$Run,
    [switch]$PrepareGame,
    [switch]$ChineseRoot,
    [string]$LegacyRoot,
    [string]$SoundPacks
)
$ErrorActionPreference = 'Stop'
. "$PSScriptRoot/runtime-files.ps1"
Add-Type -AssemblyName System.IO.Compression.FileSystem
. "$PSScriptRoot/build-profiles.ps1"
$stage = Join-Path "$PSScriptRoot/.." (Get-BuildProfile release).Directory
$options = @()
if ($ChineseRoot -and !$PrepareGame) { throw 'Chinese root requires -PrepareGame' }
if ($ChineseRoot) { $options += '--game-zh' }
elseif ($PrepareGame) { $options += '--game' }
if ($LegacyRoot) {
    if (!$PrepareGame) { throw 'Legacy DLL fixtures require -PrepareGame' }
    $options += (Resolve-Path -LiteralPath $LegacyRoot).ProviderPath
}
$out = & node "$PSScriptRoot/prepare-runtime.cjs" $Run @options
if ($LASTEXITCODE -ne 0) { throw 'Runtime preflight failed' }
$install = Get-Content -Raw -LiteralPath "$out/install.json" | ConvertFrom-Json
$files = $install.files
$stageRoot = [IO.Path]::GetFullPath($stage)
function Get-StagedSource([string]$RelativePath) {
    # The manifest is generated from the build tree, but keep the packager
    # defensive if a hand-edited install.json is supplied.  A path escape
    # must never make an arbitrary file part of the shipping ZIP.
    Assert-RuntimeDestination $RelativePath
    $relative = if ($RelativePath -ceq 'left4dead2_x64.exe') { 'launcher_install.exe' }
                else { Join-Path 'game' ($RelativePath.Replace('bin64/', 'bin/')) }
    $source = [IO.Path]::GetFullPath((Join-Path $stageRoot $relative))
    $prefix = $stageRoot.TrimEnd('\') + '\'
    if ($source -ne $stageRoot.TrimEnd('\') -and !$source.StartsWith($prefix, [StringComparison]::OrdinalIgnoreCase)) {
        throw "Runtime source escapes staging tree: $RelativePath"
    }
    if (![IO.File]::Exists($source)) { throw "Missing staged runtime file: $source" }
    $source
}
$zip = "$out/runtime.zip"
$archive = [IO.Compression.ZipFile]::Open($zip, 'Create')
try {
    foreach ($file in $files) {
        $source = Get-StagedSource $file.path
        [void][IO.Compression.ZipFileExtensions]::CreateEntryFromFile($archive, $source, $file.path, 'Fastest')
    }
    if ($SoundPacks) {
        . "$PSScriptRoot/soundpacks.ps1"
        $files += @(Add-ReleaseSoundPacks $archive $SoundPacks)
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
        $root = Get-RuntimeFixtureRoot $out
        $sentinels = Get-Content -Raw -LiteralPath "$out/sentinels.json" | ConvertFrom-Json
        $config = "$root/left4dead2/cfg/config.cfg"
        $configHash = if (Test-Path -LiteralPath $config) { (Get-FileHash -LiteralPath $config).Hash }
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
if ($SoundPacks) {
    $install.files = $files
    $install | ConvertTo-Json -Depth 6 | Set-Content -LiteralPath "$out/install.json" -Encoding utf8
}
(Get-FileHash -LiteralPath $zip).Hash | Set-Content "$zip.sha256" -Encoding ascii
Write-Output "$zip ($($files.Count) verified entries)"
