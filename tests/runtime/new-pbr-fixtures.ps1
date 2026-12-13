#requires -Version 7.0
# Mount one BaseName with -vpk. Use pbr.txt for the two original targets,
# pbr_outdoor.txt for the bright probe, or pbr-coverage for the performance routes.
param(
    [ValidateSet('on', 'metal', 'rough', 'missing', 'orm', 'normal', 'coverage', 'gray')]
    [string[]]$Variants = @('on', 'metal', 'rough', 'missing', 'orm', 'normal', 'coverage', 'gray')
)
$ErrorActionPreference = 'Stop'
$pack = Join-Path $PSScriptRoot 'new-fixture-vpk.ps1'
$source = Join-Path $PSScriptRoot 'pbr/materials'

# A 4x4 VTF 7.2, RGBA8888, one frame and one mip, no thumbnail.
# R=255 (unoccluded), G=51 (0.2), B=255 (metal). This should match pbr-metal
# despite the explicit nonmetal scalar in the VMT, testing ORM precedence.
function Write-FixtureTexture([string]$Path, [byte[]]$Pixel) {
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
        $Pixel.CopyTo($bytes, $i)
    }
    [IO.File]::WriteAllBytes($Path, $bytes)
}

$fixtures = [IO.Path]::GetFullPath("$PSScriptRoot/../../build/perf/fixtures")
foreach ($variant in $Variants) {
    $stage = Join-Path $fixtures ([IO.Path]::GetRandomFileName())
    try {
        $roots = @($source)
        if ($variant -in 'coverage', 'gray') { $roots += Join-Path $PSScriptRoot 'pbr/coverage/materials' }
        foreach ($root in $roots) {
            foreach ($file in Get-ChildItem -LiteralPath $root -File -Filter '*.vmt' -Recurse) {
                $target = Join-Path "$stage/materials" ([IO.Path]::GetRelativePath($root, $file.FullName))
                [void][IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($target))
                if ([IO.File]::Exists($target)) { throw "Duplicate PBR fixture material $target" }
                if ($variant -in 'on', 'coverage') {
                    [IO.File]::Copy($file.FullName, $target)
                    continue
                }
                $vmt = [IO.File]::ReadAllText($file.FullName).Replace("`r", '')
                $vmt = switch ($variant) {
                    'metal'   { $vmt.Replace('"$pbrmetallic" "0"', '"$pbrmetallic" "1"') }
                    'rough'   { $vmt.Replace('"$pbrroughness" "0.2"', '"$pbrroughness" "0.9"') }
                    { $_ -in 'missing', 'orm' } { $vmt.Replace('}', '    "$pbrorm" "test/pbr_fixture_orm"' + "`n}") }
                    'normal'  { $vmt.Replace('}', '    "$pbrnormal" "effects/flat_normal"' + "`n}") }
                    'gray'    {
                        $vmt -replace '("\$pbrbasecolor"\s+)"[^"]+"', '$1"test/pbr_gray"' `
                             -replace '("\$pbrroughness"\s+)"[^"]+"', '$1"0.2"' `
                             -replace '("\$pbrmetallic"\s+)"[^"]+"', '$1"1"'
                    }
                }
                [IO.File]::WriteAllText($target, $vmt)
            }
        }
        if ($variant -eq 'orm') {
            [void][IO.Directory]::CreateDirectory("$stage/materials/test")
            Write-FixtureTexture "$stage/materials/test/pbr_fixture_orm.vtf" (255, 51, 255, 255)
        }
        if ($variant -eq 'gray') {
            [void][IO.Directory]::CreateDirectory("$stage/materials/test")
            # sRGB 188 decodes to 0.503 linear F0 for a pure metal.
            Write-FixtureTexture "$stage/materials/test/pbr_gray.vtf" (188, 188, 188, 255)
        }
        & $pack -Name "pbr-$variant" -Source $stage
    } finally {
        if ([IO.Directory]::Exists($stage) -and [IO.Path]::GetDirectoryName([IO.Path]::GetFullPath($stage)) -eq $fixtures) {
            Remove-Item -LiteralPath $stage -Recurse -Force
        }
    }
}
