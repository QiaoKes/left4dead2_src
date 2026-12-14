param(
    [Parameter(Mandatory)][string]$Root,
    [string]$Baseline,
    [string]$Log,
    [string]$Output = "build/test-results/mod-stability-$([DateTime]::UtcNow.ToString('yyyyMMdd-HHmmss')).json"
)
$ErrorActionPreference = 'Stop'
$rootPath = [IO.Path]::GetFullPath($Root)
if (!(Test-Path -LiteralPath $rootPath -PathType Container)) { throw "Missing runtime root: $rootPath" }
$outPath = [IO.Path]::GetFullPath($Output)
[IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($outPath)) | Out-Null
$args = @('scripts/audit-addon-state.cjs', '--root', $rootPath, '--out', $outPath)
if ($Baseline) { $args += @('--before', [IO.Path]::GetFullPath($Baseline)) }
& node @args
if ($LASTEXITCODE -ne 0) { throw "Addon inventory failed with exit code $LASTEXITCODE" }
$report = Get-Content -Raw -LiteralPath $outPath | ConvertFrom-Json
$runtime = [ordered]@{
    schema = 1
    generatedUtc = [DateTime]::UtcNow.ToString('o')
    report = $report
    logEvidence = @()
    gameRunVerified = $false
}
if ($Log) {
    $logPath = [IO.Path]::GetFullPath($Log)
    if (!(Test-Path -LiteralPath $logPath -PathType Leaf)) { throw "Missing log: $logPath" }
    $text = Get-Content -Raw -LiteralPath $logPath
    $patterns = [ordered]@{
        fatal = '(?im)fatal error|unhandled exception|DXGI_ERROR_DEVICE_(?:REMOVED|HUNG|RESET)'
        allocation = '(?im)out of memory|failed to allocate|no free edicts|reliable snapshot overflow'
        sourceWrite = '(?im)write.*(?:addon|workshop)|modified.*\.vpk'
    }
    foreach ($key in $patterns.Keys) {
        $hits = [regex]::Matches($text, $patterns[$key])
        if ($hits.Count) { $runtime.logEvidence += [pscustomobject]@{ type=$key; count=$hits.Count; first=$hits[0].Value } }
    }
}
$runtime | ConvertTo-Json -Depth 12 | Set-Content -LiteralPath $outPath -Encoding UTF8
Write-Output "Wrote $outPath"
if (!$report.pass -or $runtime.logEvidence.Count) { exit 2 }
