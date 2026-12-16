#requires -Version 7.0
# pwsh -File tests/runtime/new-fixture-vpk.ps1
# pwsh -File tests/runtime/new-fixture-vpk.ps1 -Name pbr -Source <folder containing materials/>
# Pass BaseName to -vpk. No installation or texture conversion is performed.
[CmdletBinding(DefaultParameterSetName = 'Logo')]
param(
    [Parameter(Mandatory, ParameterSetName = 'Custom')]
    [ValidatePattern('^[A-Za-z0-9_-]+$')][string]$Name = 'logo',
    [Parameter(Mandatory, ParameterSetName = 'Custom')][string]$Source,
    [Parameter(ParameterSetName = 'Custom')][switch]$LegacyAssets
)
$ErrorActionPreference = 'Stop'
if (-not ('FixtureVpkCrc' -as [type])) {
    Add-Type -TypeDefinition @'
using System.Runtime.InteropServices;
public static class FixtureVpkCrc {
    [DllImport("ntdll.dll", ExactSpelling = true)]
    public static extern uint RtlComputeCrc32(uint initial, byte[] data, uint length);
}
'@
}

if ($PSCmdlet.ParameterSetName -eq 'Logo') {
    $text = @'
UnlitGeneric
{
 "$basetexture" "vgui/maps/background01_exit_widescreen"
 "$translucent" "1"
}
'@
    $files = @([pscustomobject]@{ Extension = 'vmt'; Directory = 'materials/vgui'; Stem = 'left4dead2logo';
        Data = [Text.Encoding]::ASCII.GetBytes($text.Replace("`r", '') + "`n") })
} else {
    $root = (Get-Item -LiteralPath $Source).FullName
    $files = @(foreach ($file in Get-ChildItem -LiteralPath $root -File -Recurse) {
        $path = [IO.Path]::GetRelativePath($root, $file.FullName).Replace('\', '/').ToLowerInvariant()
        if ($path -cmatch '[^\x20-\x7e]') { throw "Expected ASCII resource path, got $path" }
        if ($path -notmatch '^(materials(?:/[^/]+)*)/([^/]+)\.(vmt|vtf)$' -and !($LegacyAssets -and (
            $path -match '^(models(?:/[^/]+)*)/([^/]+)\.(mdl|vvd|vtx|phy)$' -or
            $path -match '^(particles)/([^/]+)\.(pcf)$' -or
            $path -match '^(maps)/([^/]+)\.(bsp|nav)$'))) {
            throw "Unexpected fixture resource path: $path"
        }
        [pscustomobject]@{ Extension = $Matches[3]; Directory = $Matches[1]; Stem = $Matches[2];
            Data = [IO.File]::ReadAllBytes($file.FullName) }
    })
    if (!$files.Count) { throw "No materials found in $root" }
}

# VPK v1 stores the directory as extension -> directory -> stem, each list NUL-terminated.
$tree = [IO.BinaryWriter]::new([IO.MemoryStream]::new())
function Write-VpkString([string]$Value) {
    $tree.Write([Text.Encoding]::ASCII.GetBytes($Value))
    $tree.Write([byte]0)
}
$offset = 0L
$payload = foreach ($ext in $files | Group-Object Extension) {
    Write-VpkString $ext.Name
    foreach ($dir in $ext.Group | Group-Object Directory) {
        Write-VpkString $dir.Name
        foreach ($entry in $dir.Group | Sort-Object Stem) {
            Write-VpkString $entry.Stem
            $tree.Write([FixtureVpkCrc]::RtlComputeCrc32(0, $entry.Data, $entry.Data.Length))
            $tree.Write([uint16]0)       # No preload bytes.
            $tree.Write([uint16]0x7fff)  # Embedded data, relative to end of directory.
            $tree.Write([uint32]$offset)
            $tree.Write([uint32]$entry.Data.Length)
            $tree.Write([uint16]65535)
            $offset += $entry.Data.Length
            $entry
        }
        $tree.Write([byte]0)
    }
    $tree.Write([byte]0)
}
$tree.Write([byte]0)

$out = [IO.Path]::GetFullPath("$PSScriptRoot/../..")
foreach ($folder in 'build', 'perf', 'fixtures', $Name) {
    $out = Join-Path $out $folder
    if ([IO.Directory]::CreateDirectory($out).Attributes -band [IO.FileAttributes]::ReparsePoint) {
        throw "Refusing to write through a directory link at $out"
    }
}
$base = Join-Path $out 'pak01'
$target = "${base}_dir.vpk"
$temp = Join-Path $out ([IO.Path]::GetRandomFileName())
try {
    $writer = [IO.BinaryWriter]::new([IO.File]::Open($temp, [IO.FileMode]::CreateNew))
    try {
        $writer.Write([uint32]0x55aa1234)
        $writer.Write([uint32]1)
        $writer.Write([uint32]$tree.BaseStream.Length)
        $tree.BaseStream.WriteTo($writer.BaseStream)
        foreach ($entry in $payload) { $writer.Write($entry.Data) }
    } finally { $writer.Dispose() }
    [IO.File]::Move($temp, $target, $true)
} finally {
    $tree.Dispose()
    [IO.File]::Delete($temp)
}
[pscustomobject]@{ BaseName = $base; Path = $target; Files = $files.Count; SHA256 = (Get-FileHash -LiteralPath $target).Hash }
