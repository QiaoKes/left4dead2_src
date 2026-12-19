param([string]$PhysicsRepository)
$ErrorActionPreference = "Stop"
if (!(Test-Path -LiteralPath 'src/lib/prepare-win64.ps1')) {
    $oldSkip = $env:GIT_LFS_SKIP_SMUDGE
    try {
        $env:GIT_LFS_SKIP_SMUDGE = '1'
        & git submodule update --init -- src/lib
        if ($LASTEXITCODE -ne 0) { throw 'Cannot initialize src/lib.' }
    } finally {
        $env:GIT_LFS_SKIP_SMUDGE = $oldSkip
    }
}
& ./src/lib/prepare-win64.ps1
& ./scripts/prepare-video.ps1
& ./src/ivp/prepare-physics.ps1 -Repository $PhysicsRepository
