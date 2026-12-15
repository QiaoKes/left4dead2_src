#requires -Version 7.0
[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$CaptureDir,
    [Parameter(Mandatory)][string]$OutputDir
)
$ErrorActionPreference='Stop'
$exe="$PSScriptRoot/../build/tools/render-replay/replay.exe"
if (!(Test-Path -LiteralPath $exe)) { throw 'Build replay.exe via build-render-replay.ps1' }
$captures=@(Get-ChildItem -LiteralPath $CaptureDir -File -Filter 'renderlab_capture*.rdc' |
    Where-Object Name -Match '^renderlab_capture(_[0-9]+)?\.rdc$')
if (!$captures.Count) { throw 'No local GPU captures' }
$trace=Join-Path $CaptureDir 'render-dx11.jsonl'
$expected=@{}
if (Test-Path -LiteralPath $trace) {
    foreach ($line in [IO.File]::ReadLines((Resolve-Path $trace).Path)) {
        $draw=$line | ConvertFrom-Json
        if ($draw.api -ne 'dx11' -or $draw.version -ne 1) { throw 'Invalid DX11 trace' }
        $expected.Add("L4D2 f=$($draw.frame) d=$($draw.draw) p=$($draw.pass)",$true)
    }
    if (!$expected.Count) { throw 'Empty DX11 trace' }
}
New-Item -ItemType Directory -Path $OutputDir | Out-Null
$rows=foreach ($cap in $captures) {
    $out=Join-Path $OutputDir $cap.BaseName
    & $exe $cap.FullName $out --frame | Out-Host
    if ($LASTEXITCODE) { throw "Replay failed for $cap" }
    $markers=@(Select-String -LiteralPath "$out/draws.tsv" -Pattern '^\d+\s+marker\s+(L4D2 f=(\d+) d=\d+ p=\d+)$' |
        ForEach-Object {
            $key=$_.Matches[0].Groups[1].Value
            if ((Test-Path -LiteralPath $trace) -and !$expected.ContainsKey($key)) { throw "Unexpected draw marker $key" }
            $expected.Remove($key)
            $_.Matches[0].Groups[2].Value
        } | Sort-Object -Unique)
    if ($markers.Count -ne 1) { throw "Cannot assign frame number to $cap" }
    [pscustomobject]@{frame=[long]$markers[0]; source=$cap.Name; sha256=(Get-FileHash -LiteralPath $cap.FullName).Hash; directory=$cap.BaseName}
}
$rows=@($rows | Sort-Object frame)
if ($expected.Count) { throw "$($expected.Count) trace draws lack GPU markers" }
for ($i=1;$i -lt $rows.Count;$i++) {
    if ($rows[$i].frame -ne $rows[$i-1].frame+1) { throw 'Duplicate or discontinuous frame numbers' }
}
ConvertTo-Json -InputObject $rows | Set-Content "$OutputDir/frames.json" -Encoding utf8NoBOM
$rows
