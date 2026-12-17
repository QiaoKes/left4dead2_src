# Use the same immutable IVP and VPhysics trees for local and remote builds.
param([string]$Repository)
$ErrorActionPreference = 'Stop'
$revision = '24f62787776a038b0f97eaa0375be46762b2bd2a'
$destination = Join-Path $PSScriptRoot 'vendor'
# WOA d7c62f7: C++17 evaluates the RHS before the destination subscript.
function Repair-PhysicsVector([string]$Root) {
    $file = Join-Path $Root 'ivp/ivp_utility/ivu_vector.hxx'
    $encoding = [Text.Encoding]::Latin1
    $text = [IO.File]::ReadAllText($file, $encoding)
    $before = 'elems[j] = elems[--j];'
    $after = 'elems[j] = elems[j - 1]; --j;'
    if ($text.Contains($after)) { return }
    if (!$text.Contains($before)) { throw "Unexpected IVP vector source in $file" }
    [IO.File]::WriteAllText($file, $text.Replace($before, $after), $encoding)
}
$marker = Join-Path $destination '.revision'
if ((Test-Path -LiteralPath $marker) -and (Get-Content -LiteralPath $marker -Raw).Trim() -eq $revision -and
    (Test-Path -LiteralPath "$destination/ivp/LICENSE") -and
    (Test-Path -LiteralPath "$destination/ivp/thirdpartylegalnotices.txt") -and
    (Test-Path -LiteralPath "$destination/vphysics/main.cpp")) {
    Repair-PhysicsVector $destination
    Write-Host "Physics sources ready at $revision"
    return
}
if (Test-Path -LiteralPath $destination) {
    throw "Incomplete or different physics sources at $destination. Move this directory aside and retry."
}
if (!$Repository) {
    $Repository = 'https://github.com/stephen-cusi/left4dead2_src.git'
    $neighbor = Join-Path $PSScriptRoot '../../../left4dead2_src_woa'
    if (Test-Path -LiteralPath "$neighbor/.git") {
        & git -C $neighbor cat-file -e "${revision}^{commit}" 2>$null
        if ($LASTEXITCODE -eq 0) { $Repository = $neighbor }
    }
}
function Invoke-PhysicsGit {
    & git @args
    if ($LASTEXITCODE -ne 0) { throw "git failed ($LASTEXITCODE)" }
}

$temporary = Join-Path $PSScriptRoot ".prepare-$([guid]::NewGuid())"
New-Item -ItemType Directory -Path $temporary | Out-Null
try {
    if (Test-Path -LiteralPath $Repository -PathType Container) {
        $checkout = (Resolve-Path -LiteralPath $Repository).Path
    } else {
        $checkout = Join-Path $temporary 'checkout'
        Invoke-PhysicsGit init --quiet $checkout
        Invoke-PhysicsGit -C $checkout remote add origin $Repository
        # A shallow fetch also works on Git for Windows versions where archive
        # cannot retrieve missing blobs from a partial clone.
        Invoke-PhysicsGit -C $checkout fetch --depth=1 --no-tags origin $revision
    }
    $archive = Join-Path $temporary 'sources.tar'
    $staging = Join-Path $temporary 'vendor'
    Invoke-PhysicsGit -C $checkout archive --format=tar "--output=$archive" "${revision}:src" ivp vphysics
    New-Item -ItemType Directory -Path $staging | Out-Null
    & tar.exe -xf $archive -C $staging
    if ($LASTEXITCODE -ne 0) { throw 'Failed to extract physics sources' }
    Repair-PhysicsVector $staging
    Set-Content -LiteralPath "$staging/.revision" -Value $revision -Encoding ASCII
    Move-Item -LiteralPath $staging -Destination $destination
} finally {
    if ((Split-Path -Parent $temporary) -eq $PSScriptRoot -and (Split-Path -Leaf $temporary) -like '.prepare-*') {
        Remove-Item -LiteralPath $temporary -Recurse -Force
    }
}
Write-Host "Physics sources ready at $revision"
