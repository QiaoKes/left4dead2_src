#requires -Version 7.0
# Offline test inputs only. Mount a single returned BaseName with -vpk and run pbr.txt.
$ErrorActionPreference = 'Stop'
$pack = Join-Path $PSScriptRoot 'new-fixture-vpk.ps1'
$source = Join-Path $PSScriptRoot 'pbr'
& $pack -Name pbr-on -Source $source

# A 4x4 VTF 7.2, RGBA8888, one frame and one mip, no thumbnail.
# R=255 (unoccluded), G=51 (0.2), B=255 (metal). This should match pbr-metal
# despite the explicit nonmetal scalar in the VMT, testing ORM precedence.
function Write-FixtureOrm([string]$Path) {
    $bytes = [byte[]]::new(80 + 4 * 4 * 4)
    [Text.Encoding]::ASCII.GetBytes("VTF`0").CopyTo($bytes, 0)
    [BitConverter]::GetBytes(7).CopyTo($bytes, 4)
    [BitConverter]::GetBytes(2).CopyTo($bytes, 8)
    [BitConverter]::GetBytes(80).CopyTo($bytes, 12)
    $bytes[16] = $bytes[18] = 4
    [BitConverter]::GetBytes(0x300).CopyTo($bytes, 20) # NOMIP | NOLOD
    $bytes[24] = $bytes[56] = $bytes[63] = 1
    [BitConverter]::GetBytes([float]1).CopyTo($bytes, 48)
    [BitConverter]::GetBytes(-1).CopyTo($bytes, 57) # IMAGE_FORMAT_UNKNOWN
    for ($i = 80; $i -lt $bytes.Length; $i += 4) {
        ([byte[]](255, 51, 255, 255)).CopyTo($bytes, $i)
    }
    [IO.File]::WriteAllBytes($Path, $bytes)
}

$fixtures = [IO.Path]::GetFullPath("$PSScriptRoot/../../build/perf/fixtures")
foreach ($variant in 'metal', 'rough', 'missing', 'orm', 'normal') {
    $stage = Join-Path $fixtures ([IO.Path]::GetRandomFileName())
    try {
        foreach ($file in Get-ChildItem -LiteralPath $source -File -Filter '*.vmt' -Recurse) {
            $target = Join-Path $stage ([IO.Path]::GetRelativePath($source, $file.FullName))
            [void][IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($target))
            $vmt = [IO.File]::ReadAllText($file.FullName).Replace("`r", '')
            $vmt = switch ($variant) {
                'metal'   { $vmt.Replace('"$pbrmetallic" "0"', '"$pbrmetallic" "1"') }
                'rough'   { $vmt.Replace('"$pbrroughness" "0.2"', '"$pbrroughness" "0.9"') }
                { $_ -in 'missing', 'orm' } { $vmt.Replace('}', '    "$pbrorm" "test/pbr_fixture_orm"' + "`n}") }
                'normal'  { $vmt.Replace('}', '    "$pbrnormal" "effects/flat_normal"' + "`n}") }
            }
            [IO.File]::WriteAllText($target, $vmt)
        }
        if ($variant -eq 'orm') {
            [void][IO.Directory]::CreateDirectory("$stage/materials/test")
            Write-FixtureOrm "$stage/materials/test/pbr_fixture_orm.vtf"
        }
        & $pack -Name "pbr-$variant" -Source $stage
    } finally {
        if ([IO.Directory]::Exists($stage) -and [IO.Path]::GetDirectoryName([IO.Path]::GetFullPath($stage)) -eq $fixtures) {
            Remove-Item -LiteralPath $stage -Recurse -Force
        }
    }
}
