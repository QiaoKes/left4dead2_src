#requires -Version 7.0
# Build two private legacy packages. Keep the generated input outside the mounted tree.
function New-LegacyAddonFixtures([string]$OutDir, [string]$FixtureDir, [string]$RunName) {
    [void][IO.Directory]::CreateDirectory("$FixtureDir/addons/workshop")
    $packages = @{'workshop/123.vpk'='world-vtf'; 'manual.vpk'='world-material'}
    $hashes = @{}
    foreach ($name in $packages.Keys) {
        $variant = $packages[$name]
        $source = "$OutDir/$variant/materials/concrete"
        [void][IO.Directory]::CreateDirectory($source)
        & node "$PSScriptRoot/../tests/runtime/addon-texture.cjs" $source $variant
        if ($LASTEXITCODE) { throw 'Failed to generate legacy addon fixture' }
        $vpk = & "$PSScriptRoot/../tests/runtime/new-fixture-vpk.ps1" -Name "$RunName-$variant" -Source "$OutDir/$variant"
        $hashes[$name] = $vpk.SHA256
        [IO.File]::Copy($vpk.Path, "$FixtureDir/addons/$name")
        if ((Get-FileHash -LiteralPath "$FixtureDir/addons/$name").Hash -ne $hashes[$name]) { throw "Stale $name" }
    }
    return $hashes
}
