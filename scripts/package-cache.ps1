param([Parameter(Mandatory)][ValidateSet('save','restore')][string]$Mode)
$ErrorActionPreference = 'Stop'
$archives = @{
    cpp  = @{ key = 'cpp'; paths = @('build/profiles/release/.build_cache') }
    deps = @{ key = $env:DEPS_KEY; paths = @('build/ci-packages','build/ci-downloads','src/lib/win64','src/ivp/vendor') }
    sm5  = @{ key = $env:SM5_KEY; paths = @('build/profiles/release/windows/x64/release/shaders/dx11_sm5.bin') }
}
if (!$env:RUNNER_TEMP -or !$env:DEPS_KEY -or !$env:SM5_KEY) { throw 'Missing CI cache settings' }
$folder = if ($Mode -eq 'save') { 'next-cache' } else { 'previous-cache' }
$root = Join-Path $env:RUNNER_TEMP $folder
if ($Mode -eq 'save') { New-Item -ItemType Directory -Force $root | Out-Null }

foreach ($name in $archives.Keys) {
    $entry = $archives[$name]
    $file = Join-Path $root "$($entry.key).tgz"
    if ($Mode -eq 'save') {
        $paths = @($entry.paths | Where-Object { Test-Path -LiteralPath $_ })
        if (!$paths.Count) { continue }
        tar -czf $file -- @paths
        if ($LASTEXITCODE) { throw "Cannot archive $name" }
        (Get-FileHash $file).Hash | Set-Content "$file.sha256"
        continue
    }
    if (!(Test-Path "$file.sha256") -or !(Test-Path $file)) { continue }
    if ((Get-FileHash $file).Hash -ne (Get-Content "$file.sha256" -Raw).Trim()) {
        Write-Warning "Ignoring incomplete $name cache"
        continue
    }
    tar -xzf $file
    if ($LASTEXITCODE) { throw "Cannot extract $name" }
    Write-Host "Restored $name from a previous tag"
    "$name=true" >> $env:GITHUB_OUTPUT
}
