#requires -Version 7.0
param(
    [Parameter(Mandatory)][ValidatePattern('^[a-z0-9][a-z0-9-]{0,48}$')][string]$Run,
    [Parameter(Mandatory)][ValidatePattern('^[0-9a-f]{10}$')][string]$Stock,
    [Parameter(Mandatory)][ValidateCount(1,5)][ValidatePattern('^[0-9a-f]{10}$')][string[]]$Candidate,
    [switch]$Motion
)
$ErrorActionPreference='Stop'
$ids=@($Stock)+$Candidate
if (($ids | Sort-Object -Unique).Count -ne $ids.Count) { throw 'Duplicate capture' }
foreach ($id in $Candidate) {
    # Verify matching modules, camera scenario, backend and preset before blinding.
    & "$PSScriptRoot/measure-courtyard.ps1" $Stock $id -Motion:$Motion | Out-Null
}
$base=(Resolve-Path "$PSScriptRoot/../build/perf").Path
$out=(New-Item -ItemType Directory -Path "$base/blind-$Run").FullName
$ordered=@($ids | Get-Random -Count $ids.Count)
$key=[ordered]@{}
for ($i=0;$i -lt $ordered.Count;$i++) { $key[[string][char](65+$i)]=$ordered[$i] }
# Do not display the mapping until decisions are recorded. The original JPEGs
# remain untouched. Each column or row is copied at 1:1 without interpolation.
function Write-Sheet($name,$shots,$x,$y,$w,$h) {
    $sheet=[Drawing.Bitmap]::new(($w+4)*$shots.Count,($h+4)*$ordered.Count)
    try {
        $g=[Drawing.Graphics]::FromImage($sheet)
        try {
            $g.Clear([Drawing.Color]::Black)
            for ($i=0;$i -lt $ordered.Count;$i++) {
                for ($j=0;$j -lt $shots.Count;$j++) {
                    $file="$base/pbr_world-vis_$($ordered[$i])/pbr_world_$($shots[$j]).jpg"
                    $img=[Drawing.Bitmap]::new($file)
                    try {
                        if ($img.Width -ne 1280 -or $img.Height -ne 720) { throw 'Unexpected resolution' }
                        $roi=$img.Clone([Drawing.Rectangle]::new($x,$y,$w,$h),$img.PixelFormat)
                        try { $g.DrawImageUnscaled($roi,($w+4)*$j,($h+4)*$i) }
                        finally { $roi.Dispose() }
                    } finally { $img.Dispose() }
                }
            }
        } finally { $g.Dispose() }
        $sheet.Save("$out/$name.png",[Drawing.Imaging.ImageFormat]::Png)
    } finally { $sheet.Dispose() }
}
if ($Motion) {
    foreach ($i in 0..7) {
        $shots=@((4*$i)..(4*$i+3) | ForEach-Object { 'move_'+$_.ToString('D2') })
        Write-Sheet $shots[0] $shots 600 390 284 180
    }
} else {
    Write-Sheet floor @('floor','light') 480 370 560 208
    Write-Sheet close @('close') 360 230 680 328
    Write-Sheet reload @('reload') 480 370 560 208
}
$key | ConvertTo-Json | Set-Content "$out/key.json"
Write-Output $out
