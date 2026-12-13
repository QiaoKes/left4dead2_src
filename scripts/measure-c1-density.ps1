#requires -Version 7.0
param([Parameter(Mandatory)][string]$Directory)
$ErrorActionPreference='Stop'
# Decode the same regular 4-pixel grid in each 1280x720 screenshot.
$frames=@{}
foreach ($visit in 'initial','return','restart') {
    $phase=if ($visit -eq 'restart') { 'restart' } else { 'cycle' }
    foreach ($shot in 'empty','dense','marked','clear','removed') {
        $key=$visit+'_'+$shot
        $img=[Drawing.Bitmap]::new((Resolve-Path -LiteralPath "$Directory/$phase/$key.jpg").Path)
        try {
            if ($img.Width -ne 1280 -or $img.Height -ne 720) { throw "Unexpected $key resolution" }
            $rgb=[byte[]]::new(320*180*3)
            $i=0
            for ($y=0;$y -lt 720;$y+=4) {
                for ($x=0;$x -lt 1280;$x+=4) {
                    $color=$img.GetPixel($x,$y)
                    $rgb[$i++]=$color.R
                    $rgb[$i++]=$color.G
                    $rgb[$i++]=$color.B
                }
            }
            $frames[$key]=[Convert]::ToBase64String($rgb)
        } finally { $img.Dispose() }
    }
}
$frames | ConvertTo-Json -Compress | & node "$PSScriptRoot/c1-density-evidence.cjs" $Directory
if ($LASTEXITCODE -ne 0) { throw 'C1 density evidence failed' }
